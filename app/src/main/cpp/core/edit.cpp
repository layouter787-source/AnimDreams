#include "edit.hpp"

#include <algorithm>

namespace pd {

Track* findTrack(Movie& m, Id id) {
  for (auto& t : m.s.tracks) if (t.id == id) return &t;
  return nullptr;
}

Content* findContent(Movie& m, Id id, Track** owner) {
  for (auto& t : m.s.tracks)
    for (auto& c : t.contents)
      if (c.id == id) { if (owner) *owner = &t; return &c; }
  return nullptr;
}

Id addTrack(Movie& m, int index) {
  Track t;
  t.id = m.newId();
  t.name = "Track " + std::to_string(m.s.tracks.size() + 1);
  const Id id = t.id;
  const int i = index < 0 ? int(m.s.tracks.size()) : std::min<int>(index, int(m.s.tracks.size()));
  m.s.tracks.insert(m.s.tracks.begin() + i, std::move(t));
  return id;
}

static bool overlaps(const Track& t, Id ignore, int start, int dur) {
  for (const auto& c : t.contents)
    if (c.id != ignore && start < c.end() && start + dur > c.start) return true;
  return false;
}

static Id insertContent(Track& t, Content c) {
  const Id id = c.id;
  auto it = std::find_if(t.contents.begin(), t.contents.end(), [&](const Content& o) { return o.start > c.start; });
  t.contents.insert(it, std::move(c));
  return id;
}

Id addFlipbook(Movie& m, Id trackId, int start, int dur) {
  Track* t = findTrack(m, trackId);
  if (!t) return 0;
  if (dur <= 0) dur = 1;  // começa vazio; a duração cresce à medida que o utilizador cria frames
  if (overlaps(*t, 0, start, dur)) return 0;
  Content c;
  c.id = m.newId();
  c.type = ContentType::Flipbook;
  c.name = "Flipbook";
  c.start = start;
  c.dur = dur;
  FlipTrack ft;
  ft.name = "Track 1";
  c.ftracks.push_back(std::move(ft));
  return insertContent(*t, std::move(c));
}

Id addDrawing(Movie& m, Id trackId, int start, int dur) {
  Track* t = findTrack(m, trackId);
  if (!t) return 0;
  if (dur <= 0) dur = m.fps;
  if (overlaps(*t, 0, start, dur)) return 0;
  Content c;
  c.id = m.newId();
  c.type = ContentType::Drawing;
  c.name = "Drawing";
  c.start = start;
  c.dur = dur;
  c.art = m.newArt();
  return insertContent(*t, std::move(c));
}

bool deleteContent(Movie& m, Id id) {
  for (auto& t : m.s.tracks) {
    auto it = std::find_if(t.contents.begin(), t.contents.end(), [&](const Content& c) { return c.id == id; });
    if (it != t.contents.end()) { t.contents.erase(it); return true; }
  }
  return false;
}

static void cloneArtsInto(Movie& m, Content& c) {
  if (c.type == ContentType::Drawing) c.art = m.cloneArt(c.art);
  for (auto& ft : c.ftracks) for (auto& f : ft.frames) if (f.art) f.art = m.cloneArt(f.art);
}

Content cloneContent(Movie& m, const Content& src) {
  Content c = src;
  c.id = m.newId();
  cloneArtsInto(m, c);
  return c;
}

Id placeContent(Movie& m, Id trackId, Content c) {
  Track* t = findTrack(m, trackId);
  if (!t || overlaps(*t, 0, c.start, c.dur)) return 0;
  return insertContent(*t, std::move(c));
}

Id duplicateContent(Movie& m, Id id) {
  Track* owner = nullptr;
  Content* src = findContent(m, id, &owner);
  if (!src) return 0;
  Content c = *src;
  c.id = m.newId();
  cloneArtsInto(m, c);
  int start = src->end();
  while (overlaps(*owner, 0, start, c.dur)) start += 1;
  c.start = start;
  return insertContent(*owner, std::move(c));
}

bool moveContent(Movie& m, Id id, int newStart, Id newTrackId) {
  Track* owner = nullptr;
  Content* c = findContent(m, id, &owner);
  if (!c || newStart < 0) return false;
  Track* dst = newTrackId ? findTrack(m, newTrackId) : owner;
  if (!dst) return false;
  if (overlaps(*dst, id, newStart, c->dur)) return false;
  Content copy = *c;
  copy.start = newStart;
  owner->contents.erase(std::find_if(owner->contents.begin(), owner->contents.end(), [&](const Content& o) { return o.id == id; }));
  insertContent(*dst, std::move(copy));
  return true;
}

bool trimContent(Movie& m, Id id, int newStart, int newDur) {
  Track* owner = nullptr;
  Content* c = findContent(m, id, &owner);
  if (!c || newDur < 1 || newStart < 0) return false;
  if (overlaps(*owner, id, newStart, newDur)) return false;
  const int shift = c->start - newStart;  // quanto o conteúdo interno desloca
  if (shift != 0) {
    for (auto& ft : c->ftracks) for (auto& f : ft.frames) f.start += shift;
    for (auto& k : c->keys) k.shift(shift);
  }
  c->start = newStart;
  c->dur = newDur;
  for (auto& ft : c->ftracks) {
    std::erase_if(ft.frames, [&](const Frame& f) { return f.start >= newDur || f.start + f.dur <= 0; });
    for (auto& f : ft.frames) {
      if (f.start < 0) { f.dur += f.start; f.start = 0; }
      f.dur = std::min(f.dur, newDur - f.start);
    }
  }
  return true;
}

Id splitContent(Movie& m, Id id, int atFrame) {
  Track* owner = nullptr;
  Content* c = findContent(m, id, &owner);
  if (!c || atFrame <= c->start || atFrame >= c->end()) return 0;
  Content right = *c;
  right.id = m.newId();
  cloneArtsInto(m, right);
  const int cut = atFrame - c->start;
  right.start = atFrame;
  right.dur = c->dur - cut;
  for (auto& ft : right.ftracks) {
    std::vector<Frame> kept;
    for (auto f : ft.frames) {
      if (f.start + f.dur <= cut) continue;
      if (f.start < cut) { f.dur -= cut - f.start; f.start = cut; }
      f.start -= cut;
      kept.push_back(f);
    }
    ft.frames = std::move(kept);
  }
  for (auto& k : right.keys) k.shift(-cut);
  c->dur = cut;
  for (auto& ft : c->ftracks) {
    std::erase_if(ft.frames, [&](const Frame& f) { return f.start >= cut; });
    for (auto& f : ft.frames) f.dur = std::min(f.dur, cut - f.start);
  }
  return insertContent(*owner, std::move(right));
}

// ---------------- Flipbook ----------------
Frame* frameAt(FlipTrack& tr, int t) {
  for (auto& f : tr.frames) if (t >= f.start && t < f.start + f.dur) return &f;
  return nullptr;
}
const Frame* frameAt(const FlipTrack& tr, int t) {
  for (const auto& f : tr.frames) if (t >= f.start && t < f.start + f.dur) return &f;
  return nullptr;
}

static void insertSorted(FlipTrack& tr, Frame f) {
  auto it = std::find_if(tr.frames.begin(), tr.frames.end(), [&](const Frame& o) { return o.start > f.start; });
  tr.frames.insert(it, f);
}

Id ensureFrameAt(Movie& m, Content& c, int ft, int t) {
  if (ft < 0 || ft >= int(c.ftracks.size()) || t < 0 || t >= c.dur) return 0;
  FlipTrack& tr = c.ftracks[ft];
  if (Frame* f = frameAt(tr, t)) {
    if (!f->art) f->art = m.newArt();
    return f->art;
  }
  Frame nf{t, 1, m.newArt()};
  insertSorted(tr, nf);
  return nf.art;
}

int addFrame(Movie& m, Content& c, int ft, int t) {
  if (ft < 0 || ft >= int(c.ftracks.size())) return t;
  FlipTrack& tr = c.ftracks[ft];
  Frame* f = frameAt(tr, t);
  if (!f) {  // célula vazia: cria aqui
    insertSorted(tr, Frame{t, 1, m.newArt()});
    c.dur = std::max(c.dur, t + 1);
    return t;
  }
  if (f->dur > 1 && t > f->start) {  // quadro em espera: encerra aqui e abre um novo
    f->dur = t - f->start;
    insertSorted(tr, Frame{t, 1, m.newArt()});
    return t;
  }
  const int pos = f->start + f->dur;  // insere depois, empurrando os seguintes
  for (auto& g : tr.frames) if (g.start >= pos) g.start += 1;
  insertSorted(tr, Frame{pos, 1, m.newArt()});
  c.dur = std::max(c.dur + 1, pos + 1);
  return pos;
}

int duplicateFrame(Movie& m, Content& c, int ft, int t) {
  if (ft < 0 || ft >= int(c.ftracks.size())) return t;
  FlipTrack& tr = c.ftracks[ft];
  Frame* f = frameAt(tr, t);
  if (!f) return t;
  const int pos = f->start + f->dur;
  const Id art = f->art ? m.cloneArt(f->art) : 0;
  for (auto& g : tr.frames) if (g.start >= pos) g.start += 1;
  insertSorted(tr, Frame{pos, 1, art});
  c.dur = std::max(c.dur + 1, pos + 1);
  return pos;
}

int insertFrameAt(Movie& m, Content& c, int ft, int t, Id art) {
  if (ft < 0 || ft >= int(c.ftracks.size()) || t < 0 || t > c.dur) return -1;
  FlipTrack& tr = c.ftracks[ft];
  std::vector<Frame> rebuilt;
  rebuilt.reserve(tr.frames.size() + 2);
  for (const Frame& f : tr.frames) {
    if (f.start >= t) {
      Frame shifted = f;
      shifted.start += 1;
      rebuilt.push_back(shifted);
    } else if (f.start < t && f.start + f.dur > t) {
      Frame left = f;
      left.dur = t - f.start;
      if (left.dur > 0) rebuilt.push_back(left);
      Frame right = f;
      right.start = t + 1;
      right.dur = f.start + f.dur - t;
      if (right.dur > 0) rebuilt.push_back(right);
    } else {
      rebuilt.push_back(f);
    }
  }
  rebuilt.push_back(Frame{t, 1, art ? art : m.newArt()});
  std::sort(rebuilt.begin(), rebuilt.end(), [](const Frame& a, const Frame& b) { return a.start < b.start; });
  tr.frames = std::move(rebuilt);
  ++c.dur;
  return t;
}

bool deleteFrame(Content& c, int ft, int t) {
  if (ft < 0 || ft >= int(c.ftracks.size())) return false;
  FlipTrack& tr = c.ftracks[ft];
  Frame* f = frameAt(tr, t);
  if (!f) return false;
  const int s = f->start, d = f->dur;
  std::erase_if(tr.frames, [&](const Frame& g) { return g.start == s; });
  for (auto& g : tr.frames) if (g.start > s) g.start -= d;
  c.dur = std::max(1, c.dur - d);
  return true;
}

bool clearFrame(Movie& m, Content& c, int ft, int t) {
  if (ft < 0 || ft >= int(c.ftracks.size())) return false;
  Frame* f = frameAt(c.ftracks[ft], t);
  if (!f) return false;
  f->art = m.newArt();
  return true;
}

bool splitFrame(Movie& m, Content& c, int ft, int t) {
  if (ft < 0 || ft >= int(c.ftracks.size())) return false;
  FlipTrack& tr = c.ftracks[ft];
  Frame* f = frameAt(tr, t);
  if (!f || f->dur < 2 || t <= f->start) return false;
  const int oldEnd = f->start + f->dur;
  f->dur = t - f->start;
  insertSorted(tr, Frame{t, oldEnd - t, f->art ? m.cloneArt(f->art) : 0});
  return true;
}

bool fillDuration(Content& c, int ft, int t) {
  if (ft < 0 || ft >= int(c.ftracks.size())) return false;
  FlipTrack& tr = c.ftracks[ft];
  Frame* f = frameAt(tr, t);
  if (!f) return false;
  int limit = c.dur;
  for (const auto& g : tr.frames) if (g.start > f->start) { limit = std::min(limit, g.start); break; }
  f->dur = std::max(1, limit - f->start);
  return true;
}

bool setFrameDuration(Content& c, int ft, int t, int dur) {
  if (ft < 0 || ft >= int(c.ftracks.size()) || dur < 1) return false;
  FlipTrack& tr = c.ftracks[ft];
  Frame* f = frameAt(tr, t);
  if (!f) return false;
  const int delta = dur - f->dur, s = f->start;
  f->dur = dur;
  for (auto& g : tr.frames) if (g.start > s) g.start += delta;
  c.dur = std::max(c.dur, s + dur);
  return true;
}

bool flipFrames(Content& c, int ft, int t0, int t1) {
  if (ft < 0 || ft >= int(c.ftracks.size())) return false;
  if (t1 < t0) std::swap(t0, t1);
  FlipTrack& tr = c.ftracks[ft];
  std::vector<Frame*> sel;
  for (auto& f : tr.frames) if (f.start >= t0 && f.start <= t1) sel.push_back(&f);
  if (sel.size() < 2) return false;
  std::vector<Frame> copy;
  for (auto* p : sel) copy.push_back(*p);
  std::reverse(copy.begin(), copy.end());
  int pos = sel.front()->start;
  for (std::size_t i = 0; i < sel.size(); ++i) {
    sel[i]->art = copy[i].art;
    sel[i]->dur = copy[i].dur;
    sel[i]->start = pos;
    pos += copy[i].dur;
  }
  return true;
}

int addFlipTrack(Content& c) {
  FlipTrack ft;
  ft.name = "Track " + std::to_string(c.ftracks.size() + 1);
  ft.color = std::uint8_t(c.ftracks.size() % 6);
  c.ftracks.push_back(std::move(ft));
  return int(c.ftracks.size()) - 1;
}

}  // namespace pd
