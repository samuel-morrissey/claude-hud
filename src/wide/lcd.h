#pragma once

#include <stdint.h>

namespace lcd {

// Liga o visor, com a tela preta e a luz de fundo apagada.
void begin();

// Envia um quadro inteiro (wide::W * wide::H pixels RGB565, ordem nativa).
void push(const uint16_t* fb);

// Luz de fundo, de 0 a 255.
void backlight(uint8_t level);

}  // namespace lcd
