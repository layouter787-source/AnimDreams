#pragma once
// Renderizador de CPU (exportação PNG/MP4, miniaturas). Mesmo resultado visual do renderizador GL.
#include <cstdint>
#include <vector>

#include "compose.hpp"

namespace pd {

struct Raster {
  int w{}, h{};
  std::vector<std::uint8_t> rgba;  // alfa pré-multiplicado
};

// Renderiza uma lista de itens em um buffer w*h cobrindo o palco inteiro.
Raster renderItems(const Movie& m, const std::vector<DrawItem>& items, int outW, int outH, bool whiteBackground);
Raster renderStage(const Movie& m, int frame, int outW, int outH, bool whiteBackground);
std::vector<std::uint8_t> toStraightAlpha(const Raster& r);

}  // namespace pd
