#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "animbrush/brush.hpp"
#include "animbrush/library.hpp"
#include "bitmap.hpp"
#include "brush_dynamics.hpp"
#include "stroke_stabilizer.hpp"
#include "history.hpp"

namespace pd {

// Adapter between AnimBrush and the existing sparse RGBA8 tile canvas.
// Every dab is rasterized by AnimBrush's reference rasterizer, then committed
// into the same Bitmap tiles used by the native renderer and undo history.
class AnimBrushSurface final : public ab::ISurface {
 public:
  explicit AnimBrushSurface(Bitmap& bitmap);
  int width() const override;
  int height() const override;
  void drawDab(const ab::Dab& dab) override;
  void setDynamics(const BrushDynamics& dynamics, const BrushDynamicInput& input, std::uint32_t strokeSeed) { dynamics_ = dynamics; dynamicInput_ = input; strokeSeed_ = strokeSeed; }
  ab::Color getColor(float x, float y, float radius) const override;
  ab::Patch readPatch(ab::IRect rect) const override;
  void compositePatch(const ab::Patch& patch, ab::Blend mode, float opacity) override;
  std::vector<TileDelta> takeDeltas();
  void cancel();

 private:
  struct TileBefore {
    bool existed{false};
    std::vector<std::uint8_t> bytes;
  };
  Bitmap& bitmap_;
  std::map<int, TileBefore> before_;
  BrushDynamics dynamics_{};
  BrushDynamicInput dynamicInput_{};
  std::uint32_t strokeSeed_{0};

  void captureTile(int tx, int ty);
  void writeRaster(const ab::RasterSurface& raster, int x0, int y0);
  void writePatch(const ab::Patch& patch, ab::Blend mode, float opacity);
};

class AnimBrushStroke {
 public:
  AnimBrushStroke(Bitmap& bitmap, const std::string& brushId,
                  const ab::StrokeParams& params,
                  const std::map<std::string, float>& parameterValues,
                  float smoothing = 0.0f,
                  const BrushDynamics& dynamics = BrushDynamics{});
  ~AnimBrushStroke();
  bool valid() const { return brush_ != nullptr; }
  void begin(const ab::InputSample& sample);
  void move(const ab::InputSample& sample);
  void hold(float dt);
  std::vector<TileDelta> finish();
  void cancel();

 private:
  AnimBrushSurface surface_;
  std::unique_ptr<ab::Brush> brush_;
  ab::StrokeParams params_;
  bool active_{false};
  float smoothing_{0.0f};
  BrushDynamics dynamics_{};
  ab::Vec2 lastRaw_{};
  RopeStabilizer stabilizer_;
  ab::InputSample lastInput_{};
  bool hasRaw_{false};
  float maxPressure_{1.0f};
  float elapsed_{0.0f}, totalDistance_{0.0f}, smoothedSpeed_{0.0f};
  std::uint32_t sampleIndex_{0};
  void updateDynamics(const ab::InputSample& sample);
};

bool initializeAnimBrush(const std::string& stampPackPath);
int animBrushCount();
std::string animBrushCatalogJson();
std::vector<std::uint32_t> renderAnimBrushPreview(const std::string& brushId,
                                                   int width = 240, int height = 56);

}  // namespace pd
