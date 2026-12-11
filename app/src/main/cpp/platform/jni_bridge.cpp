// Ponte JNI fina: Kotlin (UI) <-> Engine (C++20). Strings trafegam como byte[] UTF-8.
#include <android/native_window_jni.h>
#include <jni.h>

#include <algorithm>
#include <memory>
#include <string>

#include "engine.hpp"
#include "gl_renderer.hpp"
#include "log.hpp"
#include "media_export.hpp"

namespace {

std::unique_ptr<pd::Engine> g_engine;
std::unique_ptr<pd::GlRenderer> g_renderer;

std::string fromJ(JNIEnv* env, jbyteArray a) {
  if (!a) return {};
  const jsize n = env->GetArrayLength(a);
  std::string s(std::size_t(n), '\0');
  env->GetByteArrayRegion(a, 0, n, reinterpret_cast<jbyte*>(s.data()));
  return s;
}

jbyteArray toJ(JNIEnv* env, const std::string& s) {
  jbyteArray a = env->NewByteArray(jsize(s.size()));
  env->SetByteArrayRegion(a, 0, jsize(s.size()), reinterpret_cast<const jbyte*>(s.data()));
  return a;
}

void wake() { if (g_renderer) g_renderer->wake(); }

}  // namespace

#define JNI(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_animadreams_Native_##name

JNI(void, nativeInit)(JNIEnv* env, jclass, jbyteArray dir) {
  if (g_engine) return;
  g_engine = std::make_unique<pd::Engine>(fromJ(env, dir));
  g_renderer = std::make_unique<pd::GlRenderer>(*g_engine);
}

JNI(void, nativeShutdown)(JNIEnv*, jclass) {
  g_renderer.reset();
  if (g_engine) g_engine->closeMovie();
  g_engine.reset();
}

JNI(void, nativeSurfaceCreated)(JNIEnv* env, jclass, jobject surface) {
  if (g_renderer) g_renderer->setWindow(ANativeWindow_fromSurface(env, surface));
}
JNI(void, nativeSurfaceChanged)(JNIEnv*, jclass, jint w, jint h) {
  if (g_engine) g_engine->setSurface(w, h);
  wake();
}
JNI(void, nativeSurfaceDestroyed)(JNIEnv*, jclass) {
  if (g_renderer) g_renderer->setWindow(nullptr);
}

JNI(void, nativeTouch)(JNIEnv*, jclass, jint action, jint pointer, jfloat x, jfloat y,
                       jfloat pressure, jint toolType, jfloat tiltX, jfloat tiltY,
                       jfloat rotation, jfloat tangentialPressure, jlong timeMs) {
  if (!g_engine) return;
  pd::TouchEvent event;
  event.action=action; event.pointer=pointer; event.x=x; event.y=y;
  event.pressure=pressure; event.toolType=toolType;
  event.tiltX=tiltX; event.tiltY=tiltY; event.rotation=rotation; event.tangentialPressure=tangentialPressure; event.timeMs=timeMs;
  g_engine->touch(event); wake();
}

JNI(jboolean, nativeCommand)(JNIEnv* env, jclass, jbyteArray name, jbyteArray str, jdoubleArray args) {
  if (!g_engine) return JNI_FALSE;
  pd::Args a;
  if (args) {
    a.resize(std::size_t(env->GetArrayLength(args)));
    env->GetDoubleArrayRegion(args, 0, jsize(a.size()), a.data());
  }
  const bool ok = g_engine->command(fromJ(env, name), fromJ(env, str), a);
  wake();
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNI(jbyteArray, nativeState)(JNIEnv* env, jclass) { return toJ(env, g_engine ? g_engine->stateJson() : "{}"); }
JNI(jbyteArray, nativeMovies)(JNIEnv* env, jclass) { return toJ(env, g_engine ? g_engine->listMoviesJson() : "[]"); }

JNI(jbyteArray, nativeCreateMovie)(JNIEnv* env, jclass, jbyteArray name, jint w, jint h, jint fps, jboolean flip) {
  if (!g_engine) return toJ(env, "");
  const std::string p = g_engine->createMovie(fromJ(env, name), w, h, fps, flip == JNI_TRUE);
  wake();
  return toJ(env, p);
}
JNI(jboolean, nativeOpenMovie)(JNIEnv* env, jclass, jbyteArray path) {
  const bool ok = g_engine && g_engine->openMovie(fromJ(env, path));
  wake();
  return ok ? JNI_TRUE : JNI_FALSE;
}
JNI(void, nativeCloseMovie)(JNIEnv*, jclass) { if (g_engine) g_engine->closeMovie(); wake(); }
JNI(jboolean, nativeDeleteMovie)(JNIEnv* env, jclass, jbyteArray path) {
  return g_engine && g_engine->deleteMovieFile(fromJ(env, path)) ? JNI_TRUE : JNI_FALSE;
}

JNI(jlong, nativeVersion)(JNIEnv*, jclass) { return g_engine ? jlong(g_engine->structVersion()) : 0; }

// [playhead, playing(0/1), drawLocal, exportProgress]
JNI(jintArray, nativeTransport)(JNIEnv* env, jclass) {
  jint v[4] = {0, 0, 0, 0};
  if (g_engine) {
    v[0] = g_engine->playheadFrame();
    v[1] = g_engine->isPlaying() ? 1 : 0;
    v[2] = g_engine->drawLocalFrame();
    v[3] = g_engine->exportProgress();
  }
  jintArray arr = env->NewIntArray(4);
  env->SetIntArrayRegion(arr, 0, 4, v);
  return arr;
}

// Miniatura ARGB: [largura, pixels...] (vazio se a arte não existe)
JNI(jintArray, nativeThumb)(JNIEnv* env, jclass, jint art, jint height) {
  if (!g_engine) return nullptr;
  const int h = std::clamp(int(height), 8, 256);
  const auto px = g_engine->thumbnail(pd::Id(art), h);
  if (px.empty()) return nullptr;
  jintArray arr = env->NewIntArray(jsize(px.size() + 1));
  const jint w = jint(px.size() / std::size_t(h));
  env->SetIntArrayRegion(arr, 0, 1, &w);
  env->SetIntArrayRegion(arr, 1, jsize(px.size()), reinterpret_cast<const jint*>(px.data()));
  return arr;
}

JNI(jboolean, nativeExportPng)(JNIEnv* env, jclass, jbyteArray dir) {
  return g_engine && g_engine->exportPngSequence(fromJ(env, dir)) ? JNI_TRUE : JNI_FALSE;
}
JNI(jboolean, nativeExportMp4)(JNIEnv* env, jclass, jbyteArray path, jint kbps) {
  return g_engine && pd::exportMp4(*g_engine, fromJ(env, path), kbps) ? JNI_TRUE : JNI_FALSE;
}
JNI(jboolean, nativeSave)(JNIEnv*, jclass) { return g_engine && g_engine->saveMovie() ? JNI_TRUE : JNI_FALSE; }

JNI(jbyteArray, nativeBrushCatalog)(JNIEnv* env, jclass) {
  return toJ(env, pd::animBrushCatalogJson());
}

JNI(jintArray, nativeBrushPreviewById)(JNIEnv* env, jclass, jbyteArray brushId) {
  const std::string id = fromJ(env, brushId);
  constexpr int width=240, height=56;
  const auto pixels=pd::renderAnimBrushPreview(id,width,height);
  if (pixels.empty()) return nullptr;
  jintArray out=env->NewIntArray(jsize(pixels.size()+1));
  if (!out) return nullptr;
  const jint w=width;
  env->SetIntArrayRegion(out,0,1,&w);
  env->SetIntArrayRegion(out,1,jsize(pixels.size()),reinterpret_cast<const jint*>(pixels.data()));
  return out;
}

JNI(jintArray, nativeBrushPreview)(JNIEnv* env, jclass, jint preset) {
  constexpr int width = 240;
  constexpr int height = 56;
  const auto pixels = pd::renderBrushPreview(int(preset), width, height);
  if (pixels.empty()) return nullptr;
  jintArray out = env->NewIntArray(jsize(pixels.size() + 1));
  if (!out) return nullptr;
  const jint w = width;
  env->SetIntArrayRegion(out, 0, 1, &w);
  env->SetIntArrayRegion(out, 1, jsize(pixels.size()), reinterpret_cast<const jint*>(pixels.data()));
  return out;
}
