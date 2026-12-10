#pragma once
// Faixas de keyframes (Move & Scale, Opacity, Blur, HSB) com interpolação e suavização.
#include <array>
#include <cstdint>
#include <vector>

#include "easing.hpp"

namespace pd {

enum class KeyKind : std::uint8_t { MoveScale, Opacity, Blur, Hsb };
inline constexpr int kKeyKindCount = 4;

// MoveScale: x, y, sx, sy, rot(rad) | Opacity: v | Blur: raio | Hsb: matiz(-0.5..0.5 voltas), sat(0..2), brilho(-1..1)
using Params = std::array<float, 5>;

constexpr int paramCount(KeyKind k) {
  switch (k) {
    case KeyKind::MoveScale: return 5;
    case KeyKind::Opacity: return 1;
    case KeyKind::Blur: return 1;
    case KeyKind::Hsb: return 3;
  }
  return 1;
}
Params defaultParams(KeyKind k);
const char* keyKindName(KeyKind k);

struct Key {
  int frame{};
  Params v{};
  Easing ease{Easing::Linear};  // suavização do trecho que começa neste keyframe
};

struct KeyTrack {
  KeyKind kind{KeyKind::MoveScale};
  std::vector<Key> keys;  // ordenado por frame

  bool empty() const { return keys.empty(); }
  Params eval(int frame) const;
  Key* find(int frame);
  const Key* find(int frame) const;
  Key& set(int frame, const Params& v, Easing e);
  bool remove(int frame);
  void reverse(int f0, int f1);  // espelha os keyframes dentro de [f0, f1]
  void setAllEasing(Easing e);
  void shift(int delta);
};

}  // namespace pd
