#pragma once

#include <stdint.h>

namespace lcd {

// Liga o visor, com a tela preta e a luz de fundo apagada. flipped desenha de
// cabeça para baixo em relação ao que config.h pede.
void begin(bool flipped);

// Vira a imagem 180 graus, ou a desvira. Vale a partir do próximo quadro.
void flip(bool flipped);

// Envia um quadro inteiro (wide::W * wide::H pixels RGB565, ordem nativa).
void push(const uint16_t* fb);

// Luz de fundo, de 0 a 255.
void backlight(uint8_t level);

}  // namespace lcd
