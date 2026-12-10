#pragma once
// Renderizador OpenGL ES 3 (EGL) em thread própria. Desenha palco/canvas, itens do filme,
// onion skin e overlays. Toda a lógica de cena vem de Engine::snapshot().
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/native_window.h>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include "engine.hpp"

namespace pd {

class GlRenderer {
 public:
  explicit GlRenderer(Engine& engine);
  ~GlRenderer();
  void setWindow(ANativeWindow* window);  // assume a posse; nullptr = superfície destruída
  void wake();

 private:
  struct Batch {
    std::vector<float> v;  // x, y, r, g, b, a (pixels da tela, alfa pré-multiplicado)
    void quad(Vec2 a, Vec2 b, Vec2 c, Vec2 d, Color col);
    void line(Vec2 a, Vec2 b, float width, Color col);
    void rect(Vec2 center, float half, Color col);
    void disc(Vec2 center, float radius, Color col);
  };
  struct TileTex { GLuint id{0}; std::uint32_t version{0}; std::uint32_t used{0}; };

  void loop();
  bool initEgl(ANativeWindow* window);
  void termSurface();
  void termEgl();
  bool initGl();
  GLuint program(const char* vs, const char* fs);
  void draw();
  void drawItems(const Movie& m, const std::vector<DrawItem>& items, const Mat3& toNdc);
  void flush(const Batch& b);
  GLuint tileTexture(Id art, int tx, int ty, const Tile& t);
  void setBlend(Blend b);

  Engine& engine_;
  std::thread thread_;
  std::mutex mu_;
  std::condition_variable cv_;
  bool running_{true};
  bool wake_{false};
  ANativeWindow* pending_{nullptr};
  bool windowChanged_{false};

  EGLDisplay dpy_{EGL_NO_DISPLAY};
  EGLContext ctx_{EGL_NO_CONTEXT};
  EGLSurface surf_{EGL_NO_SURFACE};
  EGLConfig cfg_{nullptr};
  ANativeWindow* window_{nullptr};
  int w_{0}, h_{0};
  bool glReady_{false};

  GLuint tileProg_{0}, batchProg_{0}, vao_{0}, vbo_{0}, bvao_{0}, bvbo_{0};
  GLint uM_{-1}, uT_{-1}, uOff_{-1}, uOp_{-1}, uHsb_{-1}, uTint_{-1}, uTex_{-1}, uScale_{-1};
  std::unordered_map<std::uint64_t, TileTex> tiles_;
  std::uint32_t frameNo_{0};
};

}  // namespace pd
