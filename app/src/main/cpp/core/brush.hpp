#pragma once
// Motor de pincel: suavização (streamline), espaçamento, pressão, buffer de traço
// (a opacidade do pincel não acumula entre carimbos do mesmo traço) e deltas para desfazer.
#include <unordered_map>
#include <vector>

#include "bitmap.hpp"
#include "math.hpp"

namespace pd {

enum class BrushKind : std::uint8_t { Paint, Smudge, Erase };
enum class StabilizerMode : std::uint8_t { None, Streamline, Rope };
enum class BrushPreset : std::uint8_t {
  Pencil, Ink, GPen, Marker, SoftAirbrush, HardAirbrush, Glow, Neon,
  Sparkle, Star, Leaf, Foliage, Pine, Grass, Cloud, Watercolor,
  Charcoal, Chalk, TextureDots, SoftEraser, Smudge, Count
};

struct BrushParams {
  BrushKind kind{BrushKind::Paint};
  float size{14};              // diâmetro em px do canvas
  float opacity{1};            // 0..1 (opacidade do traço)
  float hardness{0.85f};       // 0 = macio, 1 = duro
  float spacing{0.1f};         // fração do diâmetro
  float pressureSize{0.65f};   // quanto a pressão afeta o tamanho
  float pressureOpacity{0.0f}; // quanto a pressão afeta a opacidade
  float streamline{0.35f};     // filtro exponencial para o modo Streamline
  StabilizerMode stabilizer{StabilizerMode::Streamline};
  BrushPreset preset{BrushPreset::Pencil};
  float ropeLength{24.0f};     // comprimento do fio em pixels do canvas
  float scatter{0.0f};         // dispersão determinística por carimbo
  Color color{0.08f, 0.08f, 0.1f, 1.0f};
};

struct TileDelta {
  int tx{}, ty{};
  std::vector<std::uint8_t> before;  // vazio = tile não existia
  std::vector<std::uint8_t> after;   // vazio = tile ficou vazio/removido
};

class Stroke {
 public:
  Stroke(Bitmap& bm, const BrushParams& p);
  void add(Vec2 pos, float pressure);
  void finish();
  void cancel();  // desfaz tudo que este traço pintou
  std::vector<TileDelta> takeDeltas();
  bool touchedAnything() const { return !touched_.empty(); }
  bool usesRope() const { return p_.stabilizer == StabilizerMode::Rope; }
  Vec2 ropePosition() const { return ropePos_; }

 private:
  struct Touched {
    std::vector<std::uint8_t> before;
    bool existed{false};
    std::vector<std::uint8_t> mask;
  };
  Bitmap& bm_;
  BrushParams p_;
  std::unordered_map<int, Touched> touched_;
  bool started_{false};
  Vec2 smooth_{}, ctrl_{}, mid_{}, ropePos_{}, lastRaw_{};
  std::uint32_t stampIndex_{0};
  float pr_{1}, carry_{0};
  float smudge_[4]{};
  bool smudgeInit_{false};

  Touched* touch(int tx, int ty);
  void segment(Vec2 a, Vec2 c, Vec2 b, float p0, float p1);
  void stampAt(Vec2 p, float pressure);
};

}  // namespace pd
