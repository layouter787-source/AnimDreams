#pragma once
// Codificador PNG mínimo (deflate "stored"): sem dependências, suficiente para exportar frames.
#include <cstdint>
#include <vector>

namespace pd {
std::vector<std::uint8_t> encodePng(int w, int h, const std::uint8_t* rgbaStraight);
}
