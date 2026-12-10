#include "cpu_render.hpp"

#include <cmath>

#include "hsb.hpp"

namespace pd {
namespace {

void fetch(const Bitmap& bm, int x, int y, float out[4]) {
  std::uint8_t p[4];
  bm.getPixel(x, y, p);
  for (int i = 0; i < 4; ++i) out[i] = float(p[i]) / 255.0f;
}

void sampleBilinear(const Bitmap& bm, float fx, float fy, float out[4]) {
  const float gx = fx - 0.5f, gy = fy - 0.5f;
  const int x0 = int(std::floor(gx)), y0 = int(std::floor(gy));
  const float tx = gx - float(x0), ty = gy - float(y0);
  float a[4], b[4], c[4], d[4];
  fetch(bm, x0, y0, a); fetch(bm, x0 + 1, y0, b); fetch(bm, x0, y0 + 1, c); fetch(bm, x0 + 1, y0 + 1, d);
  for (int i = 0; i < 4; ++i)
    out[i] = std::lerp(std::lerp(a[i], b[i], tx), std::lerp(c[i], d[i], tx), ty);
}

void blendPixel(float* dst, const float src[4], Blend mode) {
  const float sa = src[3], da = dst[3];
  switch (mode) {
    case Blend::Multiply:
      for (int i = 0; i < 3; ++i) dst[i] = src[i] * dst[i] + src[i] * (1 - da) + dst[i] * (1 - sa);
      break;
    case Blend::Screen:
      for (int i = 0; i < 3; ++i) dst[i] = src[i] + dst[i] - src[i] * dst[i];
      break;
    case Blend::Add:
      for (int i = 0; i < 3; ++i) dst[i] = std::min(1.0f, src[i] + dst[i]);
      break;
    case Blend::Normal:
      for (int i = 0; i < 3; ++i) dst[i] = src[i] + dst[i] * (1 - sa);
      break;
  }
  dst[3] = sa + da * (1 - sa);
}

}  // namespace

Raster renderItems(const Movie& m, const std::vector<DrawItem>& items, int outW, int outH, bool white) {
  std::vector<float> buf(std::size_t(outW) * outH * 4, white ? 1.0f : 0.0f);
  const Mat3 toOut = Mat3::scale(float(outW) / float(m.width), float(outH) / float(m.height));
  for (const DrawItem& it : items) {
    const Bitmap* bm = m.art(it.art);
    if (!bm || bm->empty() || it.opacity <= 0.0f) continue;
    const Mat3 full = toOut * it.xf;
    const Mat3 inv = full.inverse();
    const Vec2 c[4] = {full.apply({0, 0}), full.apply({float(m.width), 0}), full.apply({float(m.width), float(m.height)}),
                       full.apply({0, float(m.height)})};
    float minx = c[0].x, maxx = c[0].x, miny = c[0].y, maxy = c[0].y;
    for (const auto& p : c) { minx = std::min(minx, p.x); maxx = std::max(maxx, p.x); miny = std::min(miny, p.y); maxy = std::max(maxy, p.y); }
    const int x0 = std::max(0, int(std::floor(minx))), x1 = std::min(outW - 1, int(std::ceil(maxx)));
    const int y0 = std::max(0, int(std::floor(miny))), y1 = std::min(outH - 1, int(std::ceil(maxy)));
    const bool hsb = it.hue != 0.0f || it.sat != 1.0f || it.bri != 0.0f;
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        const Vec2 q = inv.apply({x + 0.5f, y + 0.5f});
        if (q.x < 0 || q.y < 0 || q.x >= float(m.width) || q.y >= float(m.height)) continue;
        float s[4];
        sampleBilinear(*bm, q.x, q.y, s);
        if (s[3] <= 0.0f) continue;
        if (it.tint[3] > 0.0f) {
          s[0] = it.tint[0] * s[3]; s[1] = it.tint[1] * s[3]; s[2] = it.tint[2] * s[3];
        } else if (hsb) {
          float r = s[0] / s[3], g = s[1] / s[3], b = s[2] / s[3];
          applyHsb(r, g, b, it.hue, it.sat, it.bri);
          s[0] = r * s[3]; s[1] = g * s[3]; s[2] = b * s[3];
        }
        for (float& v : s) v *= it.opacity;
        blendPixel(&buf[(std::size_t(y) * outW + x) * 4], s, it.blend);
      }
    }
  }
  Raster r;
  r.w = outW; r.h = outH;
  r.rgba.resize(buf.size());
  for (std::size_t i = 0; i < buf.size(); ++i) r.rgba[i] = std::uint8_t(clamp01(buf[i]) * 255.0f + 0.5f);
  return r;
}

Raster renderStage(const Movie& m, int frame, int outW, int outH, bool white) {
  std::vector<DrawItem> items;
  buildScene(m, frame, items);
  return renderItems(m, items, outW, outH, white);
}

std::vector<std::uint8_t> toStraightAlpha(const Raster& r) {
  std::vector<std::uint8_t> out(r.rgba.size());
  for (std::size_t i = 0; i < r.rgba.size(); i += 4) {
    const std::uint8_t a = r.rgba[i + 3];
    for (int k = 0; k < 3; ++k) out[i + k] = a ? std::uint8_t(std::min(255, int(r.rgba[i + k]) * 255 / a)) : 0;
    out[i + 3] = a;
  }
  return out;
}

}  // namespace pd
