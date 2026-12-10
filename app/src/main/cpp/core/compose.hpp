#pragma once
// Composição do palco: transforma o modelo + frame atual em uma lista de itens de desenho
// (usada tanto pelo renderizador GL quanto pelo renderizador de CPU/exportação).
#include <vector>

#include "model.hpp"

namespace pd {

struct DrawItem {
  Id art{0};
  Mat3 xf;                 // espaço da arte -> espaço do palco (pixels)
  float opacity{1};
  Blend blend{Blend::Normal};
  float hue{0}, sat{1}, bri{0};
  float blur{0};
  Id content{0};
  float tint[4]{0, 0, 0, 0};  // tint[3] > 0 => pinta a arte com esta cor (onion skin)
};

Mat3 contentMatrix(const Movie& m, const Content& c, int local);
void contentFilters(const Content& c, int local, DrawItem& it);
Id artAt(const FlipTrack& ft, int local);

void buildScene(const Movie& m, int frame, std::vector<DrawItem>& out);
// Palco do modo Desenho: só um content, sem transformação, com as faixas do Flipbook.
void buildDrawScene(const Movie& m, const Content& c, int local, std::vector<DrawItem>& out);
// Onion skin: quadros anteriores/seguintes da faixa ativa.
void buildOnion(const Movie& m, const Content& c, int ft, int local, int before, int after,
                std::vector<DrawItem>& out);

bool contentBounds(const Movie& m, const Content& c, int local, Vec2 corners[4]);

}  // namespace pd
