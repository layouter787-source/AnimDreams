// Tabela de comandos (Kotlin -> núcleo) e serialização do estado (núcleo -> Kotlin).
#include <algorithm>

#include "engine.hpp"
#include "json_writer.hpp"

namespace pd {
namespace {

double A(const Args& a, std::size_t i, double def = 0.0) { return i < a.size() ? a[i] : def; }

Params keyParams(const Args& a, std::size_t from) {
  Params p{};
  for (std::size_t i = 0; i < p.size(); ++i) p[i] = float(A(a, from + i));
  return p;
}

}  // namespace

const std::unordered_map<std::string, Engine::Cmd>& Engine::commands() {
  static const std::unordered_map<std::string, Cmd> table = [] {
    std::unordered_map<std::string, Cmd> t;
    using S = const std::string&;
    using R = const Args&;

    // ---------- transporte / modos ----------
    t["play"] = [](Engine& e, S, R a) {
      if (!e.mv_ || e.perfDown_) return false;
      if (A(a, 0, 1) > 0.5) {
        e.playing_ = true;
        e.acc_ = 0;
        if (e.space_ == Space::Stage && e.playhead_ >= e.mv_->duration() - 1) e.setPlayhead(0);
      } else {
        e.stopPlayback();
      }
      e.bump(false);
      return true;
    };
    t["seek"] = [](Engine& e, S, R a) {
      if (!e.mv_) return false;
      if (e.space_ == Space::Draw) {
        if (Content* c = e.drawing()) e.drawLocal_ = std::clamp(int(A(a, 0)), 0, std::max(0, c->dur - 1));
      } else {
        e.setPlayhead(int(A(a, 0)));
      }
      e.bump(false);
      return true;
    };
    t["mode"] = [](Engine& e, S, R a) { e.mode_ = Mode(std::clamp(int(A(a, 0)), 0, 2)); e.bump(); return true; };
    t["motionFilter"] = [](Engine& e, S, R a) { e.motionFilter_ = clamp01(float(A(a, 0))); e.bump(); return true; };
    t["resetView"] = [](Engine& e, S, R) { e.resetView(); return true; };
    t["undo"] = [](Engine& e, S, R) {
      if (!e.mv_ || e.perfDown_) return false;
      const bool ok = e.hist_.undo(*e.mv_);
      if (!e.selected()) e.selContent_ = 0;
      e.bump();
      return ok;
    };
    t["redo"] = [](Engine& e, S, R) {
      if (!e.mv_ || e.perfDown_) return false;
      const bool ok = e.hist_.redo(*e.mv_);
      if (!e.selected()) e.selContent_ = 0;
      e.bump();
      return ok;
    };
    t["save"] = [](Engine& e, S, R) { return e.saveLocked(false); };
    t["audioAdd"] = [](Engine& e, S path, R a) {
      if (path.empty() || path.size() > 4096) return false;
      return e.edit([&] {
        AudioClip clip;
        clip.id = e.mv_->newId();
        const auto slash = path.find_last_of("/\\");
        clip.name = slash == std::string::npos ? path : path.substr(slash + 1);
        clip.path = path;
        clip.start = std::max(0, int(A(a, 0, e.playhead_.load())));
        clip.dur = std::clamp(int(A(a, 1, e.mv_->fps * 3)), 1, 60 * 60 * e.mv_->fps);
        clip.gain = 1.0f;
        e.mv_->s.audioClips.push_back(std::move(clip));
        return true;
      });
    };
    t["audioMove"] = [](Engine& e, S, R a) {
      return e.edit([&] {
        const Id id = Id(A(a, 0));
        const int start = std::max(0, int(A(a, 1)));
        for (auto& clip : e.mv_->s.audioClips) if (clip.id == id) { clip.start = start; return true; }
        return false;
      });
    };
    t["audioDelete"] = [](Engine& e, S, R a) {
      return e.edit([&] {
        const auto removed = std::erase_if(e.mv_->s.audioClips, [&](const AudioClip& clip) { return clip.id == Id(A(a, 0)); });
        return removed > 0;
      });
    };
    t["audioGain"] = [](Engine& e, S, R a) {
      return e.edit([&] {
        for (auto& clip : e.mv_->s.audioClips) if (clip.id == Id(A(a, 0))) {
          clip.gain = std::clamp(float(A(a, 1, 1)), 0.0f, 2.0f);
          return true;
        }
        return false;
      });
    };

    // ---------- timeline ----------
    t["addTrack"] = [](Engine& e, S, R a) { return e.edit([&] { return addTrack(*e.mv_, int(A(a, 0, -1))) != 0; }); };
    t["addFlipbook"] = [](Engine& e, S, R a) {
      Id tid = Id(A(a, 0));
      if (!tid && !e.mv_->s.tracks.empty()) tid = e.mv_->s.tracks.front().id;
      return e.edit([&] {
        const Id id = addFlipbook(*e.mv_, tid, int(A(a, 1, e.playhead_.load())), int(A(a, 2)));
        if (id) {
          e.selContent_ = id;
          e.drawContent_ = id;
          e.drawFt_ = 0;
          e.drawLocal_ = 0;
          e.stopPlayback();
          e.space_ = Space::Draw;
          e.resetView();
        }
        return id != 0;
      });
    };
    t["addDrawing"] = [](Engine& e, S, R a) {
      Id tid = Id(A(a, 0));
      if (!tid && !e.mv_->s.tracks.empty()) tid = e.mv_->s.tracks.front().id;
      return e.edit([&] {
        const Id id = addDrawing(*e.mv_, tid, int(A(a, 1, e.playhead_.load())), int(A(a, 2)));
        if (id) e.selContent_ = id;
        return id != 0;
      });
    };
    t["delContent"] = [](Engine& e, S, R a) {
      return e.edit([&] { const bool ok = deleteContent(*e.mv_, Id(A(a, 0))); if (ok) { e.selContent_ = 0; e.multi_.erase(Id(A(a, 0))); } return ok; });
    };
    t["dupContent"] = [](Engine& e, S, R a) {
      return e.edit([&] { const Id id = duplicateContent(*e.mv_, Id(A(a, 0))); if (id) e.selContent_ = id; return id != 0; });
    };
    t["moveContent"] = [](Engine& e, S, R a) { return e.edit([&] { return moveContent(*e.mv_, Id(A(a, 0)), int(A(a, 1)), Id(A(a, 2))); }); };
    t["trimContent"] = [](Engine& e, S, R a) { return e.edit([&] { return trimContent(*e.mv_, Id(A(a, 0)), int(A(a, 1)), int(A(a, 2))); }); };
    t["splitContent"] = [](Engine& e, S, R a) {
      Id id = Id(A(a, 0));
      if (!id) id = e.selContent_;
      return e.edit([&] { const Id n = splitContent(*e.mv_, id, int(A(a, 1, e.playhead_.load()))); if (n) e.selContent_ = n; return n != 0; });
    };
    t["selectContent"] = [](Engine& e, S, R a) {
      e.selContent_ = Id(A(a, 0));
      e.multi_.clear();
      e.bump();
      return true;
    };
    t["multiToggle"] = [](Engine& e, S, R a) {
      const Id id = Id(A(a, 0));
      if (e.selContent_ && !e.multi_.contains(e.selContent_)) e.multi_.insert(e.selContent_);
      if (!e.multi_.erase(id)) e.multi_.insert(id);
      e.bump();
      return true;
    };
    t["multiClear"] = [](Engine& e, S, R) { e.multi_.clear(); e.bump(); return true; };
    t["multiLasso"] = [](Engine& e, S, R a) {  // pontos (frame, linha) do laço desenhado na timeline
      std::vector<Vec2> poly;
      for (std::size_t i = 0; i + 1 < a.size(); i += 2) poly.push_back({float(a[i]), float(a[i + 1])});
      if (poly.size() < 3) return false;
      e.multi_.clear();
      for (std::size_t r = 0; r < e.mv_->s.tracks.size(); ++r)
        for (const auto& c : e.mv_->s.tracks[r].contents)
          for (float fx : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
            for (float fy : {0.2f, 0.5f, 0.8f})
              if (pointInPolygon(Vec2{float(c.start) + fx * float(c.dur), float(r) + fy}, poly)) e.multi_.insert(c.id);
      e.selContent_ = e.multi_.size() == 1 ? *e.multi_.begin() : 0;
      e.bump();
      return !e.multi_.empty();
    };
    t["multiDelete"] = [](Engine& e, S, R) {
      return e.edit([&] {
        std::set<Id> ids = e.multi_;
        if (e.selContent_) ids.insert(e.selContent_);
        bool any = false;
        for (Id id : ids) any = deleteContent(*e.mv_, id) || any;
        e.multi_.clear(); e.selContent_ = 0;
        return any;
      });
    };
    t["multiMove"] = [](Engine& e, S, R a) {
      return e.edit([&] {
        std::set<Id> ids = e.multi_;
        if (e.selContent_) ids.insert(e.selContent_);
        const int d = int(A(a, 0));
        bool any = false;
        std::vector<Id> order(ids.begin(), ids.end());
        std::vector<std::pair<Id, int>> st;
        for (Id id : order) if (Content* c = findContent(*e.mv_, id)) st.push_back({id, c->start});
        std::sort(st.begin(), st.end(), [&](auto& x, auto& y) { return d > 0 ? x.second > y.second : x.second < y.second; });
        for (auto& [id, s0] : st) any = moveContent(*e.mv_, id, std::max(0, s0 + d), 0) || any;
        return any;
      });
    };
    auto copyFn = [](Engine& e) {
      e.clipboard_.clear();
      std::set<Id> ids = e.multi_;
      if (e.selContent_) ids.insert(e.selContent_);
      for (const auto& tr : e.mv_->s.tracks) for (const auto& c : tr.contents) if (ids.contains(c.id)) e.clipboard_.push_back(c);
      return !e.clipboard_.empty();
    };
    t["copy"] = [copyFn](Engine& e, S, R) { return copyFn(e); };
    t["cut"] = [copyFn](Engine& e, S, R) {
      if (!copyFn(e)) return false;
      return e.edit([&] {
        for (const auto& c : e.clipboard_) deleteContent(*e.mv_, c.id);
        e.multi_.clear(); e.selContent_ = 0;
        return true;
      });
    };
    t["paste"] = [](Engine& e, S, R a) {
      if (e.clipboard_.empty()) return false;
      Id tid = Id(A(a, 0));
      if (!tid) { Track* ow = nullptr; if (e.selContent_) findContent(*e.mv_, e.selContent_, &ow); if (!ow && !e.mv_->s.tracks.empty()) ow = &e.mv_->s.tracks.front(); if (ow) tid = ow->id; }
      return e.edit([&] {
        int minStart = e.clipboard_.front().start;
        for (const auto& c : e.clipboard_) minStart = std::min(minStart, c.start);
        bool any = false;
        e.multi_.clear();
        for (const auto& c : e.clipboard_) {
          Content n = cloneContent(*e.mv_, c);
          n.start = e.playhead_ + (c.start - minStart);
          for (int tries = 0; tries < 400; ++tries, n.start += 1) {
            const Id id = placeContent(*e.mv_, tid, n);
            if (id) { e.multi_.insert(id); any = true; break; }
          }
        }
        if (e.multi_.size() == 1) e.selContent_ = *e.multi_.begin();
        return any;
      });
    };
    t["trackVisible"] = [](Engine& e, S, R a) { return e.edit([&] { Track* tr = findTrack(*e.mv_, Id(A(a, 0))); if (tr) tr->visible = A(a, 1, 1) > 0.5; return tr != nullptr; }); };
    t["deleteTrack"] = [](Engine& e, S, R a) {
      return e.edit([&] {
        auto& v = e.mv_->s.tracks;
        const std::size_t n = std::erase_if(v, [&](const Track& tr) { return tr.id == Id(A(a, 0)); });
        if (v.empty()) addTrack(*e.mv_);
        if (!e.selected()) e.selContent_ = 0;
        return n > 0;
      });
    };
    t["trackRename"] = [](Engine& e, S s, R a) { return e.edit([&] { Track* tr = findTrack(*e.mv_, Id(A(a, 0))); if (tr) tr->name = s; return tr != nullptr; }); };
    t["contentRename"] = [](Engine& e, S s, R a) { return e.edit([&] { Content* c = findContent(*e.mv_, Id(A(a, 0))); if (c) c->name = s; return c != nullptr; }); };
    t["contentVisible"] = [](Engine& e, S, R a) { return e.edit([&] { Content* c = findContent(*e.mv_, Id(A(a, 0))); if (c) c->visible = A(a, 1, 1) > 0.5; return c != nullptr; }); };
    t["movieRename"] = [](Engine& e, S s, R) { e.mv_->name = s; e.bump(); return true; };

    // ---------- keyframes ----------
    auto withContent = [](Engine& e, const std::function<bool(Content&, int)>& f) {
      Content* c = e.selected();
      if (!c) return false;
      const int local = e.localFrame(*c);
      return e.edit([&] { return f(*c, local); });
    };
    t["keyAdd"] = [withContent](Engine& e, S, R a) {
      return withContent(e, [&](Content& c, int local) {
        const auto kind = KeyKind(std::clamp(int(A(a, 0)), 0, kKeyKindCount - 1));
        KeyTrack& kt = c.ensureKeyTrack(kind);
        kt.set(local, kt.eval(local), e.lastEase_);
        return true;
      });
    };
    t["keySet"] = [withContent](Engine& e, S, R a) {  // kind, frame(-1=playhead), p0..p4
      return withContent(e, [&](Content& c, int local) {
        const auto kind = KeyKind(std::clamp(int(A(a, 0)), 0, kKeyKindCount - 1));
        const int f = A(a, 1, -1) < 0 ? local : int(A(a, 1));
        c.ensureKeyTrack(kind).set(f, keyParams(a, 2), e.lastEase_);
        return true;
      });
    };
    t["keyDelete"] = [withContent](Engine& e, S, R a) {
      return withContent(e, [&](Content& c, int local) {
        KeyTrack* kt = c.keyTrack(KeyKind(int(A(a, 0))));
        if (!kt) return false;
        const bool ok = kt->remove(int(A(a, 1, local)));
        if (kt->empty()) std::erase_if(c.keys, [&](const KeyTrack& k) { return k.kind == kt->kind; });
        return ok;
      });
    };
    t["keyClear"] = [withContent](Engine& e, S, R a) {
      return withContent(e, [&](Content& c, int) { return std::erase_if(c.keys, [&](const KeyTrack& k) { return k.kind == KeyKind(int(A(a, 0))); }) > 0; });
    };
    t["keyEase"] = [withContent](Engine& e, S, R a) {
      return withContent(e, [&](Content& c, int) {
        KeyTrack* kt = c.keyTrack(KeyKind(int(A(a, 0))));
        Key* k = kt ? kt->find(int(A(a, 1))) : nullptr;
        if (!k) return false;
        k->ease = Easing(std::clamp(int(A(a, 2)), 0, 3));
        e.lastEase_ = k->ease;
        return true;
      });
    };
    t["keyEaseAll"] = [withContent](Engine& e, S, R a) {
      return withContent(e, [&](Content& c, int) {
        KeyTrack* kt = c.keyTrack(KeyKind(int(A(a, 0))));
        if (!kt) return false;
        e.lastEase_ = Easing(std::clamp(int(A(a, 1)), 0, 3));
        kt->setAllEasing(e.lastEase_);
        return true;
      });
    };
    t["keyReverse"] = [withContent](Engine& e, S, R a) {
      return withContent(e, [&](Content& c, int) {
        KeyTrack* kt = c.keyTrack(KeyKind(int(A(a, 0))));
        if (!kt || kt->keys.size() < 2) return false;
        kt->reverse(kt->keys.front().frame, kt->keys.back().frame);
        return true;
      });
    };
    t["keyMove"] = [withContent](Engine& e, S, R a) {
      return withContent(e, [&](Content& c, int) {
        KeyTrack* kt = c.keyTrack(KeyKind(int(A(a, 0))));
        Key* k = kt ? kt->find(int(A(a, 1))) : nullptr;
        if (!k || int(A(a, 2)) < 0) return false;
        const Key copy = *k;
        kt->remove(copy.frame);
        kt->set(int(A(a, 2)), copy.v, copy.ease);
        return true;
      });
    };

    // ---------- modo Desenho / Flipbook ----------
    t["startDraw"] = [](Engine& e, S, R a) {
      Content* c = e.selected();
      if (!c || c->type != ContentType::Flipbook) {
        c = nullptr;
        for (auto& track : e.mv_->s.tracks) {
          for (auto& candidate : track.contents) {
            if (candidate.type == ContentType::Flipbook) { c = &candidate; break; }
          }
          if (c) break;
        }
      }
      if (!c) {
        Id created = 0;
        const int at = std::max(0, e.playhead_.load());
        const bool ok = e.edit([&] {
          for (const auto& track : e.mv_->s.tracks) {
            created = addFlipbook(*e.mv_, track.id, at, int(A(a, 0)));
            if (created) break;
          }
          if (!created) {
            const Id trackId = addTrack(*e.mv_);
            created = addFlipbook(*e.mv_, trackId, at, int(A(a, 0)));
          }
          return created != 0;
        });
        if (!ok) return false;
        c = findContent(*e.mv_, created);
      }
      if (!c || c->ftracks.empty()) return false;
      e.stopPlayback();
      e.drawContent_ = c->id;
      e.selContent_ = c->id;
      e.space_ = Space::Draw;
      e.drawFt_ = std::clamp(e.drawFt_, 0, int(c->ftracks.size()) - 1);
      e.drawLocal_ = e.localFrame(*c);
      e.resetView();
      e.bump();
      return true;
    };
    t["enterDraw"] = [](Engine& e, S, R a) {
      Content* c = findContent(*e.mv_, Id(A(a, 0)));
      if (!c) return false;
      e.stopPlayback();
      e.drawContent_ = c->id;
      e.selContent_ = c->id;
      e.space_ = Space::Draw;
      e.drawFt_ = 0;
      e.drawLocal_ = e.localFrame(*c);
      e.resetView();
      e.bump();
      return true;
    };
    t["exitDraw"] = [](Engine& e, S, R) {
      e.stopPlayback();
      e.space_ = Space::Stage;
      e.resetView();
      e.bump();
      return true;
    };
    t["drawFt"] = [](Engine& e, S, R a) { e.drawFt_ = std::max(0, int(A(a, 0))); e.bump(); return true; };
    auto flip = [](const std::function<bool(Engine&, Content&)>& f) {
      return [f](Engine& e, S, R) {
        Content* c = e.drawing();
        if (!c || c->type != ContentType::Flipbook) return false;
        return e.edit([&] { return f(e, *c); });
      };
    };
    t["addFrame"] = flip([](Engine& e, Content& c) {
      if (e.drawFt_ < 0 || e.drawFt_ >= int(c.ftracks.size())) return false;
      e.drawLocal_ = addFrame(*e.mv_, c, e.drawFt_, e.drawLocal_);
      return true;
    });
    t["dupFrame"] = flip([](Engine& e, Content& c) {
      if (e.drawFt_ < 0 || e.drawFt_ >= int(c.ftracks.size())) return false;
      if (!frameAt(c.ftracks[e.drawFt_], e.drawLocal_)) return false;
      e.drawLocal_ = duplicateFrame(*e.mv_, c, e.drawFt_, e.drawLocal_);
      return true;
    });
    t["addFrameLeft"] = flip([](Engine& e, Content& c) {
      if (e.drawFt_ < 0 || e.drawFt_ >= int(c.ftracks.size())) return false;
      const Id art = e.mv_->newArt();
      const int at = insertFrameAt(*e.mv_, c, e.drawFt_, e.drawLocal_, art);
      if (at < 0) return false;
      e.drawLocal_ = at;
      return true;
    });
    t["addFrameRight"] = flip([](Engine& e, Content& c) {
      if (e.drawFt_ < 0 || e.drawFt_ >= int(c.ftracks.size())) return false;
      const Id art = e.mv_->newArt();
      const int at = insertFrameAt(*e.mv_, c, e.drawFt_, std::min(c.dur, e.drawLocal_ + 1), art);
      if (at < 0) return false;
      e.drawLocal_ = at;
      return true;
    });
    t["copyFrame"] = [](Engine& e, S, R) {
      Content* c = e.drawing();
      if (!c || c->type != ContentType::Flipbook || e.drawFt_ < 0 || e.drawFt_ >= int(c->ftracks.size())) return false;
      const Frame* f = frameAt(c->ftracks[e.drawFt_], e.drawLocal_);
      if (!f || !f->art) return false;
      e.frameClipboard_ = e.mv_->cloneArt(f->art);
      e.hasFrameClipboard_ = true;
      e.bump(false);
      return true;
    };
    auto pasteFrame = [](Engine& e, int offset) {
      Content* c = e.drawing();
      if (!c || c->type != ContentType::Flipbook || !e.hasFrameClipboard_) return false;
      return e.edit([&] {
        const int at = std::clamp(e.drawLocal_ + offset, 0, c->dur);
        const Id art = e.mv_->cloneArt(e.frameClipboard_);
        const int inserted = insertFrameAt(*e.mv_, *c, e.drawFt_, at, art);
        if (inserted < 0) return false;
        e.drawLocal_ = inserted;
        return true;
      });
    };
    t["pasteFrameLeft"] = [pasteFrame](Engine& e, S, R) { return pasteFrame(e, 0); };
    t["pasteFrameRight"] = [pasteFrame](Engine& e, S, R) { return pasteFrame(e, 1); };
    t["delFrame"] = flip([](Engine& e, Content& c) {
      const int ft = e.drawFt_;
      if (ft < 0 || ft >= int(c.ftracks.size())) return false;
      const int removedAt = e.drawLocal_;
      if (!deleteFrame(c, ft, removedAt)) return false;
      const auto& frames = c.ftracks[ft].frames;
      if (frames.empty()) {
        e.drawLocal_ = 0;
      } else if (const Frame* next = frameAt(c.ftracks[ft], std::min(removedAt, c.dur - 1))) {
        e.drawLocal_ = next->start;
      } else {
        e.drawLocal_ = frames.back().start;
      }
      return true;
    });
    t["clearFrame"] = flip([](Engine& e, Content& c) { return clearFrame(*e.mv_, c, e.drawFt_, e.drawLocal_); });
    t["splitFrame"] = flip([](Engine& e, Content& c) { return splitFrame(*e.mv_, c, e.drawFt_, e.drawLocal_); });
    t["fillDur"] = flip([](Engine& e, Content& c) { return fillDuration(c, e.drawFt_, e.drawLocal_); });
    t["addFlipTrack"] = flip([](Engine& e, Content& c) { e.drawFt_ = addFlipTrack(c); return true; });
    t["setDur"] = [](Engine& e, S, R a) {
      Content* c = e.drawing();
      return c && e.edit([&] { return setFrameDuration(*c, e.drawFt_, e.drawLocal_, int(A(a, 0, 1))); });
    };
    t["flipFrames"] = [](Engine& e, S, R a) {
      Content* c = e.drawing();
      return c && e.edit([&] { return flipFrames(*c, e.drawFt_, int(A(a, 0)), int(A(a, 1))); });
    };
    t["ftOpacity"] = [](Engine& e, S, R a) {
      Content* c = e.drawing();
      return c && e.edit([&] { const int i = int(A(a, 0)); if (i < 0 || i >= int(c->ftracks.size())) return false; c->ftracks[i].opacity = clamp01(float(A(a, 1, 1))); return true; });
    };
    t["ftBlend"] = [](Engine& e, S, R a) {
      Content* c = e.drawing();
      return c && e.edit([&] { const int i = int(A(a, 0)); if (i < 0 || i >= int(c->ftracks.size())) return false; c->ftracks[i].blend = Blend(std::clamp(int(A(a, 1)), 0, 3)); return true; });
    };
    t["ftVisible"] = [](Engine& e, S, R a) {
      Content* c = e.drawing();
      return c && e.edit([&] { const int i = int(A(a, 0)); if (i < 0 || i >= int(c->ftracks.size())) return false; c->ftracks[i].visible = A(a, 1, 1) > 0.5; return true; });
    };
    t["ftDelete"] = [](Engine& e, S, R a) {
      Content* c = e.drawing();
      return c && e.edit([&] {
        const int i = int(A(a, 0));
        if (i < 0 || i >= int(c->ftracks.size()) || c->ftracks.size() < 2) return false;
        c->ftracks.erase(c->ftracks.begin() + i);
        e.drawFt_ = std::clamp(e.drawFt_, 0, int(c->ftracks.size()) - 1);
        return true;
      });
    };
    t["ftRename"] = [](Engine& e, S s, R a) {
      Content* c = e.drawing();
      return c && e.edit([&] { const int i = int(A(a, 0)); if (i < 0 || i >= int(c->ftracks.size())) return false; c->ftracks[i].name = s; return true; });
    };

    // ---------- biblioteca AnimBrush ----------
    t["animBrushSelect"] = [](Engine& e, S id, R) {
      if (!e.animBrushReady_) return false;
      const auto* entry = ab::BrushLibrary::instance().find(id);
      if (!entry) return false;
      e.animBrushId_ = id; e.animBrushParams_.clear();
      e.brush_.kind = entry->info.isEraser ? BrushKind::Erase : BrushKind::Paint;
      e.brush_.size = std::clamp(entry->info.defaultSize * 2.0f, 2.0f, 400.0f);
      e.brush_.opacity = 1.0f;
      e.brush_.color = {entry->info.suggestedColor.r, entry->info.suggestedColor.g, entry->info.suggestedColor.b, entry->info.suggestedColor.a};
      e.bump(); return true;
    };
    t["animBrushParam"] = [](Engine& e, S key, R a) {
      if (!e.animBrushReady_ || key.empty()) return false;
      auto brush = ab::BrushLibrary::instance().create(e.animBrushId_);
      if (!brush) return false;
      const float value = float(A(a, 0));
      if (!brush->setParam(key, value)) return false;
      e.animBrushParams_[key] = value; e.bump(); return true;
    };

    // ---------- dinâmica universal de pincéis (sensores + curvas) ----------
    t["brushDynamicSensor"] = [](Engine& e, S, R a) {
      const int target = std::clamp(int(A(a, 0)), 0, int(BrushDynamicTarget::Count) - 1);
      const int slot = std::clamp(int(A(a, 1)), 0, 2);
      auto& channel = e.brushDynamics_.targets[std::size_t(target)];
      auto& rule = channel.sensors[std::size_t(slot)];
      rule.enabled = A(a, 2) > 0.5;
      rule.sensor = BrushDynamicSensor(std::clamp(int(A(a, 3)), 0, int(BrushDynamicSensor::Count) - 1));
      rule.strength = std::clamp(float(A(a, 4, 1.0)), 0.0f, 1.0f);
      for (int i = 0; i < 5; ++i) rule.curve[std::size_t(i)] = std::clamp(float(A(a, 5 + std::size_t(i), i * 0.25)), 0.0f, 1.0f);
      channel.enabled = std::any_of(channel.sensors.begin(), channel.sensors.end(), [](const BrushSensorCurve& sensor) { return sensor.enabled; });
      e.bump(); return true;
    };
    t["brushDynamicCombine"] = [](Engine& e, S, R a) {
      const int target = std::clamp(int(A(a, 0)), 0, int(BrushDynamicTarget::Count) - 1);
      const int mode = std::clamp(int(A(a, 1)), 0, int(BrushDynamicCombine::Difference));
      e.brushDynamics_.targets[std::size_t(target)].combine = BrushDynamicCombine(mode);
      e.bump(); return true;
    };
    t["brushDynamicsEnabled"] = [](Engine& e, S, R a) {
      e.brushDynamics_.enabled = A(a, 0, 1.0) > 0.5;
      e.bump(); return true;
    };
    t["brushDynamicsReset"] = [](Engine& e, S, R) {
      e.brushDynamics_ = BrushDynamics{};
      e.bump(); return true;
    };

    // ---------- pincel ----------
    t["tool"] = [](Engine& e, S, R a) { e.brush_.kind = BrushKind(std::clamp(int(A(a, 0)), 0, 2)); e.bump(); return true; };
    t["brushSize"] = [](Engine& e, S, R a) { e.brush_.size = std::clamp(float(A(a, 0)), 1.0f, 400.0f); e.bump(); return true; };
    t["brushOpacity"] = [](Engine& e, S, R a) { e.brush_.opacity = clamp01(float(A(a, 0))); e.bump(); return true; };
    t["brushHardness"] = [](Engine& e, S, R a) { e.brush_.hardness = clamp01(float(A(a, 0))); e.bump(); return true; };
    auto smoothingCommand = [](Engine& e, R a) {
      e.brush_.smoothing = std::clamp(float(A(a, 0)), 0.0f, 1.0f);
      e.brush_.stabilizer = StabilizerMode::Smoothing;
      e.bump();
      return true;
    };
    t["brushSmoothing"] = [smoothingCommand](Engine& e, S, R a) { return smoothingCommand(e, a); };
    t["brushStreamline"] = [smoothingCommand](Engine& e, S, R a) { return smoothingCommand(e, a); };
    t["stabilizer"] = [](Engine& e, S, R a) {
      e.brush_.stabilizer = StabilizerMode(std::clamp(int(A(a, 0)), 0, 1));
      e.bump();
      return true;
    };
    t["brushPreset"] = [](Engine& e, S, R a) {
      const int id = std::clamp(int(A(a, 0)), 0, int(BrushPreset::Count) - 1);
      e.brush_.preset = BrushPreset(id);
      if (id < int(BrushPreset::SoftEraser)) e.brush_.kind = BrushKind::Paint;
      e.brush_.scatter = (id == int(BrushPreset::Foliage) || id == int(BrushPreset::Grass) ||
                          id == int(BrushPreset::TextureDots) || id == int(BrushPreset::Sparkle)) ? 0.22f : 0.0f;
      switch (BrushPreset(id)) {
        case BrushPreset::Pencil: e.brush_.hardness=0.74f; e.brush_.spacing=0.12f; e.brush_.smoothing=0.18f; e.brush_.opacity=0.88f; break;
        case BrushPreset::Ink: e.brush_.hardness=0.98f; e.brush_.spacing=0.08f; e.brush_.smoothing=0.32f; e.brush_.opacity=1.0f; break;
        case BrushPreset::GPen: e.brush_.hardness=0.92f; e.brush_.spacing=0.07f; e.brush_.pressureSize=0.92f; e.brush_.opacity=1.0f; break;
        case BrushPreset::Marker: e.brush_.hardness=0.42f; e.brush_.spacing=0.16f; e.brush_.opacity=0.48f; break;
        case BrushPreset::SoftAirbrush: e.brush_.hardness=0.0f; e.brush_.spacing=0.08f; e.brush_.opacity=0.22f; break;
        case BrushPreset::HardAirbrush: e.brush_.hardness=0.48f; e.brush_.spacing=0.12f; e.brush_.opacity=0.55f; break;
        case BrushPreset::Glow: e.brush_.hardness=0.0f; e.brush_.spacing=0.08f; e.brush_.opacity=0.60f; break;
        case BrushPreset::Neon: e.brush_.hardness=0.25f; e.brush_.spacing=0.06f; e.brush_.opacity=0.95f; break;
        case BrushPreset::Sparkle: e.brush_.hardness=0.85f; e.brush_.spacing=0.75f; e.brush_.opacity=0.95f; break;
        case BrushPreset::Star: e.brush_.hardness=0.9f; e.brush_.spacing=1.2f; e.brush_.opacity=1.0f; break;
        case BrushPreset::Leaf: e.brush_.hardness=0.82f; e.brush_.spacing=0.45f; e.brush_.opacity=0.95f; break;
        case BrushPreset::Foliage: e.brush_.hardness=0.78f; e.brush_.spacing=0.62f; e.brush_.opacity=0.94f; break;
        case BrushPreset::Pine: e.brush_.hardness=0.92f; e.brush_.spacing=0.52f; e.brush_.opacity=1.0f; break;
        case BrushPreset::Grass: e.brush_.hardness=0.9f; e.brush_.spacing=0.45f; e.brush_.opacity=0.95f; break;
        case BrushPreset::Cloud: e.brush_.hardness=0.0f; e.brush_.spacing=0.26f; e.brush_.opacity=0.40f; break;
        case BrushPreset::Watercolor: e.brush_.hardness=0.08f; e.brush_.spacing=0.09f; e.brush_.opacity=0.32f; break;
        case BrushPreset::Charcoal: e.brush_.hardness=0.62f; e.brush_.spacing=0.18f; e.brush_.opacity=0.82f; break;
        case BrushPreset::Chalk: e.brush_.hardness=0.72f; e.brush_.spacing=0.16f; e.brush_.opacity=0.76f; break;
        case BrushPreset::TextureDots: e.brush_.hardness=0.95f; e.brush_.spacing=0.72f; e.brush_.opacity=0.9f; break;
        case BrushPreset::SoftEraser: e.brush_.kind=BrushKind::Erase; e.brush_.hardness=0.0f; e.brush_.opacity=0.8f; break;
        case BrushPreset::Smudge: e.brush_.kind=BrushKind::Smudge; e.brush_.hardness=0.35f; e.brush_.opacity=0.7f; break;
        case BrushPreset::Count: break;
      }
      e.bump();
      return true;
    };
    t["color"] = [](Engine& e, S, R a) {
      const auto argb = std::uint32_t(A(a, 0));
      e.brush_.color = {float((argb >> 16) & 255) / 255.0f, float((argb >> 8) & 255) / 255.0f, float(argb & 255) / 255.0f, 1.0f};
      e.bump();
      return true;
    };
    t["colorDrop"] = [](Engine& e, S, R a) {
      return e.colorDrop({float(A(a, 0)), float(A(a, 1))});
    };
    t["onion"] = [](Engine& e, S, R a) {
      e.onionOn_ = A(a, 0, 1) > 0.5;
      e.onionBefore_ = std::clamp(int(A(a, 1, 1)), 0, 6);
      e.onionAfter_ = std::clamp(int(A(a, 2, 1)), 0, 6);
      e.bump();
      return true;
    };
    return t;
  }();
  return table;
}

bool Engine::command(const std::string& name, const std::string& str, const Args& args) {
  std::scoped_lock lk(mu_);
  if (!mv_) return false;
  const auto& t = commands();
  const auto it = t.find(name);
  return it != t.end() && it->second(*this, str, args);
}

// ===================== estado em JSON =====================
std::string Engine::stateJson() {
  std::scoped_lock lk(mu_);
  JsonWriter j;
  j.beginObject();
  j.field("v", (long long)structVersion_.load());
  j.field("open", mv_ != nullptr);
  if (!mv_) { j.endObject(); return j.str(); }
  j.key("movie").beginObject().field("name", mv_->name).field("fps", mv_->fps).field("w", mv_->width).field("h", mv_->height)
      .field("duration", mv_->duration()).endObject();
  j.field("mode", int(mode_)).field("space", int(space_)).field("playhead", playhead_.load()).field("playing", playing_.load());
  j.field("canUndo", hist_.canUndo()).field("canRedo", hist_.canRedo());
  j.field("sel", selContent_);
  j.key("multi").beginArray();
  for (Id id : multi_) j.value(id);
  j.endArray();
  j.field("clip", !clipboard_.empty());
  j.field("motionFilter", motionFilter_);
  j.key("tracks").beginArray();
  for (const auto& tr : mv_->s.tracks) {
    j.beginObject().field("id", tr.id).field("name", tr.name).field("visible", tr.visible);
    j.key("contents").beginArray();
    for (const auto& c : tr.contents) {
      j.beginObject().field("id", c.id).field("type", int(c.type)).field("name", c.name).field("start", c.start).field("dur", c.dur).field("visible", c.visible);
      j.key("ftracks").beginArray();
      for (const auto& ft : c.ftracks) {
        j.beginObject().field("name", ft.name).field("color", int(ft.color)).field("visible", ft.visible).field("opacity", ft.opacity).field("blend", int(ft.blend));
        j.key("frames").beginArray();
        for (const auto& f : ft.frames) {
          j.beginArray().value(f.start).value(f.dur).value(f.art).value((long long)artVersion(f.art)).endArray();
        }
        j.endArray().endObject();
      }
      j.endArray();
      if (c.type == ContentType::Drawing) j.field("art", c.art).field("artVer", (long long)artVersion(c.art));
      j.key("keys").beginArray();
      for (const auto& kt : c.keys) {
        j.beginObject().field("kind", int(kt.kind)).key("keys").beginArray();
        for (const auto& k : kt.keys) {
          j.beginArray().value(k.frame).value(int(k.ease));
          for (int p = 0; p < paramCount(kt.kind); ++p) j.value(k.v[std::size_t(p)]);
          j.endArray();
        }
        j.endArray().endObject();
      }
      j.endArray().endObject();
    }
    j.endArray().endObject();
  }
  j.endArray();
  j.key("audio").beginArray();
  for (const auto& a : mv_->s.audioClips) {
    j.beginObject().field("id", a.id).field("name", a.name).field("path", a.path)
      .field("start", a.start).field("dur", a.dur).field("gain", a.gain).endObject();
  }
  j.endArray();
  j.key("draw").beginObject().field("content", drawContent_).field("ft", drawFt_).field("local", drawLocal_)
      .field("tool", int(brush_.kind)).field("size", brush_.size).field("opacity", brush_.opacity).field("hardness", brush_.hardness)
      .field("smoothing", brush_.smoothing).field("stabilizer", int(brush_.stabilizer))
      .field("preset", int(brush_.preset)).field("brushId", animBrushId_).field("brushReady", animBrushReady_)
      .field("color", (unsigned)(0xFF000000u | (unsigned(brush_.color.r * 255.0f + 0.5f) << 16) | (unsigned(brush_.color.g * 255.0f + 0.5f) << 8) | unsigned(brush_.color.b * 255.0f + 0.5f)))
      .field("onionOn", onionOn_).field("onionBefore", onionBefore_).field("onionAfter", onionAfter_);
  j.key("brushParams").beginObject();
  for (const auto& [key, value] : animBrushParams_) j.field(key.c_str(), value);
  j.endObject();
  j.key("dynamics").beginObject().field("enabled", brushDynamics_.enabled).key("targets").beginArray();
  for (const auto& channel : brushDynamics_.targets) {
    j.beginObject().field("enabled", channel.enabled).field("combine", int(channel.combine)).key("sensors").beginArray();
    for (const auto& rule : channel.sensors) {
      j.beginObject().field("enabled", rule.enabled).field("sensor", int(rule.sensor)).field("strength", rule.strength).key("curve").beginArray();
      for (float point : rule.curve) j.value(point);
      j.endArray().endObject();
    }
    j.endArray().endObject();
  }
  j.endArray().endObject().endObject();
  j.endObject();
  return j.str();
}

}  // namespace pd
