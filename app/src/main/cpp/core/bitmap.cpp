#include "bitmap.hpp"

#include <cstring>

namespace pd {

std::uint32_t nextTileVersion() {
  static std::atomic<std::uint32_t> counter{1};
  return counter.fetch_add(1, std::memory_order_relaxed);
}

Bitmap::Bitmap(int w, int h)
    : w_(w), h_(h), tx_((w + kTile - 1) / kTile), ty_((h + kTile - 1) / kTile), tiles_(std::size_t(tx_) * ty_) {}

Tile* Bitmap::tile(int tx, int ty) const {
  if (tx < 0 || ty < 0 || tx >= tx_ || ty >= ty_) return nullptr;
  return tiles_[std::size_t(ty) * tx_ + tx].get();
}

Tile& Bitmap::ensure(int tx, int ty) {
  auto& slot = tiles_[std::size_t(ty) * tx_ + tx];
  if (!slot) slot = std::make_unique<Tile>();
  return *slot;
}

void Bitmap::removeTile(int tx, int ty) {
  if (tx >= 0 && ty >= 0 && tx < tx_ && ty < ty_) tiles_[std::size_t(ty) * tx_ + tx].reset();
}

bool Bitmap::empty() const {
  for (const auto& t : tiles_) if (t) return false;
  return true;
}

void Bitmap::getPixel(int x, int y, std::uint8_t out[4]) const {
  std::memset(out, 0, 4);
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
  if (const Tile* t = tile(x / kTile, y / kTile)) {
    const std::size_t i = (std::size_t(y % kTile) * kTile + (x % kTile)) * 4;
    std::memcpy(out, &t->px[i], 4);
  }
}

void Bitmap::clear() { for (auto& t : tiles_) t.reset(); }

}  // namespace pd
