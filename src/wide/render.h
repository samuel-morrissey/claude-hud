// Desenho do painel de 320x172. Sem dependência de Arduino: compila igual na
// placa e no PC, onde tools/preview_wide gera as imagens de conferência.
#pragma once

#include <stdint.h>

#include "../hud.h"

namespace hud {
namespace wide {

constexpr int W = 320;
constexpr int H = 172;

enum class Page : uint8_t {
  Dash,    // o boneco da sessão em destaque e a lista de todas as sessões
  Detail,  // uma sessão por inteiro
};

struct Panel {
  Page page;
  int8_t focus;  // índice da sessão em destaque, ou -1 para a mais urgente
};

// Preenche fb (W*H pixels RGB565, ordem nativa) com o quadro de s.
void render(const Scene& s, const Panel& p, uint16_t* fb);

struct Rgb {
  uint8_t r, g, b;
};

// Cor do LED para a sessão mais urgente: dá para saber de longe, sem ler a
// tela, se alguma sessão espera por você.
Rgb led(const Scene& s);

// A tela pode ficar mais escura? Vale quando nada acontece.
bool resting(const Scene& s);

}  // namespace wide
}  // namespace hud
