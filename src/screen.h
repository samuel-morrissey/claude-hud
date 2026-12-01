// A tela da placa e o que mais ela tiver para mostrar o estado: cada placa
// tem a sua versão, em small/ ou wide/.
#pragma once

#include <Arduino.h>

#include "tracker.h"

namespace screen {

void begin();

// Desenha o próximo quadro, se já for hora. offline diz que não há conexão
// com o recadeiro.
void update(hud::Tracker& tracker, uint32_t now, bool offline);

// Liga ou desliga um passeio por todos os estados, sem sessões de verdade.
void set_demo(bool on, uint32_t now);
bool demo();

// Escreve o quadro atual em hexadecimal.
void shot(Print& out);

// Trata um comando da serial que só esta placa conhece. Devolve false para o
// que não é com ela.
bool command(const char* text, uint32_t now);

}  // namespace screen
