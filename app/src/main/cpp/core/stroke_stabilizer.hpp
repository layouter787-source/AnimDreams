#pragma once

#include <algorithm>
#include <cmath>

#include "math.hpp"

namespace pd {

// Shared, time-based virtual-rope stabilizer used by every drawing brush path.
// Coordinates and brush diameter are expressed in canvas pixels.
class RopeStabilizer {
 public:
  struct Result {
    Vec2 position{};
    float pressure{1.0f};
  };

  void reset(Vec2 position, float pressure) {
    position_ = lastRaw_ = position;
    pressure_ = std::clamp(pressure, 0.0f, 1.0f);
    initialized_ = true;
  }

  Result update(Vec2 raw, float pressure, float dt, float strength,
                float brushDiameter) {
    pressure = std::clamp(pressure, 0.0f, 1.0f);
    dt = std::clamp(dt, 1.0f / 240.0f, 0.1f);
    strength = std::clamp(strength, 0.0f, 1.0f);

    if (!initialized_) {
      reset(raw, pressure);
      return {position_, pressure_};
    }

    const Vec2 rawDelta = raw - lastRaw_;
    const float rawSpeed = rawDelta.length() / dt;
    lastRaw_ = raw;

    if (strength <= 0.001f) {
      position_ = raw;
      pressure_ = pressure;
      return {position_, pressure_};
    }

    // A longer rope at higher settings gives the stabilizer room to absorb
    // hand jitter. Its scale follows the selected brush diameter, not screen zoom.
    const float ropeLimit = std::clamp(std::max(12.0f, brushDiameter * 2.2f),
                                       12.0f, 64.0f);
    const float ropeLength = ropeLimit * strength;
    const Vec2 toPointer = raw - position_;
    const float distance = toPointer.length();
    Vec2 target = raw;
    if (distance > ropeLength && distance > 1.0e-4f) {
      target = raw - toPointer * (ropeLength / distance);
    }

    // Use elapsed time so the feel remains stable across 30/60/120 Hz input.
    // Slow movements receive stronger damping; fast movements retain control.
    const float speed01 = std::clamp(rawSpeed / 1600.0f, 0.0f, 1.0f);
    const float response = std::lerp(8.5f, 24.0f, speed01);
    const float strengthFactor = std::lerp(1.0f, 0.58f, strength);
    const float followRate = response * strengthFactor;
    const float alpha = 1.0f - std::exp(-followRate * dt);
    position_ = position_ + (target - position_) * alpha;

    const float pressureRate = std::max(8.0f, followRate * 1.45f);
    const float pressureAlpha = 1.0f - std::exp(-pressureRate * dt);
    pressure_ += (pressure - pressure_) * pressureAlpha;

    return {position_, std::clamp(pressure_, 0.0f, 1.0f)};
  }

 private:
  Vec2 position_{};
  Vec2 lastRaw_{};
  float pressure_{1.0f};
  bool initialized_{false};
};

}  // namespace pd
