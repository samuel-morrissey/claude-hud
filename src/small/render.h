// Desenho da tela. Sem dependência de Arduino: compila igual na placa e no PC,
// onde tools/preview gera as imagens de conferência.
#pragma once

#include <stdint.h>

#include "../hud.h"

namespace hud {

constexpr int W = 96;
constexpr int H = 54;

// Preenche fb (W*H pixels RGB565, ordem nativa) com o quadro de v.
void render(const View& v, uint16_t* fb);

}  // namespace hud
