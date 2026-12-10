#include "gl_renderer.hpp"

#include <chrono>
#include <cmath>

#include <EGL/eglext.h>

#include "log.hpp"

#ifndef EGL_OPENGL_ES3_BIT
#define EGL_OPENGL_ES3_BIT 0x00000040
#endif

namespace pd {
namespace {

const char* kTileVs = R"(#version 300 es
layout(location = 0) in vec2 aPos;
uniform vec4 uM;      // a b c d da matriz arte -> NDC
uniform vec2 uT;      // tx ty
uniform vec2 uOff;    // deslocamento do tile na arte
out vec2 vUV;
void main() {
  vec2 p = aPos * 128.0 + uOff;
  gl_Position = vec4(uM.x * p.x + uM.z * p.y + uT.x, uM.y * p.x + uM.w * p.y + uT.y, 0.0, 1.0);
  vUV = aPos;
}
)";

const char* kTileFs = R"(#version 300 es
precision mediump float;
in vec2 vUV;
uniform sampler2D uTex;
uniform float uOpacity;
uniform vec3 uHsb;     // matiz, saturação, brilho
uniform vec4 uTint;    // a > 0 => pinta (onion skin)
out vec4 o;
vec3 rgb2hsv(vec3 c) {
  vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
  vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
  vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
  float d = q.x - min(q.w, q.y);
  float e = 1.0e-10;
  return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}
vec3 hsv2rgb(vec3 c) {
  vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
  vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
  return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
}
void main() {
  vec4 c = texture(uTex, vUV);
  if (uTint.a > 0.0) {
    c = vec4(uTint.rgb * c.a, c.a);
  } else if (uHsb.x != 0.0 || uHsb.y != 1.0 || uHsb.z != 0.0) {
    vec3 r = c.a > 0.0 ? c.rgb / c.a : vec3(0.0);
    vec3 h = rgb2hsv(r);
    h = vec3(fract(h.x + uHsb.x), clamp(h.y * uHsb.y, 0.0, 1.0), clamp(h.z + uHsb.z, 0.0, 1.0));
    c.rgb = hsv2rgb(h) * c.a;
  }
  o = c * uOpacity;
}
)";

const char* kBatchVs = R"(#version 300 es
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec4 aColor;
uniform vec2 uScale;   // 2/w, 2/h
out vec4 vColor;
void main() {
  gl_Position = vec4(aPos.x * uScale.x - 1.0, 1.0 - aPos.y * uScale.y, 0.0, 1.0);
  vColor = aColor;
}
)";

const char* kBatchFs = R"(#version 300 es
precision mediump float;
in vec4 vColor;
out vec4 o;
void main() { o = vColor; }
)";

Color premul(Color c) { return {c.r * c.a, c.g * c.a, c.b * c.a, c.a}; }

}  // namespace

// ---------------- Batch ----------------
void GlRenderer::Batch::quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color col) {
  const Color p = premul(col);
  const Vec2 pts[6] = {a, b, c, a, c, d};
  for (const Vec2& q : pts) v.insert(v.end(), {q.x, q.y, p.r, p.g, p.b, p.a});
}
void GlRenderer::Batch::line(Vec2 a, Vec2 b, float width, Color col) {
  Vec2 d = b - a;
  const float len = std::max(1e-3f, d.length());
  const Vec2 n{-d.y / len * width * 0.5f, d.x / len * width * 0.5f};
  quad(a + n, b + n, b - n, a - n, col);
}
void GlRenderer::Batch::rect(Vec2 c, float h, Color col) {
  quad({c.x - h, c.y - h}, {c.x + h, c.y - h}, {c.x + h, c.y + h}, {c.x - h, c.y + h}, col);
}
void GlRenderer::Batch::disc(Vec2 c, float r, Color col) {
  const int n = 16;
  for (int i = 0; i < n; ++i) {
    const float a0 = 2 * kPi * float(i) / n, a1 = 2 * kPi * float(i + 1) / n;
    quad(c, c + Vec2{std::cos(a0) * r, std::sin(a0) * r}, c + Vec2{std::cos(a1) * r, std::sin(a1) * r}, c, col);
  }
}

// ---------------- ciclo de vida ----------------
GlRenderer::GlRenderer(Engine& engine) : engine_(engine) { thread_ = std::thread([this] { loop(); }); }

GlRenderer::~GlRenderer() {
  {
    std::scoped_lock lk(mu_);
    running_ = false;
    wake_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void GlRenderer::setWindow(ANativeWindow* window) {
  LOGI("DIAG renderer setWindow: %s", window ? "non-null" : "null");
  {
    std::scoped_lock lk(mu_);
    if (pending_ && pending_ != window) ANativeWindow_release(pending_);
    pending_ = window;
    windowChanged_ = true;
    wake_ = true;
  }
  cv_.notify_all();
}

void GlRenderer::wake() {
  {
    std::scoped_lock lk(mu_);
    wake_ = true;
  }
  cv_.notify_all();
}

void GlRenderer::loop() {
  auto last = std::chrono::steady_clock::now();
  for (;;) {
    ANativeWindow* newWindow = nullptr;
    bool changed = false;
    {
      std::unique_lock lk(mu_);
      const auto wait = engine_.animating() ? std::chrono::milliseconds(4) : std::chrono::milliseconds(120);
      cv_.wait_for(lk, wait, [&] { return wake_ || !running_; });
      wake_ = false;
      if (!running_) break;
      if (windowChanged_) { changed = true; newWindow = pending_; pending_ = nullptr; windowChanged_ = false; }
    }
    if (changed) {
      LOGI("DIAG renderer: window change received");
      termSurface();
      if (newWindow && initEgl(newWindow)) { LOGI("DIAG renderer: EGL/GL initialized %dx%d", w_, h_); window_ = newWindow; engine_.setSurface(w_, h_); }
      else if (newWindow) ANativeWindow_release(newWindow);
    }
    if (surf_ == EGL_NO_SURFACE) continue;
    const auto now = std::chrono::steady_clock::now();
    const double dt = std::chrono::duration<double>(now - last).count();
    last = now;
    const bool need = engine_.tick(dt) || changed;
    if (need || engine_.consumeDirty()) { engine_.consumeDirty(); draw(); }
  }
  termSurface();
  termEgl();
}

bool GlRenderer::initEgl(ANativeWindow* window) {
  LOGI("DIAG initEgl: starting");
  if (dpy_ == EGL_NO_DISPLAY) {
    dpy_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy_ == EGL_NO_DISPLAY || !eglInitialize(dpy_, nullptr, nullptr)) { LOGE("eglInitialize falhou"); return false; }
    const EGLint attrs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8,
                            EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(dpy_, attrs, &cfg_, 1, &n) || n < 1) { LOGE("eglChooseConfig falhou"); return false; }
    const EGLint ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    ctx_ = eglCreateContext(dpy_, cfg_, EGL_NO_CONTEXT, ctxAttrs);
    if (ctx_ == EGL_NO_CONTEXT) { LOGE("eglCreateContext falhou"); return false; }
  }
  surf_ = eglCreateWindowSurface(dpy_, cfg_, window, nullptr);
  if (surf_ == EGL_NO_SURFACE) { LOGE("eglCreateWindowSurface falhou"); return false; }
  if (!eglMakeCurrent(dpy_, surf_, surf_, ctx_)) { LOGE("eglMakeCurrent falhou"); return false; }
  eglSwapInterval(dpy_, 1);
  EGLint w = 0, h = 0;
  eglQuerySurface(dpy_, surf_, EGL_WIDTH, &w);
  eglQuerySurface(dpy_, surf_, EGL_HEIGHT, &h);
  w_ = w;
  h_ = h;
  if (!glReady_) {
    LOGI("DIAG initEgl: calling initGl");
    glReady_ = initGl();
    LOGI("DIAG initEgl: initGl result=%d", glReady_ ? 1 : 0);
  }
  return glReady_;
}

void GlRenderer::termSurface() {
  if (dpy_ != EGL_NO_DISPLAY) {
    eglMakeCurrent(dpy_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (surf_ != EGL_NO_SURFACE) eglDestroySurface(dpy_, surf_);
  }
  surf_ = EGL_NO_SURFACE;
  if (window_) {
    ANativeWindow_release(window_);
    window_ = nullptr;
  }
}

void GlRenderer::termEgl() {
  if (dpy_ == EGL_NO_DISPLAY) return;
  if (ctx_ != EGL_NO_CONTEXT) eglDestroyContext(dpy_, ctx_);
  eglTerminate(dpy_);
  dpy_ = EGL_NO_DISPLAY;
  ctx_ = EGL_NO_CONTEXT;
}

GLuint GlRenderer::program(const char* vs, const char* fs) {
  auto compile = [](GLenum type, const char* src) {
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[512]; glGetShaderInfoLog(s, sizeof log, nullptr, log); LOGE("shader: %s", log); }
    return s;
  };
  const GLuint p = glCreateProgram();
  const GLuint a = compile(GL_VERTEX_SHADER, vs), b = compile(GL_FRAGMENT_SHADER, fs);
  glAttachShader(p, a);
  glAttachShader(p, b);
  glLinkProgram(p);
  glDeleteShader(a);
  glDeleteShader(b);
  return p;
}

bool GlRenderer::initGl() {
  tileProg_ = program(kTileVs, kTileFs);
  batchProg_ = program(kBatchVs, kBatchFs);
  uM_ = glGetUniformLocation(tileProg_, "uM");
  uT_ = glGetUniformLocation(tileProg_, "uT");
  uOff_ = glGetUniformLocation(tileProg_, "uOff");
  uOp_ = glGetUniformLocation(tileProg_, "uOpacity");
  uHsb_ = glGetUniformLocation(tileProg_, "uHsb");
  uTint_ = glGetUniformLocation(tileProg_, "uTint");
  uTex_ = glGetUniformLocation(tileProg_, "uTex");
  uScale_ = glGetUniformLocation(batchProg_, "uScale");

  const float quad[8] = {0, 0, 1, 0, 0, 1, 1, 1};
  glGenVertexArrays(1, &vao_);
  glBindVertexArray(vao_);
  glGenBuffers(1, &vbo_);
  glBindBuffer(GL_ARRAY_BUFFER, vbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);

  glGenVertexArrays(1, &bvao_);
  glBindVertexArray(bvao_);
  glGenBuffers(1, &bvbo_);
  glBindBuffer(GL_ARRAY_BUFFER, bvbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<void*>(2 * sizeof(float)));
  glBindVertexArray(0);
  glEnable(GL_BLEND);
  return tileProg_ != 0 && batchProg_ != 0;
}

void GlRenderer::setBlend(Blend b) {
  switch (b) {
    case Blend::Multiply: glBlendFunc(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA); break;
    case Blend::Screen: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR); break;
    case Blend::Add: glBlendFunc(GL_ONE, GL_ONE); break;
    case Blend::Normal: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
  }
}

GLuint GlRenderer::tileTexture(Id art, int tx, int ty, const Tile& t) {
  const std::uint64_t key = (std::uint64_t(art) << 40) | (std::uint64_t(ty) << 20) | std::uint64_t(tx);
  TileTex& tt = tiles_[key];
  if (!tt.id) {
    glGenTextures(1, &tt.id);
    glBindTexture(GL_TEXTURE_2D, tt.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kTile, kTile, 0, GL_RGBA, GL_UNSIGNED_BYTE, t.px.data());
    tt.version = t.version;
  } else {
    glBindTexture(GL_TEXTURE_2D, tt.id);
    if (tt.version != t.version) {
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kTile, kTile, GL_RGBA, GL_UNSIGNED_BYTE, t.px.data());
      tt.version = t.version;
    }
  }
  tt.used = frameNo_;
  return tt.id;
}

void GlRenderer::drawItems(const Movie& m, const std::vector<DrawItem>& items, const Mat3& toNdc) {
  glUseProgram(tileProg_);
  glBindVertexArray(vao_);
  glActiveTexture(GL_TEXTURE0);
  glUniform1i(uTex_, 0);
  for (const DrawItem& it : items) {
    const Bitmap* bm = m.art(it.art);
    if (!bm || bm->empty()) continue;
    const Mat3 f = toNdc * it.xf;
    glUniform4f(uM_, f.a, f.b, f.c, f.d);
    glUniform2f(uT_, f.tx, f.ty);
    glUniform1f(uOp_, it.opacity);
    glUniform3f(uHsb_, it.hue, it.sat, it.bri);
    glUniform4f(uTint_, it.tint[0], it.tint[1], it.tint[2], it.tint[3]);
    setBlend(it.blend);
    bm->forEachTile([&](int tx, int ty, const Tile& t) {
      glBindTexture(GL_TEXTURE_2D, tileTexture(it.art, tx, ty, t));
      glUniform2f(uOff_, float(tx * kTile), float(ty * kTile));
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    });
  }
  glBindVertexArray(0);
}

void GlRenderer::flush(const Batch& b) {
  if (b.v.empty()) return;
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(batchProg_);
  glUniform2f(uScale_, 2.0f / float(w_), 2.0f / float(h_));
  glBindVertexArray(bvao_);
  glBindBuffer(GL_ARRAY_BUFFER, bvbo_);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(b.v.size() * sizeof(float)), b.v.data(), GL_STREAM_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, GLsizei(b.v.size() / 6));
  glBindVertexArray(0);
}

void GlRenderer::draw() {
  LOGI("DIAG renderer draw: entered");  ++frameNo_;
  const RenderSnapshot s = engine_.snapshot();
  w_ = std::max(1, s.surfaceW > 1 ? s.surfaceW : w_);
  h_ = std::max(1, s.surfaceH > 1 ? s.surfaceH : h_);
  glViewport(0, 0, w_, h_);
  glClearColor(0.93f, 0.935f, 0.95f, 1.0f);  // bancada clara
  glClear(GL_COLOR_BUFFER_BIT);
  if (s.hasMovie) {
    const Mat3 ndc{2.0f / float(w_), 0, 0, -2.0f / float(h_), -1.0f, 1.0f};
    const float W = float(s.stageW), H = float(s.stageH);
    const Vec2 c[4] = {s.view.apply({0, 0}), s.view.apply({W, 0}), s.view.apply({W, H}), s.view.apply({0, H})};
    Batch pre;
    for (int i = 3; i >= 1; --i) {  // sombra suave
      const float g = float(i) * 4.0f;
      pre.quad(c[0] + Vec2{-g, g * 0.6f}, c[1] + Vec2{g, g * 0.6f}, c[2] + Vec2{g, g * 1.6f}, c[3] + Vec2{-g, g * 1.6f}, {0.1f, 0.12f, 0.2f, 0.05f});
    }
    pre.quad(c[0], c[1], c[2], c[3], {1, 1, 1, 1});  // a TELA BRANCA do canvas
    flush(pre);
    engine_.withMovie([&](Movie& m) {
      if (!s.onion.empty()) drawItems(m, s.onion, ndc * s.view);
      drawItems(m, s.items, ndc * s.view);
    });
    Batch post;
    const Color edge{0.55f, 0.58f, 0.65f, 0.7f};
    for (int i = 0; i < 4; ++i) post.line(c[i], c[(i + 1) % 4], 1.5f, edge);
    if (s.hasSelection) {
      const Color acc{1.0f, 0.23f, 0.42f, 1.0f};
      Vec2 q[4];
      for (int i = 0; i < 4; ++i) q[i] = s.view.apply(s.selCorners[i]);
      for (int i = 0; i < 4; ++i) post.line(q[i], q[(i + 1) % 4], 2.0f, acc);
      const Vec2 top = (q[0] + q[1]) * 0.5f, rot = s.view.apply(s.rotateHandle);
      post.line(top, rot, 2.0f, acc);
      post.disc(rot, 9.0f, acc);
      for (int i = 0; i < 4; ++i) { post.rect(q[i], 9.0f, acc); post.rect(q[i], 6.5f, {1, 1, 1, 1}); }
    }
    flush(post);
  }
  eglSwapBuffers(dpy_, surf_);
  if (tiles_.size() > 600) {
    for (auto it = tiles_.begin(); it != tiles_.end();) {
      if (frameNo_ - it->second.used > 120) { glDeleteTextures(1, &it->second.id); it = tiles_.erase(it); }
      else ++it;
    }
  }
}

}  // namespace pd
