#pragma once
// Tipos matemáticos básicos (C++20). Sem dependências de plataforma.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace pd {

using Id = std::uint32_t;
inline constexpr float kPi = std::numbers::pi_v<float>;

struct Vec2 {
  float x{}, y{};
  constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
  constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
  constexpr Vec2 operator*(float s) const { return {x * s, y * s}; }
  float length() const { return std::sqrt(x * x + y * y); }
  constexpr bool operator==(const Vec2&) const = default;
};

// Transformação afim 2D: x' = a*x + c*y + tx ; y' = b*x + d*y + ty
struct Mat3 {
  float a{1}, b{0}, c{0}, d{1}, tx{0}, ty{0};
  static Mat3 translate(Vec2 t) { return {1, 0, 0, 1, t.x, t.y}; }
  static Mat3 scale(float sx, float sy) { return {sx, 0, 0, sy, 0, 0}; }
  static Mat3 rotate(float r) {
    const float cs = std::cos(r), sn = std::sin(r);
    return {cs, sn, -sn, cs, 0, 0};
  }
  Vec2 apply(Vec2 p) const { return {a * p.x + c * p.y + tx, b * p.x + d * p.y + ty}; }
  // (this * o)(p) = this(o(p))
  Mat3 operator*(const Mat3& o) const {
    return {a * o.a + c * o.b, b * o.a + d * o.b, a * o.c + c * o.d, b * o.c + d * o.d,
            a * o.tx + c * o.ty + tx, b * o.tx + d * o.ty + ty};
  }
  float det() const { return a * d - b * c; }
  Mat3 inverse() const {
    const float dt = det();
    if (std::fabs(dt) < 1e-12f) return {};
    const float i = 1.0f / dt;
    return {d * i, -b * i, -c * i, a * i, (c * ty - d * tx) * i, (b * tx - a * ty) * i};
  }
};

struct Color {
  float r{}, g{}, b{}, a{1};
};

struct RectF {
  float x{}, y{}, w{}, h{};
  bool contains(Vec2 p) const { return p.x >= x && p.y >= y && p.x <= x + w && p.y <= y + h; }
};

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Ponto dentro de polígono (regra par-ímpar).
template <class Pts>
bool pointInPolygon(Vec2 p, const Pts& poly) {
  bool in = false;
  const std::size_t n = poly.size();
  for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
    const Vec2 a = poly[i], b = poly[j];
    if (((a.y > p.y) != (b.y > p.y)) && (p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)) in = !in;
  }
  return in;
}

}  // namespace pd
