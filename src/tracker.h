// Guarda o estado de cada sessão do Claude Code e decide qual aparece na tela.
// Sem dependência de Arduino, para ser testado no PC.
#pragma once

#include <stdint.h>

#include "hud.h"

namespace hud {

class Tracker {
 public:
  // Linha no formato "<origem> <estado> [id] [chave=valor ...] [| texto]", ou
  // "reset", que esquece todas as sessões.
  //   origem: pc | cloud | phone
  //   estado: start | idle | thinking | working | waiting | done | end | info
  //   chaves: p=projeto  c=% de contexto  u=custo em centavos
  //           a=subagentes (ou a=+1, a=-1)  l=% do limite de 5 horas
  //           k=tipo de trabalho: code | read | run | web | agent | other
  //   texto:  o que a sessão faz ou pergunta; sem a barra, o texto anterior
  //           fica; com a barra e nada depois, ele é apagado
  // "info" só atualiza os dados de uma sessão já conhecida, sem mudar o
  // estado. Devolve false quando a linha não é um evento válido.
  bool handle(const char* line, uint32_t now);

  View view(uint32_t now);
  void scene(uint32_t now, Scene* out);

 private:
  struct Session {
    bool used = false;
    char id[12] = "";
    Source source = Source::Pc;
    State state = State::Idle;
    Kind kind = Kind::Other;
    uint32_t since = 0;    // quando entrou no estado atual
    uint32_t updated = 0;  // último evento recebido
    char project[20] = "";
    char text[128] = "";
    uint8_t context = kUnknown;
    uint32_t cents = 0;
    uint8_t agents = 0;
  };

  Session sessions_[kMaxSessions];
  uint8_t limit_ = kUnknown;

  Session* find(Source source, const char* id);
  Session* allocate(uint32_t now);
  void expire(uint32_t now);
  const Session* most_urgent(uint32_t now) const;
};

}  // namespace hud
