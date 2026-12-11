#pragma once
// Engine: núcleo do aplicativo (C++20). Possui o filme, o histórico, o motor de pincel,
// os gestos de toque, a reprodução, o modo Perform e a exportação. A UI (Kotlin) apenas
// envia comandos e lê o estado em JSON.
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "brush.hpp"
#include "animbrush_adapter.hpp"
#include "compose.hpp"
#include "cpu_render.hpp"
#include "edit.hpp"
#include "history.hpp"
#include "model.hpp"
#include "perform.hpp"

namespace pd {

enum class Mode : int { Compose = 0, Perform = 1, Keyframe = 2 };
enum class Space : int { Stage = 0, Draw = 1 };

struct TouchEvent {
  int action{};  // 0 down, 1 move, 2 up, 3 cancel
  int pointer{};
  float x{}, y{}, pressure{1};
  int toolType{1};  // 1 dedo, 2 caneta, 3 mouse, 4 borracha da caneta
  float tiltX{0}, tiltY{0}, rotation{0}, tangentialPressure{0};
  std::int64_t timeMs{0};
};

struct RenderSnapshot {
  int surfaceW{}, surfaceH{};
  int stageW{}, stageH{};
  Mat3 view;
  bool hasMovie{false};
  bool drawMode{false};
  std::vector<DrawItem> items;
  std::vector<DrawItem> onion;
  bool hasSelection{false};
  Vec2 selCorners[4]{};
  Vec2 rotateHandle{};
};

using Args = std::vector<double>;

class Engine {
 public:
  explicit Engine(std::string dataDir);

  // ---- Theater ----
  std::string listMoviesJson();
  std::string createMovie(const std::string& name, int w, int h, int fps, bool withFlipbook);  // devolve caminho
  bool openMovie(const std::string& path);
  void closeMovie();
  bool deleteMovieFile(const std::string& path);
  bool saveMovie();

  // ---- UI -> núcleo ----
  bool command(const std::string& name, const std::string& str, const Args& args);
  void touch(const TouchEvent& e);
  void setSurface(int w, int h);
  bool tick(double dtSeconds);  // devolve true se precisa redesenhar

  // ---- núcleo -> UI ----
  std::string stateJson();
  std::vector<std::uint32_t> thumbnail(Id art, int heightPx);  // ARGB
  std::uint64_t structVersion() const { return structVersion_.load(); }
  int playheadFrame() const { return playhead_.load(); }
  int drawLocalFrame() const { return drawLocal_.load(); }
  bool isPlaying() const { return playing_.load(); }
  bool consumeDirty() { return dirty_.exchange(false); }
  bool animating() const { return playing_.load() || perfDown_.load() || strokeActive_.load(); }

  // ---- renderizador ----
  RenderSnapshot snapshot();
  template <class F>
  void withMovie(F&& f) {
    std::scoped_lock lk(mu_);
    if (mv_) f(*mv_);
  }

  // ---- exportação ----
  bool exportPngSequence(const std::string& dir);
  Raster renderFrame(int frame, int w, int h);
  int movieFrames();
  int movieFps();
  int exportProgress() const { return exportProgress_.load(); }
  void setExportProgress(int p) { exportProgress_ = p; }
  std::string dataDir() const { return dir_; }

 private:
  using Cmd = std::function<bool(Engine&, const std::string&, const Args&)>;
  static const std::unordered_map<std::string, Cmd>& commands();

  std::mutex mu_;
  std::string dir_, path_;
  std::unique_ptr<Movie> mv_;
  History hist_;

  std::atomic<std::uint64_t> structVersion_{1};
  std::atomic<bool> dirty_{true};
  std::atomic<int> playhead_{0};
  std::atomic<bool> playing_{false};
  std::atomic<bool> perfDown_{false};
  std::atomic<bool> strokeActive_{false};
  std::atomic<int> exportProgress_{0};
  double acc_{0};

  Mode mode_{Mode::Compose};
  Space space_{Space::Stage};
  Id selContent_{0};
  std::set<Id> multi_;
  std::vector<Content> clipboard_;
  Id frameClipboard_{0};
  bool hasFrameClipboard_{false};
  Id drawContent_{0};
  int drawFt_{0};
  std::atomic<int> drawLocal_{0};
  BrushParams brush_;
  BrushDynamics brushDynamics_{};
  bool eraserOverride_{false};
  bool onionOn_{true};
  int onionBefore_{1}, onionAfter_{1};
  Easing lastEase_{Easing::EaseInOut};
  PerformRecorder rec_;
  float motionFilter_{0.3f};

  // viewport e toque
  struct View { Vec2 pan{}; float zoom{1}, rot{0}; int sw{1}, sh{1}; } vp_;
  struct Ptr { Vec2 p, prev; float pressure{1}; float tiltX{0}, tiltY{0}, rotation{0}, tangentialPressure{0}; std::int64_t timeMs{0}; };
  std::map<int, Ptr> ptr_;
  bool viewGesture_{false};
  View gv0_{};
  Vec2 g0Mid_{};
  float g0Dist_{1}, g0Ang_{0};
  Vec2 g0Anchor_{};
  bool stylusDown_{false};
  bool panning_{false};

  std::unique_ptr<Stroke> stroke_;
  std::unique_ptr<AnimBrushStroke> animStroke_;
  std::string animBrushId_, animBrushDefaultId_, animBrushEraserId_;
  std::map<std::string, float> animBrushParams_;
  bool animBrushReady_{false};
  Id strokeArt_{0};
  bool strokeCreatedFrame_{false};
  Structure strokeBefore_;

  enum class Handle { None, Move, Scale, Rotate } handle_{Handle::None};
  Params dragOrig_{};
  Vec2 dragStart_{}, dragCenter_{};
  Structure dragBefore_;
  bool dragChanged_{false};
  Params perfTarget_{};
  Params perfBase_{};

  std::map<std::tuple<Id, std::uint32_t, int>, std::vector<std::uint32_t>> thumbCache_;

  // internos (chamados com mu_ travado)
  void bump(bool structural = true);
  void resetView();
  Mat3 viewMatrix() const;
  Vec2 toStage(Vec2 screen) const;
  Content* selected();
  Content* drawing();
  int localFrame(const Content& c) const;
  bool edit(const std::function<bool()>& f);
  void beginStroke(const Ptr& p, int toolType);
  void endStroke(bool cancel);
  bool colorDrop(Vec2 screen);
  Handle hitHandle(Content& c, Vec2 stage);
  Id pickContent(Vec2 stage);
  void beginDrag(Vec2 stage, Vec2 screen);
  void updateDrag(Vec2 stage);
  void endDrag();
  void startViewGesture();
  void updateViewGesture();
  void setPlayhead(int f);
  void stopPlayback();
  void startPerform();
  void endPerform();
  std::uint32_t artVersion(Id art) const;
  bool saveLocked(bool prune);
  friend struct CommandTable;
};

}  // namespace pd
