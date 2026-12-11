#include "engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "json_writer.hpp"
#include "png.hpp"
#include "project_io.hpp"
#include "animbrush/library.hpp"

namespace fs = std::filesystem;

namespace pd {
namespace {

std::string sanitize(const std::string& s) {
  std::string o;
  for (char c : s) o += (std::isalnum(static_cast<unsigned char>(c)) ? c : '_');
  return o.empty() ? "movie" : o;
}

Vec2 mid(Vec2 a, Vec2 b) { return (a + b) * 0.5f; }
float angleOf(Vec2 v) { return std::atan2(v.y, v.x); }

}  // namespace

Engine::Engine(std::string dataDir) : dir_(std::move(dataDir)) {
  std::error_code ec;
  fs::create_directories(fs::path(dir_) / "movies", ec);
  const fs::path stampPack = fs::path(dir_) / "animbrush" / "stamps.abpack";
  animBrushReady_ = initializeAnimBrush(stampPack.string());
  if (animBrushReady_) {
    for (const auto& entry : ab::BrushLibrary::instance().entries()) {
      if (entry.info.isEraser) {
        if (animBrushEraserId_.empty()) animBrushEraserId_ = entry.info.id;
      } else if (animBrushDefaultId_.empty()) animBrushDefaultId_ = entry.info.id;
    }
    if (ab::BrushLibrary::instance().find("lapis.hb")) animBrushDefaultId_ = "lapis.hb";
    animBrushId_ = animBrushDefaultId_;
  }
}

// ===================== Theater =====================
std::string Engine::listMoviesJson() {
  std::scoped_lock lk(mu_);
  struct Item { std::string path, name; int w{}, h{}, fps{}, frames{}; fs::file_time_type t; bool thumb{}; };
  std::vector<Item> items;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(fs::path(dir_) / "movies", ec)) {
    if (e.path().extension() != ".pdream") continue;
    Item it;
    it.path = e.path().string();
    it.name = e.path().stem().string();
    it.t = fs::last_write_time(e.path(), ec);
    std::ifstream meta(it.path + ".meta");
    std::string line;
    while (std::getline(meta, line)) {
      const auto eq = line.find('=');
      if (eq == std::string::npos) continue;
      const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
      if (k == "name") it.name = v;
      else if (k == "w") it.w = std::atoi(v.c_str());
      else if (k == "h") it.h = std::atoi(v.c_str());
      else if (k == "fps") it.fps = std::atoi(v.c_str());
      else if (k == "frames") it.frames = std::atoi(v.c_str());
    }
    it.thumb = fs::exists(it.path + ".png", ec);
    items.push_back(std::move(it));
  }
  std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.t > b.t; });
  JsonWriter j;
  j.beginArray();
  for (const auto& it : items) {
    j.beginObject();
    j.field("path", it.path).field("name", it.name).field("w", it.w).field("h", it.h).field("fps", it.fps).field("frames", it.frames);
    j.field("thumb", it.thumb ? it.path + ".png" : std::string());
    j.endObject();
  }
  j.endArray();
  return j.str();
}

std::string Engine::createMovie(const std::string& name, int w, int h, int fps, bool withFlipbook) {
  std::scoped_lock lk(mu_);
  auto m = std::make_unique<Movie>();
  m->name = name.empty() ? "Untitled" : name;
  m->width = std::clamp(w, 64, 4096);
  m->height = std::clamp(h, 64, 4096);
  m->fps = std::clamp(fps, 1, 60);
  const Id tid = addTrack(*m);
  const Id initialFlipbook = withFlipbook ? addFlipbook(*m, tid, 0, 0) : 0;
  const std::string base = (fs::path(dir_) / "movies" / sanitize(m->name)).string();
  std::string path = base + ".pdream";
  for (int i = 2; fs::exists(path); ++i) path = base + "_" + std::to_string(i) + ".pdream";
  mv_ = std::move(m);
  path_ = path;
  hist_.clear();
  mode_ = Mode::Compose;
  space_ = initialFlipbook ? Space::Draw : Space::Stage;
  selContent_ = initialFlipbook;
  multi_.clear();
  drawContent_ = initialFlipbook;
  drawFt_ = 0;
  drawLocal_ = 0;
  playhead_ = 0; playing_ = false; stroke_.reset(); animStroke_.reset(); strokeActive_ = false; ptr_.clear();
  resetView();
  saveLocked(false);
  bump();
  return path_;
}

bool Engine::openMovie(const std::string& path) {
  std::scoped_lock lk(mu_);
  auto m = std::make_unique<Movie>();
  if (!loadMovieFile(path, *m)) return false;
  mv_ = std::move(m);
  path_ = path;
  hist_.clear();
  Id firstFlipbook = 0;
  for (const auto& track : mv_->s.tracks) {
    for (const auto& content : track.contents) {
      if (content.type == ContentType::Flipbook) { firstFlipbook = content.id; break; }
    }
    if (firstFlipbook) break;
  }
  mode_ = Mode::Compose;
  space_ = firstFlipbook ? Space::Draw : Space::Stage;
  selContent_ = firstFlipbook;
  multi_.clear();
  drawContent_ = firstFlipbook;
  drawFt_ = 0;
  drawLocal_ = 0;
  playhead_ = 0; playing_ = false; stroke_.reset(); ptr_.clear();
  resetView();
  bump();
  return true;
}

void Engine::closeMovie() {
  std::scoped_lock lk(mu_);
  if (!mv_) return;
  stroke_.reset();
  animStroke_.reset();
  strokeActive_ = false;
  saveLocked(true);
  mv_.reset();
  hist_.clear();
  playing_ = false;
  bump();
}

bool Engine::deleteMovieFile(const std::string& path) {
  std::scoped_lock lk(mu_);
  std::error_code ec;
  fs::remove(path, ec);
  fs::remove(path + ".meta", ec);
  fs::remove(path + ".png", ec);
  return !fs::exists(path, ec);
}

bool Engine::saveMovie() {
  std::scoped_lock lk(mu_);
  return saveLocked(false);
}

bool Engine::saveLocked(bool prune) {
  if (!mv_ || path_.empty()) return false;
  if (prune) {
    std::set<Id> used;
    for (const auto& t : mv_->s.tracks)
      for (const auto& c : t.contents) {
        if (c.art) used.insert(c.art);
        for (const auto& ft : c.ftracks) for (const auto& f : ft.frames) if (f.art) used.insert(f.art);
      }
    std::erase_if(mv_->arts, [&](const auto& kv) { return !used.contains(kv.first); });
    hist_.clear();
  }
  const bool ok = saveMovieFile(*mv_, path_);
  const Raster th = renderStage(*mv_, 0, 320, std::max(1, 320 * mv_->height / mv_->width), true);
  const auto png = encodePng(th.w, th.h, toStraightAlpha(th).data());
  std::ofstream(path_ + ".png", std::ios::binary).write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
  std::ofstream meta(path_ + ".meta");
  meta << "name=" << mv_->name << "\nw=" << mv_->width << "\nh=" << mv_->height << "\nfps=" << mv_->fps
       << "\nframes=" << mv_->duration() << "\n";
  return ok;
}

// ===================== utilidades =====================
void Engine::bump(bool structural) {
  if (structural) structVersion_.fetch_add(1);
  dirty_ = true;
}

Content* Engine::selected() { return mv_ && selContent_ ? findContent(*mv_, selContent_) : nullptr; }
Content* Engine::drawing() { return mv_ && drawContent_ ? findContent(*mv_, drawContent_) : nullptr; }

int Engine::localFrame(const Content& c) const {
  return std::clamp(playhead_.load() - c.start, 0, std::max(0, c.dur - 1));
}

bool Engine::edit(const std::function<bool()>& f) {
  Structure before = mv_->s;
  if (!f()) { mv_->s = std::move(before); return false; }
  hist_.push(std::make_unique<StructCmd>(std::move(before), mv_->s));
  bump(true);
  return true;
}

void Engine::setSurface(int w, int h) {
  std::scoped_lock lk(mu_);
  const bool first = vp_.sw <= 1;
  vp_.sw = std::max(1, w);
  vp_.sh = std::max(1, h);
  if (first) resetView();
  dirty_ = true;
}

void Engine::resetView() {
  vp_.pan = {};
  vp_.rot = 0;
  if (mv_) vp_.zoom = std::min(float(vp_.sw) * 0.9f / float(mv_->width), float(vp_.sh) * 0.88f / float(mv_->height));
  dirty_ = true;
}

Mat3 Engine::viewMatrix() const {
  const float w = mv_ ? float(mv_->width) : 1.0f, h = mv_ ? float(mv_->height) : 1.0f;
  return Mat3::translate({float(vp_.sw) * 0.5f + vp_.pan.x, float(vp_.sh) * 0.5f + vp_.pan.y}) * Mat3::rotate(vp_.rot) *
         Mat3::scale(vp_.zoom, vp_.zoom) * Mat3::translate({-w * 0.5f, -h * 0.5f});
}

Vec2 Engine::toStage(Vec2 s) const { return viewMatrix().inverse().apply(s); }

void Engine::setPlayhead(int f) {
  playhead_ = std::max(0, f);
  dirty_ = true;
}

void Engine::stopPlayback() {
  if (perfDown_) endPerform();
  playing_ = false;
  acc_ = 0;
  dirty_ = true;
}

std::uint32_t Engine::artVersion(Id art) const {
  std::uint32_t v = 17;
  if (Bitmap* bm = mv_ ? mv_->art(art) : nullptr) bm->forEachTile([&](int, int, const Tile& t) { v = v * 31 + t.version; });
  return v;
}

// ===================== tick / reprodução =====================
bool Engine::tick(double dt) {
  std::scoped_lock lk(mu_);
  if (animStroke_ && !ptr_.empty()) { animStroke_->hold(float(std::clamp(dt, 0.0, 0.1))); dirty_ = true; }
  if (mv_ && playing_) {
    acc_ += dt;
    const int adv = int(acc_ * mv_->fps);
    if (adv > 0) {
      acc_ -= double(adv) / mv_->fps;
      if (space_ == Space::Draw) {
        if (Content* c = drawing()) drawLocal_ = (drawLocal_ + adv) % std::max(1, c->dur);
      } else if (perfDown_) {
        for (int i = 0; i < adv; ++i) {
          setPlayhead(playhead_ + 1);
          if (Content* c = selected()) rec_.sample(playhead_ - c->start, perfTarget_);
        }
        structVersion_.fetch_add(1);
      } else {
        const int dur = mv_->duration();
        setPlayhead((playhead_ + adv) % std::max(1, dur));
      }
      dirty_ = true;
    }
  }
  return dirty_.load();
}

// ===================== toque =====================
void Engine::touch(const TouchEvent& e) {
  std::scoped_lock lk(mu_);
  if (!mv_) return;
  const Vec2 pos{e.x, e.y};
  if (e.action == 0) {  // down
    const bool stylus = e.toolType == 2 || e.toolType == 4;
    if (!stylus && stylusDown_) return;  // rejeição de palma
    if (stylus) stylusDown_ = true;
    ptr_[e.pointer] = {pos, pos, e.pressure, e.tiltX, e.tiltY, e.rotation, e.tangentialPressure, e.timeMs};
    if (ptr_.size() == 1) {
      panning_ = false;
      if (space_ == Space::Draw) {
        beginStroke(ptr_[e.pointer], e.toolType);
      } else if (mode_ == Mode::Perform) {
        if (!selected()) { const Id id = pickContent(toStage(pos)); if (id) { selContent_ = id; bump(true); } }
        if (selected()) startPerform(); else panning_ = true;
      } else {
        beginDrag(toStage(pos), pos);
      }
    } else if (ptr_.size() == 2) {
      if (stroke_ || animStroke_) endStroke(true);
      if (handle_ != Handle::None) { handle_ = Handle::None; if (dragChanged_) endDrag(); }
      if (!(perfDown_)) startViewGesture();
    }
    dirty_ = true;
    return;
  }
  auto it = ptr_.find(e.pointer);
  if (it == ptr_.end()) return;
  if (e.action == 1) {  // move
    const std::int64_t previousTime = it->second.timeMs;
    it->second.prev = it->second.p;
    it->second.p = pos;
    it->second.pressure = e.pressure;
    it->second.tiltX = e.tiltX; it->second.tiltY = e.tiltY;
    it->second.rotation = e.rotation; it->second.tangentialPressure = e.tangentialPressure; it->second.timeMs = e.timeMs;
    if (ptr_.size() >= 2 && perfDown_) {
      auto a = ptr_.begin(), b = std::next(a);
      const Vec2 pa = toStage(a->second.prev), pb = toStage(b->second.prev);
      const Vec2 ca = toStage(a->second.p), cb = toStage(b->second.p);
      const Vec2 dm = mid(ca, cb) - mid(pa, pb);
      const float d0 = (pb - pa).length(), d1 = (cb - ca).length();
      if (d0 > 1e-3f && d1 > 1e-3f) {
        perfTarget_[2] *= d1 / d0;
        perfTarget_[3] *= d1 / d0;
        perfTarget_[4] += angleOf(cb - ca) - angleOf(pb - pa);
      }
      perfTarget_[0] += dm.x;
      perfTarget_[1] += dm.y;
    } else if (ptr_.size() >= 2 && viewGesture_) {
      updateViewGesture();
    } else if (ptr_.size() == 1) {
      if (space_ == Space::Draw) {
        if (stroke_ || animStroke_) {
          const Vec2 stage = toStage(pos);
          if (animStroke_) {
            ab::InputSample sample;
            sample.x = stage.x; sample.y = stage.y; sample.pressure = std::clamp(e.pressure, 0.0f, 1.0f);
            sample.tiltX = e.tiltX; sample.tiltY = e.tiltY; sample.rotation = e.rotation; sample.tangentialPressure = e.tangentialPressure;
            const auto elapsed = (e.timeMs > previousTime && previousTime > 0) ? e.timeMs - previousTime : 16;
            sample.dt = std::clamp(float(elapsed) / 1000.0f, 1.0f / 240.0f, 0.1f);
            animStroke_->move(sample);
          } else {
            const auto elapsed = (e.timeMs > previousTime && previousTime > 0) ? e.timeMs - previousTime : 16;
            const float dt = std::clamp(float(elapsed) / 1000.0f, 1.0f / 240.0f, 0.1f);
            stroke_->add(stage, e.pressure, dt);
          }
        }
      } else if (perfDown_) {
        const Vec2 d = toStage(pos) - toStage(it->second.prev);
        perfTarget_[0] += d.x;
        perfTarget_[1] += d.y;
      } else if (handle_ != Handle::None) {
        updateDrag(toStage(pos));
      } else if (panning_) {
        vp_.pan = vp_.pan + (pos - it->second.prev);
      }
    }
    dirty_ = true;
    return;
  }
  // up / cancel
  if (e.toolType == 2 || e.toolType == 4) stylusDown_ = false;
  const std::size_t before = ptr_.size();
  if (e.action == 2 && before == 1 && (stroke_ || animStroke_) && space_ == Space::Draw) {
    const std::int64_t previousTime = it->second.timeMs;
    const Vec2 stage = toStage(pos);
    if (animStroke_) {
      ab::InputSample sample;
      sample.x = stage.x; sample.y = stage.y;
      sample.pressure = std::clamp(e.pressure, 0.0f, 1.0f);
      sample.tiltX = e.tiltX; sample.tiltY = e.tiltY;
      sample.rotation = e.rotation; sample.tangentialPressure = e.tangentialPressure;
      const auto elapsed = (e.timeMs > previousTime && previousTime > 0) ? e.timeMs - previousTime : 16;
      sample.dt = std::clamp(float(elapsed) / 1000.0f, 1.0f / 240.0f, 0.1f);
      animStroke_->move(sample);
    } else if (stroke_) {
      const auto elapsed = (e.timeMs > previousTime && previousTime > 0) ? e.timeMs - previousTime : 16;
      const float dt = std::clamp(float(elapsed) / 1000.0f, 1.0f / 240.0f, 0.1f);
      stroke_->add(stage, std::clamp(e.pressure, 0.0f, 1.0f), dt);
    }
  }
  ptr_.erase(it);
  if (before == 1) {
    if (stroke_ || animStroke_) endStroke(e.action == 3);
    if (perfDown_) endPerform();
    if (handle_ != Handle::None) endDrag();
    panning_ = false;
  }
  if (ptr_.size() < 2) viewGesture_ = false;
  if (ptr_.empty()) stylusDown_ = false;
  dirty_ = true;
}

void Engine::startViewGesture() {
  auto a = ptr_.begin(), b = std::next(a);
  viewGesture_ = true;
  gv0_ = vp_;
  g0Mid_ = mid(a->second.p, b->second.p);
  g0Dist_ = std::max(1.0f, (b->second.p - a->second.p).length());
  g0Ang_ = angleOf(b->second.p - a->second.p);
  g0Anchor_ = toStage(g0Mid_);
}

void Engine::updateViewGesture() {
  auto a = ptr_.begin(), b = std::next(a);
  const Vec2 m = mid(a->second.p, b->second.p);
  const float dist = std::max(1.0f, (b->second.p - a->second.p).length());
  vp_.zoom = std::clamp(gv0_.zoom * dist / g0Dist_, 0.02f, 40.0f);
  vp_.rot = gv0_.rot + angleOf(b->second.p - a->second.p) - g0Ang_;
  const Vec2 center{float(vp_.sw) * 0.5f, float(vp_.sh) * 0.5f};
  const Vec2 off = Mat3::rotate(vp_.rot).apply({(g0Anchor_.x - mv_->width * 0.5f) * vp_.zoom, (g0Anchor_.y - mv_->height * 0.5f) * vp_.zoom});
  vp_.pan = m - center - off;
}

Id Engine::pickContent(Vec2 stage) {
  const int f = playhead_;
  for (const auto& t : mv_->s.tracks) {
    if (!t.visible) continue;
    for (const auto& c : t.contents) {
      if (!c.visible || f < c.start || f >= c.end()) continue;
      Vec2 q[4];
      contentBounds(*mv_, c, f - c.start, q);
      if (pointInPolygon(stage, std::vector<Vec2>(q, q + 4))) return c.id;
    }
  }
  return 0;
}

Engine::Handle Engine::hitHandle(Content& c, Vec2 stage) {
  const int local = localFrame(c);
  Vec2 q[4];
  contentBounds(*mv_, c, local, q);
  const float r = 30.0f / std::max(0.01f, vp_.zoom);
  for (const auto& p : q) if ((stage - p).length() < r) return Handle::Scale;
  const Vec2 top = mid(q[0], q[1]), ctr = mid(q[0], q[2]);
  const Vec2 dir = top - ctr;
  const float len = std::max(1.0f, dir.length());
  const Vec2 rot = top + dir * (r * 1.6f / len);
  if ((stage - rot).length() < r) return Handle::Rotate;
  if (pointInPolygon(stage, std::vector<Vec2>(q, q + 4))) return Handle::Move;
  return Handle::None;
}

void Engine::beginDrag(Vec2 stage, Vec2 screen) {
  (void)screen;
  Content* c = selected();
  const int f = playhead_;
  Handle h = Handle::None;
  if (c && f >= c->start && f < c->end()) h = hitHandle(*c, stage);
  if (h == Handle::None) {
    const Id id = pickContent(stage);
    if (id) {
      selContent_ = id;
      multi_.clear();
      c = selected();
      h = Handle::Move;
      bump(true);
    } else {
      if (selContent_) { selContent_ = 0; bump(true); }
      panning_ = true;
      return;
    }
  }
  const int local = localFrame(*c);
  dragOrig_ = c->base;
  if (mode_ == Mode::Keyframe) {
    const KeyTrack* kt = c->keyTrack(KeyKind::MoveScale);
    dragOrig_ = kt ? kt->eval(local) : defaultParams(KeyKind::MoveScale);
  }
  handle_ = h;
  dragStart_ = stage;
  dragCenter_ = contentMatrix(*mv_, *c, local).apply({mv_->width * 0.5f, mv_->height * 0.5f});
  dragBefore_ = mv_->s;
  dragChanged_ = false;
}

void Engine::updateDrag(Vec2 stage) {
  Content* c = selected();
  if (!c) return;
  Params p = dragOrig_;
  switch (handle_) {
    case Handle::Move:
      p[0] = dragOrig_[0] + (stage.x - dragStart_.x);
      p[1] = dragOrig_[1] + (stage.y - dragStart_.y);
      break;
    case Handle::Scale: {
      const float k = std::max(4.0f, (stage - dragCenter_).length()) / std::max(4.0f, (dragStart_ - dragCenter_).length());
      p[2] = dragOrig_[2] * k;
      p[3] = dragOrig_[3] * k;
      break;
    }
    case Handle::Rotate:
      p[4] = dragOrig_[4] + angleOf(stage - dragCenter_) - angleOf(dragStart_ - dragCenter_);
      break;
    case Handle::None: return;
  }
  if (mode_ == Mode::Keyframe) c->ensureKeyTrack(KeyKind::MoveScale).set(localFrame(*c), p, lastEase_);
  else c->base = p;
  dragChanged_ = true;
}

void Engine::endDrag() {
  if (dragChanged_) {
    hist_.push(std::make_unique<StructCmd>(std::move(dragBefore_), mv_->s));
    bump(true);
  }
  handle_ = Handle::None;
  dragChanged_ = false;
}

void Engine::startPerform() {
  Content* c = selected();
  if (!c) return;
  stopPlayback();
  const int local = std::max(0, playhead_ - c->start);
  const KeyTrack* kt = c->keyTrack(KeyKind::MoveScale);
  perfBase_ = kt && !kt->empty() ? kt->eval(local) : defaultParams(KeyKind::MoveScale);
  perfTarget_ = perfBase_;
  dragBefore_ = mv_->s;
  rec_.begin(*c, local, motionFilter_);
  rec_.sample(local, perfTarget_);
  perfDown_ = true;
  playing_ = true;
  acc_ = 0;
}

void Engine::endPerform() {
  rec_.end();
  perfDown_ = false;
  playing_ = false;
  hist_.push(std::make_unique<StructCmd>(std::move(dragBefore_), mv_->s));
  bump(true);
}

void Engine::beginStroke(const Ptr& p, int toolType) {
  Content* c = drawing();
  if (!c) return;
  strokeBefore_ = mv_->s;
  strokeCreatedFrame_ = false;
  Id art = 0;
  if (c->type == ContentType::Drawing) {
    art = c->art;
  } else {
    if (drawFt_ < 0 || drawFt_ >= int(c->ftracks.size()) || !c->ftracks[drawFt_].visible) return;
    const Frame* f = frameAt(c->ftracks[drawFt_], drawLocal_);
    strokeCreatedFrame_ = !(f && f->art);
    art = ensureFrameAt(*mv_, *c, drawFt_, drawLocal_);
  }
  Bitmap* bm = mv_->art(art);
  if (!bm) return;
  strokeArt_ = art;
  const bool erasing = toolType == 4 || brush_.kind == BrushKind::Erase;
  const bool smudging = brush_.kind == BrushKind::Smudge;
  std::string id = animBrushId_;
  const ab::BrushEntry* entry = animBrushReady_ ? ab::BrushLibrary::instance().find(id) : nullptr;
  if (erasing && (!entry || !entry->info.isEraser)) { id = animBrushEraserId_; entry = id.empty() ? nullptr : ab::BrushLibrary::instance().find(id); }
  else if (!erasing && entry && entry->info.isEraser) { id = animBrushDefaultId_; entry = ab::BrushLibrary::instance().find(id); }
  if (animBrushReady_ && !smudging && entry) {
    ab::StrokeParams params;
    params.color = {brush_.color.r, brush_.color.g, brush_.color.b, brush_.color.a};
    params.color2 = entry->info.suggestedColor2;
    params.size = std::clamp(brush_.size * 0.5f, entry->info.minSize, entry->info.maxSize);
    params.opacity = brush_.opacity;
    params.seed = std::uint32_t(drawLocal_.load() + 1) * 2654435761u;
    params.frame = drawLocal_.load();
    params.time = float(drawLocal_.load()) / float(std::max(1, mv_->fps));
    const float smoothing = brush_.stabilizer == StabilizerMode::Smoothing ? brush_.smoothing : 0.0f;
    animStroke_ = std::make_unique<AnimBrushStroke>(*bm, id, params, animBrushParams_, smoothing, brushDynamics_);
    if (animStroke_->valid()) {
      const Vec2 stage = toStage(p.p);
      ab::InputSample sample;
      sample.x=stage.x; sample.y=stage.y; sample.pressure=std::clamp(p.pressure,0.0f,1.0f);
      sample.tiltX=p.tiltX; sample.tiltY=p.tiltY; sample.rotation=p.rotation; sample.tangentialPressure=p.tangentialPressure; sample.dt=1.0f/60.0f;
      animStroke_->begin(sample); strokeActive_ = true; return;
    }
    animStroke_.reset();
  }
  BrushParams bp = brush_;
  if (toolType == 4) bp.kind = BrushKind::Erase;
  stroke_ = std::make_unique<Stroke>(*bm, bp);
  stroke_->add(toStage(p.p), p.pressure);
  strokeActive_ = true;
}

void Engine::endStroke(bool cancel) {
  if (!stroke_ && !animStroke_) return;
  std::vector<TileDelta> deltas;
  if (cancel) {
    if (animStroke_) animStroke_->cancel(); else stroke_->cancel();
    if (strokeCreatedFrame_) mv_->s = strokeBefore_;
  } else {
    if (animStroke_) deltas = animStroke_->finish();
    else { stroke_->finish(); deltas = stroke_->takeDeltas(); }
    auto group = std::make_unique<GroupCmd>();
    if (strokeCreatedFrame_) group->cmds.push_back(std::make_unique<StructCmd>(strokeBefore_, mv_->s));
    if (!deltas.empty()) group->cmds.push_back(std::make_unique<TileCmd>(strokeArt_, std::move(deltas)));
    if (!group->cmds.empty()) hist_.push(std::move(group));
  }
  stroke_.reset(); animStroke_.reset();
  strokeActive_ = false;
  bump(strokeCreatedFrame_ || !cancel);
}


bool Engine::colorDrop(Vec2 screen) {
  if (!mv_ || space_ != Space::Draw || playing_ || stroke_ || animStroke_) return false;
  Content* c = drawing();
  if (!c) return false;

  Structure before = mv_->s;
  bool createdFrame = false;
  Id art = 0;
  if (c->type == ContentType::Drawing) {
    art = c->art;
  } else {
    if (drawFt_ < 0 || drawFt_ >= int(c->ftracks.size()) || !c->ftracks[drawFt_].visible) return false;
    const Frame* frame = frameAt(c->ftracks[drawFt_], drawLocal_);
    createdFrame = !(frame && frame->art);
    art = ensureFrameAt(*mv_, *c, drawFt_, drawLocal_);
  }

  Bitmap* bitmap = mv_->art(art);
  if (!bitmap) {
    if (createdFrame) mv_->s = std::move(before);
    return false;
  }

  const Vec2 stage = toStage(screen);
  const int sx = int(std::floor(stage.x));
  const int sy = int(std::floor(stage.y));
  if (sx < 0 || sy < 0 || sx >= bitmap->width() || sy >= bitmap->height()) {
    if (createdFrame) mv_->s = std::move(before);
    return false;
  }

  std::uint8_t target[4]{};
  bitmap->getPixel(sx, sy, target);
  const std::array<std::uint8_t, 4> replacement{
    std::uint8_t(std::clamp(int(brush_.color.r * 255.0f + 0.5f), 0, 255)),
    std::uint8_t(std::clamp(int(brush_.color.g * 255.0f + 0.5f), 0, 255)),
    std::uint8_t(std::clamp(int(brush_.color.b * 255.0f + 0.5f), 0, 255)),
    std::uint8_t(std::clamp(int(brush_.color.a * 255.0f + 0.5f), 0, 255))
  };
  if (std::equal(replacement.begin(), replacement.end(), target)) {
    if (createdFrame) mv_->s = std::move(before);
    return false;
  }

  constexpr int tolerance = 18;
  auto matches = [&](int x, int y) {
    if (x < 0 || y < 0 || x >= bitmap->width() || y >= bitmap->height()) return false;
    std::uint8_t pixel[4]{};
    bitmap->getPixel(x, y, pixel);
    if (std::equal(replacement.begin(), replacement.end(), pixel)) return false;
    for (int channel = 0; channel < 4; ++channel) {
      if (std::abs(int(pixel[channel]) - int(target[channel])) > tolerance) return false;
    }
    return true;
  };

  struct SpanSeed { int x; int y; };
  std::vector<SpanSeed> pending{{sx, sy}};
  std::unordered_map<int, TileDelta> deltas;
  std::unordered_map<int, Tile*> writableTiles;
  std::size_t changedPixels = 0;

  auto paintPixel = [&](int x, int y) {
    const int tx = x / kTile;
    const int ty = y / kTile;
    const int key = ty * 4096 + tx;
    auto it = deltas.find(key);
    if (it == deltas.end()) {
      TileDelta delta;
      delta.tx = tx;
      delta.ty = ty;
      if (Tile* old = bitmap->tile(tx, ty)) delta.before.assign(old->px.begin(), old->px.end());
      deltas.emplace(key, std::move(delta));
      writableTiles[key] = &bitmap->ensure(tx, ty);
    }
    Tile* tile = writableTiles[key];
    const std::size_t offset =
        (std::size_t(y % kTile) * std::size_t(kTile) + std::size_t(x % kTile)) * 4;
    for (int channel = 0; channel < 4; ++channel) {
      tile->px[offset + std::size_t(channel)] = replacement[std::size_t(channel)];
    }
    ++changedPixels;
  };

  while (!pending.empty()) {
    const SpanSeed seed = pending.back();
    pending.pop_back();
    if (!matches(seed.x, seed.y)) continue;

    int left = seed.x;
    int right = seed.x;
    while (left > 0 && matches(left - 1, seed.y)) --left;
    while (right + 1 < bitmap->width() && matches(right + 1, seed.y)) ++right;
    for (int x = left; x <= right; ++x) paintPixel(x, seed.y);

    for (const int adjacentY : {seed.y - 1, seed.y + 1}) {
      if (adjacentY < 0 || adjacentY >= bitmap->height()) continue;
      bool inRun = false;
      for (int x = left; x <= right; ++x) {
        const bool same = matches(x, adjacentY);
        if (same && !inRun) pending.push_back({x, adjacentY});
        inRun = same;
      }
    }
  }

  if (changedPixels == 0) {
    if (createdFrame) mv_->s = std::move(before);
    return false;
  }

  std::vector<TileDelta> completed;
  completed.reserve(deltas.size());
  for (auto& [key, delta] : deltas) {
    Tile* tile = writableTiles[key];
    tile->touch();
    delta.after.assign(tile->px.begin(), tile->px.end());
    completed.push_back(std::move(delta));
  }

  auto group = std::make_unique<GroupCmd>();
  if (createdFrame) group->cmds.push_back(std::make_unique<StructCmd>(std::move(before), mv_->s));
  group->cmds.push_back(std::make_unique<TileCmd>(art, std::move(completed)));
  hist_.push(std::move(group));
  bump(createdFrame);
  return true;
}

// ===================== snapshot p/ renderizador =====================
RenderSnapshot Engine::snapshot() {
  std::scoped_lock lk(mu_);
  RenderSnapshot s;
  s.surfaceW = vp_.sw;
  s.surfaceH = vp_.sh;
  s.view = viewMatrix();
  if (!mv_) return s;
  s.hasMovie = true;
  s.stageW = mv_->width;
  s.stageH = mv_->height;
  if (space_ == Space::Draw) {
    s.drawMode = true;
    if (const Content* c = drawing()) {
      buildDrawScene(*mv_, *c, drawLocal_, s.items);
      if (onionOn_ && c->type == ContentType::Flipbook && !playing_) buildOnion(*mv_, *c, drawFt_, drawLocal_, onionBefore_, onionAfter_, s.onion);
    }
  } else {
    buildScene(*mv_, playhead_, s.items);
    if (const Content* c = selected(); c && playhead_ >= c->start && playhead_ < c->end() && !playing_) {
      s.hasSelection = true;
      contentBounds(*mv_, *c, playhead_ - c->start, s.selCorners);
      const Vec2 top = mid(s.selCorners[0], s.selCorners[1]), ctr = mid(s.selCorners[0], s.selCorners[2]);
      const Vec2 dir = top - ctr;
      const float len = std::max(1.0f, dir.length());
      s.rotateHandle = top + dir * (48.0f / std::max(0.01f, vp_.zoom) / len);
    }
  }
  return s;
}

// ===================== miniaturas / exportação =====================
std::vector<std::uint32_t> Engine::thumbnail(Id art, int heightPx) {
  std::scoped_lock lk(mu_);
  if (!mv_ || !mv_->art(art)) return {};
  heightPx = std::clamp(heightPx, 8, 256);
  const auto key = std::make_tuple(art, artVersion(art), heightPx);
  if (auto it = thumbCache_.find(key); it != thumbCache_.end()) return it->second;
  const int w = std::max(8, heightPx * mv_->width / mv_->height);
  DrawItem item;
  item.art = art;
  const Raster r = renderItems(*mv_, {item}, w, heightPx, true);
  std::vector<std::uint32_t> out(std::size_t(w) * heightPx);
  for (std::size_t i = 0; i < out.size(); ++i)
    out[i] = 0xFF000000u | (std::uint32_t(r.rgba[i * 4]) << 16) | (std::uint32_t(r.rgba[i * 4 + 1]) << 8) | r.rgba[i * 4 + 2];
  if (thumbCache_.size() > 600) thumbCache_.clear();
  thumbCache_[key] = out;
  return out;
}

int Engine::movieFrames() { std::scoped_lock lk(mu_); return mv_ ? mv_->duration() : 0; }
int Engine::movieFps() { std::scoped_lock lk(mu_); return mv_ ? mv_->fps : 12; }

Raster Engine::renderFrame(int frame, int w, int h) {
  std::scoped_lock lk(mu_);
  if (!mv_) return {};
  return renderStage(*mv_, frame, w, h, true);
}

bool Engine::exportPngSequence(const std::string& dir) {
  const int n = movieFrames();
  int w = 0, h = 0;
  { std::scoped_lock lk(mu_); if (!mv_) return false; w = mv_->width; h = mv_->height; }
  std::error_code ec;
  fs::create_directories(dir, ec);
  exportProgress_ = 0;
  for (int f = 0; f < n; ++f) {
    Raster r;
    { std::scoped_lock lk(mu_); r = renderStage(*mv_, f, w, h, false); }
    const auto png = encodePng(r.w, r.h, toStraightAlpha(r).data());
    char name[32];
    std::snprintf(name, sizeof name, "frame_%04d.png", f + 1);
    std::ofstream out(fs::path(dir) / name, std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(png.data()), std::streamsize(png.size()));
    exportProgress_ = (f + 1) * 100 / std::max(1, n);
  }
  return true;
}

}  // namespace pd
