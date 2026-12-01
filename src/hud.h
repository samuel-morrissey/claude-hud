// O que o visor sabe sobre as sessões do Claude Code. Sem dependência de
// Arduino: vale igual na placa e no PC.
#pragma once

#include <stdint.h>

namespace hud {

enum class State : uint8_t { Sleep, Idle, Thinking, Working, Waiting, Done };
enum class Source : uint8_t { Pc, Cloud, Phone };
// O tipo de trabalho em andamento: escolhe a cena do boneco no painel.
enum class Kind : uint8_t { Other, Code, Read, Run, Web, Agent };

// Resumo para o visor pequeno: só a sessão mais urgente.
struct View {
  State state;
  Source source;
  uint8_t sessions;  // sessões abertas, somando todas as origens
  uint32_t now;      // relógio livre, em ms
  uint32_t since;    // ms desde que este estado começou
  bool offline;      // sem conexão com o recadeiro
};

constexpr int kMaxSessions = 8;
// Valor de um percentual que ainda não foi informado.
constexpr uint8_t kUnknown = 255;

// Uma sessão, como o painel a mostra.
struct Row {
  State state;
  Source source;
  Kind kind;
  uint32_t since;    // ms desde que este estado começou
  char id[12];
  char project[20];  // nome da pasta de trabalho
  char text[128];    // o que a sessão faz ou pergunta, em UTF-8
  uint8_t context;   // % da janela de contexto em uso, ou kUnknown
  uint32_t cents;    // custo acumulado, em centavos de dólar
  uint8_t agents;    // subagentes rodando
};

// Tudo o que o painel desenha.
struct Scene {
  Row rows[kMaxSessions];  // em ordem estável, para a lista não pular
  uint8_t count;
  uint8_t urgent;  // índice da sessão mais urgente; só vale com count > 0
  uint8_t limit;   // % do limite de uso de 5 horas, ou kUnknown
  uint32_t now;    // relógio livre, em ms
  bool offline;    // sem conexão com o recadeiro
};

}  // namespace hud
