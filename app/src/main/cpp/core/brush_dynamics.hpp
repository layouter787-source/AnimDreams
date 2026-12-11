#pragma once
// Krita-inspired sensor/curve dynamics, implemented independently for AnimDreams.
// Inputs and curves are normalized; each output property owns up to three sensors.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace pd {

enum class BrushDynamicSensor : std::uint8_t {
  Pressure, PressureIn, Speed, XTilt, YTilt, TiltDirection, TiltElevation,
  DrawingAngle, Rotation, Distance, Time, Fade, Random, RandomPerStroke, TangentialPressure, Count
};
enum class BrushDynamicTarget : std::uint8_t { Size, Opacity, Angle, Spacing, Scatter, Count };
enum class BrushDynamicCombine : std::uint8_t { Multiply, Add, Maximum, Minimum, Difference };

struct BrushSensorCurve {
  bool enabled{false};
  BrushDynamicSensor sensor{BrushDynamicSensor::Pressure};
  float strength{1.0f};
  // Five editable points at x = 0, .25, .5, .75, 1.
  std::array<float, 5> curve{{0.0f, 0.25f, 0.5f, 0.75f, 1.0f}};
};

struct BrushDynamicChannel {
  bool enabled{false};
  BrushDynamicCombine combine{BrushDynamicCombine::Multiply};
  std::array<BrushSensorCurve, 3> sensors{};
};

struct BrushDynamics {
  bool enabled{true};
  std::array<BrushDynamicChannel, static_cast<std::size_t>(BrushDynamicTarget::Count)> targets{};
};

struct BrushDynamicInput {
  float pressure{1.0f};
  float pressureIn{1.0f};
  float speed{0.0f};
  float tiltX{0.5f};
  float tiltY{0.5f};
  float tiltDirection{0.0f};
  float tiltElevation{1.0f};
  float drawingAngle{0.0f};
  float rotation{0.5f};
  float distance{0.0f};
  float time{0.0f};
  float fade{0.0f};
  float random{0.5f};
  float randomPerStroke{0.5f};
  float tangentialPressure{0.5f};
};

struct BrushDabModifiers {
  float size{1.0f};
  float opacity{1.0f};
  float angle{0.0f};
  float spacing{1.0f};
  float scatter{0.0f};
};

inline float evaluateBrushCurve(const std::array<float, 5>& points, float x) {
  x = std::clamp(x, 0.0f, 1.0f);
  const float scaled = x * 4.0f;
  const int i = std::min(3, static_cast<int>(scaled));
  const float t = scaled - static_cast<float>(i);
  const float p0 = points[static_cast<std::size_t>(std::max(0, i - 1))];
  const float p1 = points[static_cast<std::size_t>(i)];
  const float p2 = points[static_cast<std::size_t>(i + 1)];
  const float p3 = points[static_cast<std::size_t>(std::min(4, i + 2))];
  // Catmull-Rom interpolation gives a smooth editable transfer curve.
  const float t2 = t * t, t3 = t2 * t;
  const float value = 0.5f * ((2.0f * p1) + (-p0 + p2) * t +
      (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
      (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
  return std::clamp(value, 0.0f, 1.0f);
}

inline float brushSensorValue(BrushDynamicSensor sensor, const BrushDynamicInput& in) {
  switch (sensor) {
    case BrushDynamicSensor::Pressure: return std::clamp(in.pressure, 0.0f, 1.0f);
    case BrushDynamicSensor::PressureIn: return std::clamp(in.pressureIn, 0.0f, 1.0f);
    case BrushDynamicSensor::Speed: return std::clamp(in.speed, 0.0f, 1.0f);
    case BrushDynamicSensor::XTilt: return std::clamp(in.tiltX, 0.0f, 1.0f);
    case BrushDynamicSensor::YTilt: return std::clamp(in.tiltY, 0.0f, 1.0f);
    case BrushDynamicSensor::TiltDirection: return std::clamp(in.tiltDirection, 0.0f, 1.0f);
    case BrushDynamicSensor::TiltElevation: return std::clamp(in.tiltElevation, 0.0f, 1.0f);
    case BrushDynamicSensor::DrawingAngle: return std::clamp(in.drawingAngle, 0.0f, 1.0f);
    case BrushDynamicSensor::Rotation: return std::clamp(in.rotation, 0.0f, 1.0f);
    case BrushDynamicSensor::Distance: return std::clamp(in.distance, 0.0f, 1.0f);
    case BrushDynamicSensor::Time: return std::clamp(in.time, 0.0f, 1.0f);
    case BrushDynamicSensor::Fade: return std::clamp(in.fade, 0.0f, 1.0f);
    case BrushDynamicSensor::Random: return std::clamp(in.random, 0.0f, 1.0f);
    case BrushDynamicSensor::RandomPerStroke: return std::clamp(in.randomPerStroke, 0.0f, 1.0f);
    case BrushDynamicSensor::TangentialPressure: return std::clamp(in.tangentialPressure, 0.0f, 1.0f);
    case BrushDynamicSensor::Count: break;
  }
  return 0.0f;
}

inline float combineBrushDynamics(const std::array<float, 3>& values, int count,
                                  BrushDynamicCombine mode, float neutral, bool additive) {
  if (count <= 0) return neutral;
  float lo = values[0], hi = values[0];
  if (mode == BrushDynamicCombine::Multiply && !additive) {
    float result = 1.0f;
    for (int i = 0; i < count; ++i) result *= values[static_cast<std::size_t>(i)];
    return result;
  }
  for (int i = 1; i < count; ++i) {
    lo = std::min(lo, values[static_cast<std::size_t>(i)]);
    hi = std::max(hi, values[static_cast<std::size_t>(i)]);
  }
  switch (mode) {
    case BrushDynamicCombine::Multiply:
    case BrushDynamicCombine::Add:
      if (additive) {
        float sum = 0.0f;
        for (int i = 0; i < count; ++i) sum += values[static_cast<std::size_t>(i)];
        return sum;
      } else {
        float result = neutral;
        for (int i = 0; i < count; ++i) result += values[static_cast<std::size_t>(i)] - neutral;
        return result;
      }
    case BrushDynamicCombine::Maximum: return hi;
    case BrushDynamicCombine::Minimum: return lo;
    case BrushDynamicCombine::Difference: return additive ? hi - lo : neutral + hi - lo;
  }
  return neutral;
}

inline BrushDabModifiers evaluateBrushDynamics(const BrushDynamics& settings,
                                                 const BrushDynamicInput& input) {
  BrushDabModifiers out;
  if (!settings.enabled) return out;
  for (std::size_t targetIndex = 0; targetIndex < settings.targets.size(); ++targetIndex) {
    const auto& channel = settings.targets[targetIndex];
    if (!channel.enabled) continue;
    std::array<float, 3> values{};
    int count = 0;
    const auto target = static_cast<BrushDynamicTarget>(targetIndex);
    const bool additive = target == BrushDynamicTarget::Angle || target == BrushDynamicTarget::Scatter;
    for (const auto& rule : channel.sensors) {
      if (!rule.enabled || count >= 3) continue;
      const float raw = evaluateBrushCurve(rule.curve, brushSensorValue(rule.sensor, input));
      const float strength = std::clamp(rule.strength, 0.0f, 1.0f);
      float mapped = raw;
      if (target == BrushDynamicTarget::Size || target == BrushDynamicTarget::Opacity) {
        mapped = 0.05f + raw * 1.95f;
        mapped = 1.0f + (mapped - 1.0f) * strength;
      } else if (target == BrushDynamicTarget::Angle) {
        mapped = (raw - 0.5f) * 6.28318530718f * strength;
      } else if (target == BrushDynamicTarget::Spacing) {
        mapped = 0.2f + raw * 3.8f;
        mapped = 1.0f + (mapped - 1.0f) * strength;
      } else {
        mapped = raw * 2.0f * strength;
      }
      values[static_cast<std::size_t>(count++)] = mapped;
    }
    if (count == 0) continue;
    const float neutral = additive ? 0.0f : 1.0f;
    const float combined = combineBrushDynamics(values, count, channel.combine, neutral, additive);
    switch (target) {
      case BrushDynamicTarget::Size: out.size = std::clamp(combined, 0.03f, 4.0f); break;
      case BrushDynamicTarget::Opacity: out.opacity = std::clamp(combined, 0.0f, 2.0f); break;
      case BrushDynamicTarget::Angle: out.angle = std::clamp(combined, -6.2831853f, 6.2831853f); break;
      case BrushDynamicTarget::Spacing: out.spacing = std::clamp(combined, 0.2f, 4.0f); break;
      case BrushDynamicTarget::Scatter: out.scatter = std::clamp(combined, 0.0f, 4.0f); break;
      case BrushDynamicTarget::Count: break;
    }
  }
  return out;
}

}  // namespace pd
