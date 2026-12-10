#pragma once
// Suavizações do manual do Procreate Dreams: Linear, Ease In, Ease Out, Ease In-Out.
#include <cstdint>

#include "math.hpp"

namespace pd {

enum class Easing : std::uint8_t { Linear, EaseIn, EaseOut, EaseInOut };

constexpr const char* easingName(Easing e) {
  switch (e) {
    case Easing::Linear: return "Linear";
    case Easing::EaseIn: return "Ease In";
    case Easing::EaseOut: return "Ease Out";
    case Easing::EaseInOut: return "Ease In-Out";
  }
  return "Linear";
}

inline float applyEasing(Easing e, float t) {
  t = clamp01(t);
  switch (e) {
    case Easing::EaseIn: return t * t * t;                          // começa lento, acelera
    case Easing::EaseOut: { const float u = 1.0f - t; return 1.0f - u * u * u; }  // começa rápido, desacelera
    case Easing::EaseInOut: return t * t * (3.0f - 2.0f * t);       // lento-rápido-lento
    case Easing::Linear: break;
  }
  return t;
}

}  // namespace pd
