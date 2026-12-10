#pragma once
// Ajuste de matiz/saturação/brilho (mesma fórmula do shader GLSL).
#include <cmath>

#include "math.hpp"

namespace pd {

inline void rgbToHsv(float r, float g, float b, float& h, float& s, float& v) {
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
  v = mx;
  s = mx <= 0.0f ? 0.0f : d / mx;
  if (d <= 1e-6f) { h = 0; return; }
  if (mx == r) h = std::fmod((g - b) / d, 6.0f);
  else if (mx == g) h = (b - r) / d + 2.0f;
  else h = (r - g) / d + 4.0f;
  h /= 6.0f;
  if (h < 0) h += 1.0f;
}

inline void hsvToRgb(float h, float s, float v, float& r, float& g, float& b) {
  h = h - std::floor(h);
  const float c = v * s, hp = h * 6.0f, x = c * (1.0f - std::fabs(std::fmod(hp, 2.0f) - 1.0f)), m = v - c;
  float rr = 0, gg = 0, bb = 0;
  switch (int(hp) % 6) {
    case 0: rr = c; gg = x; break;
    case 1: rr = x; gg = c; break;
    case 2: gg = c; bb = x; break;
    case 3: gg = x; bb = c; break;
    case 4: rr = x; bb = c; break;
    default: rr = c; bb = x; break;
  }
  r = rr + m; g = gg + m; b = bb + m;
}

inline void applyHsb(float& r, float& g, float& b, float hue, float sat, float bri) {
  float h, s, v;
  rgbToHsv(r, g, b, h, s, v);
  hsvToRgb(h + hue, clamp01(s * sat), clamp01(v + bri), r, g, b);
}

}  // namespace pd
