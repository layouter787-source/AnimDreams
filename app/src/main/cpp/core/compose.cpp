#include "compose.hpp"

#include "edit.hpp"

namespace pd {

Mat3 contentMatrix(const Movie& m, const Content& c, int local) {
  Params k = defaultParams(KeyKind::MoveScale);
  if (const KeyTrack* kt = c.keyTrack(KeyKind::MoveScale); kt && !kt->empty()) k = kt->eval(local);
  const Vec2 center{m.width * 0.5f, m.height * 0.5f};
  return Mat3::translate({center.x + c.base[0] + k[0], center.y + c.base[1] + k[1]}) *
         Mat3::rotate(c.base[4] + k[4]) * Mat3::scale(c.base[2] * k[2], c.base[3] * k[3]) *
         Mat3::translate({-center.x, -center.y});
}

void contentFilters(const Content& c, int local, DrawItem& it) {
  if (const KeyTrack* t = c.keyTrack(KeyKind::Opacity); t && !t->empty()) it.opacity *= clamp01(t->eval(local)[0]);
  if (const KeyTrack* t = c.keyTrack(KeyKind::Blur); t && !t->empty()) it.blur = t->eval(local)[0];
  if (const KeyTrack* t = c.keyTrack(KeyKind::Hsb); t && !t->empty()) {
    const Params p = t->eval(local);
    it.hue = p[0]; it.sat = p[1]; it.bri = p[2];
  }
}

Id artAt(const FlipTrack& ft, int local) {
  const Frame* f = frameAt(ft, local);
  return f ? f->art : 0;
}

static void pushContent(const Movie& m, const Content& c, int frame, bool transform, std::vector<DrawItem>& out) {
  const int local = frame - c.start;
  const Mat3 xf = transform ? contentMatrix(m, c, local) : Mat3{};
  if (c.type == ContentType::Drawing) {
    DrawItem it;
    it.art = c.art; it.xf = xf; it.content = c.id;
    contentFilters(c, local, it);
    out.push_back(it);
    return;
  }
  for (const auto& ft : c.ftracks) {  // ftracks[0] = embaixo
    if (!ft.visible) continue;
    const Id art = artAt(ft, local);
    if (!art) continue;
    DrawItem it;
    it.art = art; it.xf = xf; it.content = c.id; it.opacity = ft.opacity; it.blend = ft.blend;
    contentFilters(c, local, it);
    out.push_back(it);
  }
}

void buildScene(const Movie& m, int frame, std::vector<DrawItem>& out) {
  out.clear();
  for (auto t = m.s.tracks.rbegin(); t != m.s.tracks.rend(); ++t) {  // do fundo para a frente
    if (!t->visible) continue;
    for (const auto& c : t->contents)
      if (c.visible && frame >= c.start && frame < c.end()) pushContent(m, c, frame, true, out);
  }
}

void buildDrawScene(const Movie& m, const Content& c, int local, std::vector<DrawItem>& out) {
  out.clear();
  pushContent(m, c, c.start + local, false, out);
}

void buildOnion(const Movie& m, const Content& c, int ft, int local, int before, int after,
                std::vector<DrawItem>& out) {
  (void)m;
  if (ft < 0 || ft >= int(c.ftracks.size())) return;
  const FlipTrack& tr = c.ftracks[ft];
  const Frame* cur = frameAt(tr, local);
  auto emit = [&](const Frame& f, bool past, int rank, int total) {
    if (!f.art) return;
    DrawItem it;
    it.art = f.art; it.content = c.id;
    it.opacity = 0.55f * (1.0f - float(rank) / float(total + 1));
    if (past) { it.tint[0] = 0.62f; it.tint[1] = 0.36f; it.tint[2] = 1.0f; }
    else { it.tint[0] = 1.0f; it.tint[1] = 0.78f; it.tint[2] = 0.12f; }
    it.tint[3] = 1.0f;
    out.push_back(it);
  };
  int rank = 0;
  for (int i = int(tr.frames.size()) - 1; i >= 0 && rank < before; --i) {
    const Frame& f = tr.frames[i];
    if (f.start + f.dur <= local && (!cur || &f != cur)) emit(f, true, rank++, before);
  }
  rank = 0;
  for (const auto& f : tr.frames) {
    if (rank >= after) break;
    if (f.start > local && (!cur || &f != cur)) emit(f, false, rank++, after);
  }
}

bool contentBounds(const Movie& m, const Content& c, int local, Vec2 corners[4]) {
  const Mat3 xf = contentMatrix(m, c, local);
  const float w = float(m.width), h = float(m.height);
  corners[0] = xf.apply({0, 0});
  corners[1] = xf.apply({w, 0});
  corners[2] = xf.apply({w, h});
  corners[3] = xf.apply({0, h});
  return true;
}

}  // namespace pd
