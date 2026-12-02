// claude-hud: mostra na tela o que o Claude Code está fazendo.
//
// Recebe eventos do recadeiro, pelo Wi-Fi, e da serial USB. Um por linha:
// "<origem> <estado> [id] [chave=valor ...] [| texto]". Com o recadeiro
// conectado, vale só o que vem dele: a mesma sessão não é contada duas vezes.
//
// Comandos extras da serial:
//   ping                responde "pong claude-hud"
//   demo                liga/desliga um passeio por todos os estados
//   shot                devolve o quadro atual em hexadecimal
//   set <item> <valor>  grava ssid, pass, host ou token da rede
//   apply               reconecta com o que foi gravado
//   status              descreve o estado da rede
//   click, hold, flip   no painel, o mesmo que um toque curto, longo ou de 3
//                       segundos no botão

#include <Arduino.h>

#include "net.h"
#include "screen.h"
#include "tracker.h"

namespace {

hud::Tracker tracker;

char line[256];
size_t line_len = 0;

void handle_line(const char* text, uint32_t now) {
  if (strcmp(text, "ping") == 0) {
    Serial.println("pong claude-hud");
  } else if (strcmp(text, "demo") == 0) {
    screen::set_demo(!screen::demo(), now);
  } else if (strcmp(text, "shot") == 0) {
    screen::shot(Serial);
  } else if (strncmp(text, "set ", 4) == 0) {
    const char* key = text + 4;
    const char* space = strchr(key, ' ');
    char name[8] = "";
    if (space && static_cast<size_t>(space - key) < sizeof(name)) memcpy(name, key, space - key);
    Serial.println(space && net::set(name, space + 1) ? "ok" : "erro");
  } else if (strcmp(text, "apply") == 0) {
    net::apply();
    Serial.println("ok");
  } else if (strcmp(text, "status") == 0) {
    net::status(Serial);
  } else if (screen::command(text, now)) {
  } else if (!net::online() && tracker.handle(text, now)) {
    screen::set_demo(false, now);
  }
  // Linha desconhecida é ignorada em silêncio: se o terminal do PC estiver com
  // eco ligado, qualquer resposta voltaria para cá como um comando novo.
}

void read_serial(uint32_t now) {
  while (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') {
      line[line_len] = '\0';
      if (line_len) handle_line(line, now);
      line_len = 0;
    } else if (line_len + 1 < sizeof(line)) {
      line[line_len++] = c;
    }
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(50);
  screen::begin();
  net::begin();
}

void loop() {
  const uint32_t now = millis();
  read_serial(now);

  char event[net::kEventSize];
  while (net::poll(event, sizeof(event))) {
    if (tracker.handle(event, now)) screen::set_demo(false, now);
  }

  screen::update(tracker, now, net::configured() && !net::online());
}
