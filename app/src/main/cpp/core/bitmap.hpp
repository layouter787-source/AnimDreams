#pragma once
// Bitmap esparso em tiles 128x128, RGBA8 com alfa pré-multiplicado.
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace pd {

inline constexpr int kTile = 128;
inline constexpr std::size_t kTileBytes = std::size_t(kTile) * kTile * 4;

std::uint32_t nextTileVersion();  // contador global, incrementa a cada modificação

struct Tile {
  std::array<std::uint8_t, kTileBytes> px{};
  std::uint32_t version{nextTileVersion()};
  void touch() { version = nextTileVersion(); }
};

class Bitmap {
 public:
  Bitmap(int w, int h);
  int width() const { return w_; }
  int height() const { return h_; }
  int tilesX() const { return tx_; }
  int tilesY() const { return ty_; }
  Tile* tile(int tx, int ty) const;
  Tile& ensure(int tx, int ty);
  void removeTile(int tx, int ty);
  bool empty() const;
  void getPixel(int x, int y, std::uint8_t out[4]) const;  // premultiplicado; fora/ausente = 0
  void clear();
  template <class F>
  void forEachTile(F&& f) const {
    for (int ty = 0; ty < ty_; ++ty)
      for (int tx = 0; tx < tx_; ++tx)
        if (Tile* t = tiles_[std::size_t(ty) * tx_ + tx].get()) f(tx, ty, *t);
  }

 private:
  int w_, h_, tx_, ty_;
  std::vector<std::unique_ptr<Tile>> tiles_;
};

}  // namespace pd
