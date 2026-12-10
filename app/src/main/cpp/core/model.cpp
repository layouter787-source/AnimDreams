#include "model.hpp"

#include <algorithm>

namespace pd {

KeyTrack* Content::keyTrack(KeyKind k) {
  for (auto& t : keys) if (t.kind == k) return &t;
  return nullptr;
}
const KeyTrack* Content::keyTrack(KeyKind k) const {
  for (const auto& t : keys) if (t.kind == k) return &t;
  return nullptr;
}
KeyTrack& Content::ensureKeyTrack(KeyKind k) {
  if (auto* t = keyTrack(k)) return *t;
  keys.push_back(KeyTrack{k, {}});
  return keys.back();
}

Id Movie::newArt() {
  const Id id = newId();
  arts[id] = std::make_shared<Bitmap>(width, height);
  return id;
}

Id Movie::cloneArt(Id src) {
  const Id id = newId();
  auto bm = std::make_shared<Bitmap>(width, height);
  if (Bitmap* s = art(src)) {
    s->forEachTile([&](int tx, int ty, const Tile& t) { bm->ensure(tx, ty).px = t.px; });
  }
  arts[id] = std::move(bm);
  return id;
}

Bitmap* Movie::art(Id id) const {
  auto it = arts.find(id);
  return it == arts.end() ? nullptr : it->second.get();
}

int Movie::duration() const {
  int d = fps;
  for (const auto& t : s.tracks) for (const auto& c : t.contents) d = std::max(d, c.end());
  for (const auto& a : s.audioClips) d = std::max(d, a.end());
  return d;
}

}  // namespace pd
