#include "keyframes.hpp"

#include <algorithm>

namespace pd {

Params defaultParams(KeyKind k) {
  switch (k) {
    case KeyKind::MoveScale: return {0, 0, 1, 1, 0};
    case KeyKind::Opacity: return {1, 0, 0, 0, 0};
    case KeyKind::Blur: return {0, 0, 0, 0, 0};
    case KeyKind::Hsb: return {0, 1, 0, 0, 0};
  }
  return {};
}

const char* keyKindName(KeyKind k) {
  switch (k) {
    case KeyKind::MoveScale: return "Move & Scale";
    case KeyKind::Opacity: return "Opacity";
    case KeyKind::Blur: return "Gaussian Blur";
    case KeyKind::Hsb: return "HSB";
  }
  return "";
}

Params KeyTrack::eval(int frame) const {
  if (keys.empty()) return defaultParams(kind);
  if (frame <= keys.front().frame) return keys.front().v;
  if (frame >= keys.back().frame) return keys.back().v;
  auto it = std::upper_bound(keys.begin(), keys.end(), frame, [](int f, const Key& k) { return f < k.frame; });
  const Key& b = *it;
  const Key& a = *(it - 1);
  const float t = applyEasing(a.ease, float(frame - a.frame) / float(b.frame - a.frame));
  Params out{};
  for (std::size_t i = 0; i < out.size(); ++i) out[i] = std::lerp(a.v[i], b.v[i], t);
  return out;
}

Key* KeyTrack::find(int frame) {
  for (auto& k : keys) if (k.frame == frame) return &k;
  return nullptr;
}
const Key* KeyTrack::find(int frame) const {
  for (const auto& k : keys) if (k.frame == frame) return &k;
  return nullptr;
}

Key& KeyTrack::set(int frame, const Params& v, Easing e) {
  auto it = std::lower_bound(keys.begin(), keys.end(), frame, [](const Key& k, int f) { return k.frame < f; });
  if (it != keys.end() && it->frame == frame) {
    it->v = v;
    it->ease = e;
    return *it;
  }
  return *keys.insert(it, Key{frame, v, e});
}

bool KeyTrack::remove(int frame) {
  auto it = std::remove_if(keys.begin(), keys.end(), [&](const Key& k) { return k.frame == frame; });
  const bool removed = it != keys.end();
  keys.erase(it, keys.end());
  return removed;
}

void KeyTrack::reverse(int f0, int f1) {
  if (f1 < f0) std::swap(f0, f1);
  std::vector<Key> inside;
  std::erase_if(keys, [&](const Key& k) {
    if (k.frame >= f0 && k.frame <= f1) { inside.push_back(k); return true; }
    return false;
  });
  for (auto& k : inside) k.frame = f0 + f1 - k.frame;
  for (auto& k : inside) set(k.frame, k.v, k.ease);
}

void KeyTrack::setAllEasing(Easing e) { for (auto& k : keys) k.ease = e; }

void KeyTrack::shift(int delta) { for (auto& k : keys) k.frame += delta; }

}  // namespace pd
