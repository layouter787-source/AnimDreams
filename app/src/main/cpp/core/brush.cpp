#include "brush.hpp"

#include <cmath>
#include <cstring>

namespace pd {

namespace {
int key(int tx, int ty) { return ty * 4096 + tx; }
float smooth3(float t) { return t * t * (3.0f - 2.0f * t); }
}  // namespace

Stroke::Stroke(Bitmap& bm, const BrushParams& p) : bm_(bm), p_(p) {}

Stroke::Touched* Stroke::touch(int tx, int ty) {
  if (tx < 0 || ty < 0 || tx >= bm_.tilesX() || ty >= bm_.tilesY()) return nullptr;
  auto it = touched_.find(key(tx, ty));
  if (it != touched_.end()) return &it->second;
  Tile* existing = bm_.tile(tx, ty);
  if (!existing && p_.kind != BrushKind::Paint) return nullptr;  // apagar/borrar fora de conteúdo não faz nada
  Touched t;
  t.existed = existing != nullptr;
  t.before.assign(kTileBytes, 0);
  if (existing) std::memcpy(t.before.data(), existing->px.data(), kTileBytes);
  t.mask.assign(std::size_t(kTile) * kTile, 0);
  if (!existing) bm_.ensure(tx, ty);
  return &touched_.emplace(key(tx, ty), std::move(t)).first->second;
}

void Stroke::add(Vec2 pos, float pressure) {
  pressure = clamp01(pressure);
  if (!started_) {
    started_ = true;
    smooth_ = ctrl_ = mid_ = lastRaw_ = pos;
    pr_ = pressure;
    stampAt(pos, pressure);
    return;
  }

  lastRaw_ = pos;
  Vec2 target = pos;
  if (p_.stabilizer == StabilizerMode::Smoothing && p_.smoothing > 0.001f) {
    const Vec2 delta = pos - smooth_;
    const float distance = delta.length();
    // Movimentos lentos recebem mais filtragem para reduzir tremor.
    // Movimentos rápidos recuperam resposta para preservar curvas intencionais.
    const float amount = clamp01(p_.smoothing);
    const float slowAlpha = std::lerp(0.92f, 0.12f, amount);
    const float speed = clamp01(distance / std::max(2.0f, p_.size * 0.45f));
    const float alpha = std::clamp(std::lerp(slowAlpha, 0.94f, speed * 0.82f), 0.06f, 0.98f);
    target = smooth_ + delta * alpha;
  }

  const float pr0 = pr_;
  pr_ += (pressure - pr_) * 0.5f;
  smooth_ = target;
  const Vec2 newMid = (ctrl_ + smooth_) * 0.5f;
  segment(mid_, ctrl_, newMid, pr0, pr_);
  mid_ = newMid;
  ctrl_ = smooth_;
}

void Stroke::finish() {
  if (!started_) return;
  segment(mid_, ctrl_, smooth_, pr_, pr_);
  const Vec2 tail = lastRaw_ - smooth_;
  if (tail.length() > 0.5f) {
    const Vec2 end = smooth_ + tail * 0.35f;
    const Vec2 control = smooth_ + tail * 0.18f;
    segment(smooth_, control, end, pr_, pr_);
  }
}

void Stroke::segment(Vec2 a, Vec2 c, Vec2 b, float p0, float p1) {
  const float rad = std::max(1.0f, p_.size * 0.5f);
  const float approx = (c - a).length() + (b - c).length();
  const int steps = std::clamp(int(std::ceil(approx / (rad * 0.5f))), 1, 96);
  const float spacingPx = std::max(0.5f, p_.size * p_.spacing);
  Vec2 last = a;
  for (int i = 1; i <= steps; ++i) {
    const float t = float(i) / float(steps), u = 1.0f - t;
    const Vec2 q = a * (u * u) + c * (2 * u * t) + b * (t * t);
    const Vec2 seg = q - last;
    const float len = seg.length();
    if (len > 1e-5f) {
      float pos = 0;
      while (carry_ + (len - pos) >= spacingPx) {
        pos += spacingPx - carry_;
        carry_ = 0;
        const float k = pos / len;
        stampAt(last + seg * k, std::lerp(p0, p1, (float(i - 1) + k) / float(steps)));
      }
      carry_ += len - pos;
    }
    last = q;
  }
}

void Stroke::stampAt(Vec2 c, float pressure) {
  const int preset = int(p_.preset);
  ++stampIndex_;
  if (p_.scatter > 0.0f) {
    const float seed = float((stampIndex_ * 1664525u + 1013904223u) & 0xFFFFu) / 65535.0f;
    const float seed2 = float((stampIndex_ * 22695477u + 1u) & 0xFFFFu) / 65535.0f;
    const float a = seed * 6.2831853f;
    const float d = std::sqrt(seed2) * p_.scatter * p_.size;
    c = c + Vec2{std::cos(a) * d, std::sin(a) * d};
  }
  const float r = std::max(0.5f, 0.5f * p_.size * std::lerp(1.0f, pressure, p_.pressureSize));
  const float alphaF = std::lerp(1.0f, pressure, p_.pressureOpacity);
  const float hard = clamp01((preset == int(BrushPreset::SoftAirbrush) || preset == int(BrushPreset::Glow) || preset == int(BrushPreset::Cloud)) ? 0.0f : p_.hardness);
  const int x0 = std::max(0, int(std::floor(c.x - r - 1))), x1 = std::min(bm_.width() - 1, int(std::ceil(c.x + r + 1)));
  const int y0 = std::max(0, int(std::floor(c.y - r - 1))), y1 = std::min(bm_.height() - 1, int(std::ceil(c.y + r + 1)));
  if (x0 > x1 || y0 > y1) return;

  if (p_.kind == BrushKind::Smudge && !smudgeInit_) {
    std::uint8_t tmp[4];
    bm_.getPixel(int(c.x), int(c.y), tmp);
    for (int i = 0; i < 4; ++i) smudge_[i] = float(tmp[i]);
    smudgeInit_ = true;
  }

  for (int ty = y0 / kTile; ty <= y1 / kTile; ++ty) {
    for (int tx = x0 / kTile; tx <= x1 / kTile; ++tx) {
      Touched* tc = touch(tx, ty);
      if (!tc) continue;
      Tile& tile = bm_.ensure(tx, ty);
      bool changed = false;
      const int ya = std::max(y0, ty * kTile), yb = std::min(y1, ty * kTile + kTile - 1);
      const int xa = std::max(x0, tx * kTile), xb = std::min(x1, tx * kTile + kTile - 1);
      for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
          const float dx = x + 0.5f - c.x, dy = y + 0.5f - c.y;
          const float dist = std::sqrt(dx * dx + dy * dy);
          float edge = std::clamp(r - dist + 0.5f, 0.0f, 1.0f);
          float shape = 1.0f;
          if (preset == int(BrushPreset::SoftAirbrush) || preset == int(BrushPreset::Glow) ||
              preset == int(BrushPreset::Neon) || preset == int(BrushPreset::Cloud)) {
            const float sigma = std::max(0.25f, r * (preset == int(BrushPreset::Neon) ? 0.34f : 0.58f));
            edge = std::exp(-(dist * dist) / (2.0f * sigma * sigma));
          } else if (preset == int(BrushPreset::Sparkle) || preset == int(BrushPreset::Star)) {
            const float angle = std::atan2(dy, dx);
            const float lobes = preset == int(BrushPreset::Sparkle) ? 4.0f : 5.0f;
            const float radius = r * (0.30f + 0.70f * (0.5f + 0.5f * std::cos(lobes * angle)));
            shape = std::clamp((radius - dist + 1.0f) / 1.0f, 0.0f, 1.0f);
          } else if (preset == int(BrushPreset::Leaf)) {
            const float nx = dx / (r * 0.52f), ny = dy / (r * 1.05f);
            shape = std::clamp(1.0f - nx * nx - ny * ny, 0.0f, 1.0f);
            shape = smooth3(shape);
          } else if (preset == int(BrushPreset::Foliage)) {
            float best = 0.0f;
            const Vec2 lobes[5] = {{0,0},{-0.42f,-0.18f},{0.38f,-0.22f},{-0.2f,0.35f},{0.30f,0.32f}};
            for (const auto& v : lobes) {
              const float qx = dx / r - v.x, qy = dy / r - v.y;
              best = std::max(best, std::clamp(1.0f - (qx*qx + qy*qy) / 0.24f, 0.0f, 1.0f));
            }
            shape = smooth3(best);
          } else if (preset == int(BrushPreset::Pine)) {
            const float yy = dy / r;
            const float half = std::max(0.02f, (1.0f - yy) * 0.48f);
            shape = (yy >= -1.0f && yy <= 1.0f && std::abs(dx / r) <= half) ? 1.0f : 0.0f;
          } else if (preset == int(BrushPreset::Grass)) {
            const float yy = dy / r;
            const float blade = std::abs(dx / r) <= (0.10f + (1.0f - std::abs(yy)) * 0.22f) && yy >= -1.0f && yy <= 1.0f;
            shape = blade ? 1.0f : 0.0f;
          } else if (preset == int(BrushPreset::Charcoal) || preset == int(BrushPreset::Chalk) ||
                     preset == int(BrushPreset::TextureDots) || preset == int(BrushPreset::Watercolor)) {
            const std::uint32_t hsh = std::uint32_t(x * 73856093u) ^ std::uint32_t(y * 19349663u) ^ (stampIndex_ * 83492791u);
            const float noise = float((hsh ^ (hsh >> 13)) & 255u) / 255.0f;
            const float threshold = preset == int(BrushPreset::Chalk) ? 0.24f :
                                    preset == int(BrushPreset::Charcoal) ? 0.16f :
                                    preset == int(BrushPreset::TextureDots) ? 0.34f : 0.07f;
            shape = noise < threshold ? 0.12f : (preset == int(BrushPreset::Watercolor) ? 0.75f : 1.0f);
          }
          if (edge <= 0.0f || shape <= 0.0f) continue;
          const float soft = dist <= r * hard ? 1.0f : std::clamp((r - dist) / (r * (1.0f - hard) + 1e-4f), 0.0f, 1.0f);
          const float cov = std::min(edge, smooth3(soft)) * shape * alphaF;
          const std::size_t li = (std::size_t(y - ty * kTile) * kTile + (x - tx * kTile));
          std::uint8_t* px = &tile.px[li * 4];
          if (p_.kind == BrushKind::Smudge) {
            const float a = cov * p_.opacity * 0.55f;
            for (int k = 0; k < 4; ++k) px[k] = std::uint8_t(std::lerp(float(px[k]), smudge_[k], a) + 0.5f);
            changed = true;
            continue;
          }
          const auto m = std::uint8_t(cov * 255.0f + 0.5f);
          if (m <= tc->mask[li]) continue;
          tc->mask[li] = m;
          const float a = (float(m) / 255.0f) * p_.opacity;
          const std::uint8_t* b = &tc->before[li * 4];
          if (p_.kind == BrushKind::Erase) {
            for (int k = 0; k < 4; ++k) px[k] = std::uint8_t(float(b[k]) * (1.0f - a) + 0.5f);
          } else {
            const float src[3] = {p_.color.r, p_.color.g, p_.color.b};
            for (int k = 0; k < 3; ++k) px[k] = std::uint8_t(std::clamp(src[k] * a * 255.0f + float(b[k]) * (1.0f - a) + 0.5f, 0.0f, 255.0f));
            px[3] = std::uint8_t(std::clamp(a * 255.0f + float(b[3]) * (1.0f - a) + 0.5f, 0.0f, 255.0f));
          }
          changed = true;
        }
      }
      if (changed) tile.touch();
    }
  }
  if (p_.kind == BrushKind::Smudge) {
    std::uint8_t cur[4];
    bm_.getPixel(int(c.x), int(c.y), cur);
    for (int i = 0; i < 4; ++i) smudge_[i] = std::lerp(smudge_[i], float(cur[i]), 0.2f);
  }
}

void Stroke::cancel() {
  for (auto& [k, t] : touched_) {
    const int tx = k % 4096, ty = k / 4096;
    if (t.existed) {
      Tile& tile = bm_.ensure(tx, ty);
      std::memcpy(tile.px.data(), t.before.data(), kTileBytes);
      tile.touch();
    } else {
      bm_.removeTile(tx, ty);
    }
  }
  touched_.clear();
}

std::vector<TileDelta> Stroke::takeDeltas() {
  std::vector<TileDelta> out;
  for (auto& [k, t] : touched_) {
    const int tx = k % 4096, ty = k / 4096;
    TileDelta d{tx, ty, {}, {}};
    if (t.existed) d.before = std::move(t.before);
    if (Tile* tile = bm_.tile(tx, ty)) {
      bool allZero = true;
      for (std::uint8_t v : tile->px) if (v) { allZero = false; break; }
      if (allZero) bm_.removeTile(tx, ty);
      else d.after.assign(tile->px.begin(), tile->px.end());
    }
    if (d.before == d.after) continue;
    out.push_back(std::move(d));
  }
  touched_.clear();
  return out;
}

std::vector<std::uint32_t> renderBrushPreview(int preset, int width, int height) {
  width = std::clamp(width, 96, 480);
  height = std::clamp(height, 24, 96);

  // The library preview is rendered through the same Bitmap and Stroke path
  // used by real drawing. Eraser/smudge are tools, not selectable paint presets.
  const int maxPaintPreset = int(BrushPreset::SoftEraser) - 1;
  preset = std::clamp(preset, 0, maxPaintPreset);

  BrushParams params;
  params.kind = BrushKind::Paint;
  params.preset = BrushPreset(preset);
  params.size = std::max(5.0f, float(height) * 0.23f);
  params.opacity = 0.92f;
  params.spacing = 0.09f;
  params.pressureSize = 0.34f;
  params.pressureOpacity = 0.12f;
  params.smoothing = 0.35f;
  params.stabilizer = StabilizerMode::Smoothing;
  params.hardness = 0.82f;

  // Small, intentional palette differences make each brush family readable.
  if (preset == int(BrushPreset::Leaf) || preset == int(BrushPreset::Foliage) ||
      preset == int(BrushPreset::Pine) || preset == int(BrushPreset::Grass)) {
    params.color = {0.10f, 0.36f, 0.19f, 1.0f};
    params.scatter = preset == int(BrushPreset::Foliage) || preset == int(BrushPreset::Grass) ? 0.12f : 0.0f;
  } else if (preset == int(BrushPreset::Glow) || preset == int(BrushPreset::Neon) ||
             preset == int(BrushPreset::Sparkle) || preset == int(BrushPreset::Star)) {
    params.color = {0.12f, 0.35f, 0.78f, 1.0f};
  } else if (preset == int(BrushPreset::Cloud) || preset == int(BrushPreset::Watercolor)) {
    params.color = {0.18f, 0.42f, 0.62f, 1.0f};
    params.opacity = 0.78f;
  } else {
    params.color = {0.075f, 0.085f, 0.11f, 1.0f};
  }

  Bitmap bitmap(width, height);
  Stroke stroke(bitmap, params);
  constexpr float pi = 3.14159265358979323846f;
  const int samples = std::max(48, width / 3);
  for (int i = 0; i <= samples; ++i) {
    const float t = float(i) / float(samples);
    const float x = 8.0f + t * float(width - 16);
    const float wave = std::sin(t * 2.4f * pi) * float(height) * 0.16f +
                       std::sin(t * 5.0f * pi) * float(height) * 0.035f;
    const float y = float(height) * 0.5f + wave;
    const float pressure = 0.42f + 0.58f * std::sin(t * pi);
    stroke.add({x, y}, pressure);
  }
  stroke.finish();

  std::vector<std::uint32_t> pixels(std::size_t(width) * std::size_t(height), 0);
  std::uint8_t rgba[4]{};
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      bitmap.getPixel(x, y, rgba);
      pixels[std::size_t(y) * std::size_t(width) + std::size_t(x)] =
          (std::uint32_t(rgba[3]) << 24) | (std::uint32_t(rgba[0]) << 16) |
          (std::uint32_t(rgba[1]) << 8) | std::uint32_t(rgba[2]);
    }
  }
  return pixels;
}

}  // namespace pd
