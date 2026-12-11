#include "animbrush_adapter.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>

#include "animbrush/dabbrush.hpp"
#include "animbrush/surface.hpp"

namespace pd {
namespace {

int tileKey(int tx, int ty) { return ty * 4096 + tx; }
std::uint8_t toByte(float v) {
  return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

void fillRaster(ab::RasterSurface& out, const Bitmap& bitmap, int x0, int y0) {
  std::uint8_t p[4]{};
  for (int y = 0; y < out.height(); ++y) {
    for (int x = 0; x < out.width(); ++x) {
      bitmap.getPixel(x0 + x, y0 + y, p);
      float* q = out.pixel(x, y);
      for (int c = 0; c < 4; ++c) q[c] = float(p[c]) / 255.0f;
    }
  }
}

void writeBitmapPixels(Bitmap& bitmap, int x0, int y0, int w, int h,
                       const std::function<void(int, int, std::uint8_t*)>& pixelFn,
                       const std::function<void(int, int)>& capture) {
  std::map<int, bool> changed;
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const int gx = x0 + x, gy = y0 + y;
      if (gx < 0 || gy < 0 || gx >= bitmap.width() || gy >= bitmap.height()) continue;
      std::uint8_t next[4]{}, old[4]{};
      pixelFn(x, y, next);
      bitmap.getPixel(gx, gy, old);
      if (std::memcmp(old, next, 4) == 0) continue;
      const int tx = gx / kTile, ty = gy / kTile;
      const int key = tileKey(tx, ty);
      if (!changed[key]) {
        capture(tx, ty);
        changed[key] = true;
      }
      Tile& tile = bitmap.ensure(tx, ty);
      const std::size_t offset = (std::size_t(gy % kTile) * kTile + std::size_t(gx % kTile)) * 4;
      std::memcpy(&tile.px[offset], next, 4);
    }
  }
  for (const auto& entry : changed) {
    const int tx = entry.first % 4096, ty = entry.first / 4096;
    if (Tile* t = bitmap.tile(tx, ty)) t->touch();
  }
}

}  // namespace

AnimBrushSurface::AnimBrushSurface(Bitmap& bitmap) : bitmap_(bitmap) {}
int AnimBrushSurface::width() const { return bitmap_.width(); }
int AnimBrushSurface::height() const { return bitmap_.height(); }

void AnimBrushSurface::captureTile(int tx, int ty) {
  const int key = tileKey(tx, ty);
  if (before_.find(key) != before_.end()) return;
  TileBefore snapshot;
  if (Tile* tile = bitmap_.tile(tx, ty)) {
    snapshot.existed = true;
    snapshot.bytes.assign(tile->px.begin(), tile->px.end());
  }
  before_.emplace(key, std::move(snapshot));
}

void AnimBrushSurface::writeRaster(const ab::RasterSurface& raster, int x0, int y0) {
  writeBitmapPixels(bitmap_, x0, y0, raster.width(), raster.height(),
    [&](int x, int y, std::uint8_t* out) {
      const float* p = raster.pixel(x, y);
      for (int c = 0; c < 4; ++c) out[c] = toByte(p[c]);
    },
    [&](int tx, int ty) { captureTile(tx, ty); });
}

void AnimBrushSurface::drawDab(const ab::Dab& dab) {
  ab::Dab adjusted = dab;
  const std::uint32_t seed = dab.seed ? dab.seed :
      ab::hash2(int(std::floor(dab.x)), int(std::floor(dab.y)), strokeSeed_ ? strokeSeed_ : 0xA11B005u);
  BrushDynamicInput input = dynamicInput_;
  input.random = ab::hashf(ab::hash2(int(std::floor(dab.x * 4.0f)), int(std::floor(dab.y * 4.0f)), seed));
  const BrushDabModifiers modifiers = evaluateBrushDynamics(dynamics_, input);
  const std::uint32_t randomKey = ab::hash2(int(std::floor(dab.x * 4.0f)),
                                             int(std::floor(dab.y * 4.0f)), seed);
  // Spacing dynamics thin the dab stream deterministically, preserving repeatable strokes.
  if (modifiers.spacing > 1.001f) {
    const float density = std::clamp(1.0f / modifiers.spacing, 0.03f, 1.0f);
    if (ab::hashf(ab::hash32(randomKey ^ 0x51ED270Bu)) > density) return;
  }
  adjusted.radius *= std::clamp(modifiers.size, 0.03f, 4.0f);
  adjusted.opacity *= std::clamp(modifiers.opacity, 0.0f, 2.0f);
  adjusted.angle += modifiers.angle;
  // Scatter is seeded by dab position, so replay/undo always renders identically.
  if (modifiers.scatter > 0.001f) {
    const float sx = ab::hashf(ab::hash32(randomKey ^ 0x68BC21EBu)) * 2.0f - 1.0f;
    const float sy = ab::hashf(ab::hash32(randomKey ^ 0x02E5BE93u)) * 2.0f - 1.0f;
    const float radius = std::max(0.5f, adjusted.radius) * modifiers.scatter;
    adjusted.x += sx * radius;
    adjusted.y += sy * radius;
  }
  if (adjusted.radius <= 0.0f || adjusted.opacity <= 0.0f) return;
  const float b = std::max(0.05f, adjusted.radius);
  const float a = b * std::max(0.05f, adjusted.aspect);
  const float ca = std::cos(adjusted.angle), sa = std::sin(adjusted.angle);
  const float ex = std::fabs(a * ca) + std::fabs(b * sa) + 1.5f;
  const float ey = std::fabs(a * sa) + std::fabs(b * ca) + 1.5f;
  const int x0 = std::max(0, int(std::floor(adjusted.x - ex)));
  const int y0 = std::max(0, int(std::floor(adjusted.y - ey)));
  const int x1 = std::min(width(), int(std::ceil(adjusted.x + ex)));
  const int y1 = std::min(height(), int(std::ceil(adjusted.y + ey)));
  if (x1 <= x0 || y1 <= y0) return;

  ab::RasterSurface region(x1 - x0, y1 - y0);
  fillRaster(region, bitmap_, x0, y0);
  adjusted.x -= float(x0);
  adjusted.y -= float(y0);
  region.drawDab(adjusted);
  writeRaster(region, x0, y0);
}

ab::Color AnimBrushSurface::getColor(float x, float y, float radius) const {
  radius = std::max(0.5f, radius);
  const int n = std::clamp(int(std::ceil(radius * 2.0f)), 1, 16);
  double acc[4] = {0, 0, 0, 0};
  double wsum = 0;
  for (int j = 0; j < n; ++j) {
    for (int i = 0; i < n; ++i) {
      const float fx = (float(i) + 0.5f) / float(n) * 2.0f - 1.0f;
      const float fy = (float(j) + 0.5f) / float(n) * 2.0f - 1.0f;
      const float r2 = fx * fx + fy * fy;
      if (r2 > 1.0f) continue;
      const int sx = int(std::floor(x + fx * radius));
      const int sy = int(std::floor(y + fy * radius));
      const double weight = 1.0f - r2 * 0.6f;
      wsum += weight;
      std::uint8_t p[4]{};
      bitmap_.getPixel(sx, sy, p);
      for (int c = 0; c < 4; ++c) acc[c] += (double(p[c]) / 255.0) * weight;
    }
  }
  if (wsum <= 0.0) return {0, 0, 0, 0};
  const float alpha = float(acc[3] / wsum);
  if (alpha <= 1e-5f) return {0, 0, 0, 0};
  return {float(acc[0] / wsum) / alpha, float(acc[1] / wsum) / alpha,
          float(acc[2] / wsum) / alpha, alpha};
}

ab::Patch AnimBrushSurface::readPatch(ab::IRect rect) const {
  rect.x0 = std::max(0, rect.x0); rect.y0 = std::max(0, rect.y0);
  rect.x1 = std::min(width(), rect.x1); rect.y1 = std::min(height(), rect.y1);
  if (rect.empty()) return {};
  ab::Patch patch(rect.x0, rect.y0, rect.w(), rect.h());
  std::uint8_t p[4]{};
  for (int y = rect.y0; y < rect.y1; ++y) {
    for (int x = rect.x0; x < rect.x1; ++x) {
      bitmap_.getPixel(x, y, p);
      float* q = patch.at(x, y);
      for (int c = 0; c < 4; ++c) q[c] = float(p[c]) / 255.0f;
    }
  }
  return patch;
}

void AnimBrushSurface::writePatch(const ab::Patch& patch, ab::Blend mode, float opacity) {
  if (patch.w <= 0 || patch.h <= 0) return;
  const int x0 = std::max(0, patch.x0), y0 = std::max(0, patch.y0);
  const int x1 = std::min(width(), patch.x0 + patch.w), y1 = std::min(height(), patch.y0 + patch.h);
  if (x1 <= x0 || y1 <= y0) return;
  ab::RasterSurface region(x1 - x0, y1 - y0);
  fillRaster(region, bitmap_, x0, y0);
  ab::Patch localPatch = patch;
  localPatch.x0 = x0;
  localPatch.y0 = y0;
  localPatch.w = x1 - x0;
  localPatch.h = y1 - y0;
  localPatch.px.assign(std::size_t(localPatch.w) * localPatch.h * 4, 0.0f);
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) {
      const float* src = patch.at(x, y);
      float* dst = localPatch.at(x, y);
      std::copy(src, src + 4, dst);
    }
  }
  region.compositePatch(localPatch, mode, opacity);
  writeRaster(region, x0, y0);
}

void AnimBrushSurface::compositePatch(const ab::Patch& patch, ab::Blend mode, float opacity) {
  writePatch(patch, mode, opacity);
}

std::vector<TileDelta> AnimBrushSurface::takeDeltas() {
  std::vector<TileDelta> out;
  out.reserve(before_.size());
  for (auto& [key, before] : before_) {
    const int tx = key % 4096, ty = key / 4096;
    TileDelta delta{tx, ty, {}, {}};
    if (before.existed) delta.before = std::move(before.bytes);
    if (Tile* tile = bitmap_.tile(tx, ty)) {
      bool allZero = true;
      for (std::uint8_t value : tile->px) if (value != 0) { allZero = false; break; }
      if (allZero) bitmap_.removeTile(tx, ty);
      else delta.after.assign(tile->px.begin(), tile->px.end());
    }
    if (delta.before != delta.after) out.push_back(std::move(delta));
  }
  before_.clear();
  return out;
}

void AnimBrushSurface::cancel() {
  for (auto& [key, before] : before_) {
    const int tx = key % 4096, ty = key / 4096;
    if (before.existed) {
      Tile& tile = bitmap_.ensure(tx, ty);
      std::memcpy(tile.px.data(), before.bytes.data(), kTileBytes);
      tile.touch();
    } else {
      bitmap_.removeTile(tx, ty);
    }
  }
  before_.clear();
}

AnimBrushStroke::AnimBrushStroke(Bitmap& bitmap, const std::string& brushId,
                                 const ab::StrokeParams& params,
                                 const std::map<std::string, float>& parameterValues,
                                 float smoothing, const BrushDynamics& dynamics)
    : surface_(bitmap), brush_(ab::BrushLibrary::instance().create(brushId)),
      smoothing_(std::clamp(smoothing, 0.0f, 1.0f)), dynamics_(dynamics) {
  if (!brush_) return;
  for (const auto& [key, value] : parameterValues) brush_->setParam(key, value);
  params_ = params;
}

AnimBrushStroke::~AnimBrushStroke() {
  if (active_) cancel();
}

void AnimBrushStroke::updateDynamics(const ab::InputSample& sample) {
  const float dt = std::clamp(sample.dt, 1.0f / 240.0f, 0.1f);
  const ab::Vec2 raw{sample.x, sample.y};
  float speed = 0.0f, direction = 0.0f;
  if (hasRaw_) {
    const ab::Vec2 delta = raw - lastRaw_;
    const float distance = delta.len();
    totalDistance_ += distance;
    speed = distance / dt;
    direction = std::atan2(delta.y, delta.x);
    smoothedSpeed_ += (speed - smoothedSpeed_) * 0.35f;
  }
  elapsed_ += dt;
  maxPressure_ = std::max(maxPressure_, std::clamp(sample.pressure, 0.0f, 1.0f));
  lastRaw_ = raw;
  hasRaw_ = true;
  ++sampleIndex_;

  BrushDynamicInput input;
  input.pressure = std::clamp(sample.pressure, 0.0f, 1.0f);
  input.pressureIn = maxPressure_;
  input.speed = std::clamp(smoothedSpeed_ / 2200.0f, 0.0f, 1.0f);
  input.tiltX = std::clamp(sample.tiltX * 0.5f + 0.5f, 0.0f, 1.0f);
  input.tiltY = std::clamp(sample.tiltY * 0.5f + 0.5f, 0.0f, 1.0f);
  input.tiltDirection = std::clamp((std::atan2(sample.tiltY, sample.tiltX) + 3.14159265f) /
                                   6.2831853f, 0.0f, 1.0f);
  input.tiltElevation = std::clamp(1.0f - std::sqrt(sample.tiltX * sample.tiltX +
                                                    sample.tiltY * sample.tiltY), 0.0f, 1.0f);
  input.drawingAngle = std::clamp((direction + 3.14159265f) / 6.2831853f, 0.0f, 1.0f);
  input.rotation = std::clamp((sample.rotation + 3.14159265f) / 6.2831853f, 0.0f, 1.0f);
  input.distance = std::clamp(totalDistance_ / 1200.0f, 0.0f, 1.0f);
  input.time = std::clamp(elapsed_ / 10.0f, 0.0f, 1.0f);
  input.fade = std::clamp(totalDistance_ / 3000.0f, 0.0f, 1.0f);
  input.tangentialPressure = std::clamp(sample.tangentialPressure * 0.5f + 0.5f, 0.0f, 1.0f);
  input.randomPerStroke = ab::hashf(ab::hash32(params_.seed ^ 0x6C8E9CF5u));
  input.random = 0.5f;
  surface_.setDynamics(dynamics_, input, params_.seed);
}

void AnimBrushStroke::begin(const ab::InputSample& sample) {
  if (!brush_ || active_) return;
  smoothed_ = {sample.x, sample.y};
  lastRaw_ = smoothed_;
  lastInput_ = sample;
  hasSample_ = true;
  hasRaw_ = false;
  smoothedPressure_ = std::clamp(sample.pressure, 0.0f, 1.0f);
  maxPressure_ = smoothedPressure_;
  elapsed_ = totalDistance_ = smoothedSpeed_ = 0.0f;
  sampleIndex_ = 0;
  updateDynamics(sample);
  brush_->begin(surface_, params_, sample);
  active_ = true;
}

void AnimBrushStroke::move(const ab::InputSample& sample) {
  if (!brush_ || !active_) return;
  ab::InputSample filtered = sample;
  const ab::Vec2 raw{sample.x, sample.y};
  const float dt = std::clamp(sample.dt, 1.0f / 240.0f, 0.1f);
  const ab::Vec2 rawDelta = hasRaw_ ? raw - lastRaw_ : ab::Vec2{};
  const float rawSpeed = rawDelta.len() / dt;
  const float speed01 = ab::clampf(rawSpeed / 1800.0f);

  if (hasSample_) {
    if (smoothing_ > 0.001f) {
      // Estabilização por corda: a ponta filtrada acompanha o cursor presa por
      // uma corda virtual. A distância máxima cresce com a intensidade do slider.
      // A resposta é temporal (não depende da taxa de amostragem do ecrã).
      const ab::Vec2 toPointer = raw - smoothed_;
      const float distance = toPointer.len();
      const float ropeLength = 18.0f * smoothing_;
      ab::Vec2 ropeTarget = raw;
      if (distance > ropeLength && distance > 1.0e-4f) {
        ropeTarget = raw - toPointer * (ropeLength / distance);
      }

      const float followRate = ab::lerpf(24.0f, 72.0f, speed01);
      const float alpha = 1.0f - std::exp(-followRate * dt);
      smoothed_ += (ropeTarget - smoothed_) * alpha;
      filtered.x = smoothed_.x;
      filtered.y = smoothed_.y;

      const float pressureRate = ab::lerpf(26.0f, 72.0f, speed01);
      const float pressureAlpha = 1.0f - std::exp(-pressureRate * dt);
      smoothedPressure_ += (sample.pressure - smoothedPressure_) * pressureAlpha;
      filtered.pressure = std::clamp(smoothedPressure_, 0.0f, 1.0f);
    } else {
      smoothed_ = raw;
      smoothedPressure_ = std::clamp(sample.pressure, 0.0f, 1.0f);
    }
  }
  hasSample_ = true;
  lastInput_ = sample;
  updateDynamics(sample);
  brush_->move(surface_, filtered);
  lastInput_ = sample;
}

void AnimBrushStroke::hold(float dt) {
  if (brush_ && active_) brush_->hold(surface_, std::clamp(dt, 0.0f, 0.25f));
}

std::vector<TileDelta> AnimBrushStroke::finish() {
  if (brush_ && active_) {
    // Ao levantar a caneta, fecha o traço na posição real do último sample.
    // Isto evita que a corda deixe o traço visivelmente suspenso atrás do cursor.
    if (smoothing_ > 0.001f && hasRaw_) {
      ab::InputSample endpoint = lastInput_;
      endpoint.x = lastRaw_.x;
      endpoint.y = lastRaw_.y;
      brush_->move(surface_, endpoint);
      smoothed_ = lastRaw_;
    }
    brush_->end(surface_);
  }
  active_ = false;
  return surface_.takeDeltas();
}

void AnimBrushStroke::cancel() {
  if (brush_ && active_) brush_->end(surface_);
  active_ = false;
  surface_.cancel();
}

bool initializeAnimBrush(const std::string& stampPackPath) {
  (void)ab::BrushLibrary::instance();
  if (stampPackPath.empty()) return false;
  return ab::StampBank::instance().loadPack(stampPackPath);
}

int animBrushCount() {
  return int(ab::BrushLibrary::instance().size());
}

std::string animBrushCatalogJson() {
  return ab::BrushLibrary::instance().catalogJson();
}

std::vector<std::uint32_t> renderAnimBrushPreview(const std::string& brushId, int width, int height) {
  width = std::clamp(width, 96, 480);
  height = std::clamp(height, 24, 96);
  const auto* entry = ab::BrushLibrary::instance().find(brushId);
  if (!entry) return {};
  Bitmap bitmap(width, height);
  ab::StrokeParams params;
  params.size = std::clamp(entry->info.defaultSize, 1.0f, 200.0f);
  params.opacity = 0.92f;
  params.color = entry->info.suggestedColor;
  params.color2 = entry->info.suggestedColor2;
  params.intensity = 1.0f;
  params.seed = 0xA11B005u;
  AnimBrushStroke stroke(bitmap, brushId, params, {});
  if (!stroke.valid()) return {};

  ab::InputSample sample;
  sample.x = 8.0f; sample.y = float(height) * 0.5f; sample.pressure = 0.8f; sample.dt = 1.0f / 60.0f;
  sample.tiltX = 0.15f; sample.tiltY = -0.1f;
  stroke.begin(sample);
  const auto& demo = entry->info.demo;
  for (int i = 1; i <= 72; ++i) {
    const float t = float(i) / 72.0f;
    if (demo == "dot") {
      sample.x = float(width) * 0.5f; sample.y = float(height) * 0.5f;
    } else if (demo == "up") {
      sample.x = float(width) * 0.5f; sample.y = float(height - 6) - t * float(height - 12);
    } else if (demo == "line") {
      sample.x = 8.0f + t * float(width - 16); sample.y = float(height) * 0.5f;
    } else if (demo == "zigzag") {
      sample.x = 8.0f + t * float(width - 16);
      sample.y = float(height) * 0.5f + ((i / 6) % 2 ? 1.0f : -1.0f) * float(height) * 0.18f;
    } else if (demo == "circle") {
      const float a = t * 6.2831853f;
      sample.x = float(width) * 0.5f + std::cos(a) * float(height) * 0.22f;
      sample.y = float(height) * 0.5f + std::sin(a) * float(height) * 0.22f;
    } else if (demo == "arc") {
      sample.x = 8.0f + t * float(width - 16);
      sample.y = float(height) * 0.5f - std::sin(t * 3.1415926f) * float(height) * 0.30f;
    } else {
      sample.x = 8.0f + t * float(width - 16);
      sample.y = float(height) * 0.5f + std::sin(t * 6.2831853f) * float(height) * 0.20f;
    }
    sample.pressure = 0.35f + 0.65f * std::sin(t * 3.1415926f);
    stroke.move(sample);
  }
  if (entry->info.demoHold > 0) stroke.hold(entry->info.demoHold);
  stroke.finish();
  std::vector<std::uint32_t> out(std::size_t(width) * height, 0);
  std::uint8_t p[4]{};
  for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
    bitmap.getPixel(x, y, p);
    out[std::size_t(y) * width + x] = (std::uint32_t(p[3]) << 24) |
      (std::uint32_t(p[0]) << 16) | (std::uint32_t(p[1]) << 8) | p[2];
  }
  return out;
}

}  // namespace pd
