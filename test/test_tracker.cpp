// Testes do Tracker, rodados no PC: make test

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../src/tracker.h"

using namespace hud;

static int failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::printf("FALHOU %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                  \
    }                                                              \
  } while (0)

constexpr uint32_t kSecond = 1000;
constexpr uint32_t kMinute = 60 * kSecond;

static void sem_sessoes_dorme() {
  Tracker t;
  const View v = t.view(0);
  CHECK(v.state == State::Sleep);
  CHECK(v.sessions == 0);
}

static void segue_o_ciclo_de_uma_sessao() {
  Tracker t;
  CHECK(t.handle("pc start abc", 0));
  CHECK(t.view(1).state == State::Idle);
  CHECK(t.handle("pc thinking abc", 10));
  CHECK(t.view(11).state == State::Thinking);
  CHECK(t.handle("pc working abc", 20));
  CHECK(t.view(21).state == State::Working);
  CHECK(t.handle("pc done abc", 30));
  CHECK(t.view(31).state == State::Done);
  CHECK(t.view(31).sessions == 1);
  CHECK(t.handle("pc end abc", 40));
  CHECK(t.view(41).state == State::Sleep);
}

static void since_conta_desde_a_troca_de_estado() {
  Tracker t;
  t.handle("pc working abc", 1000);
  t.handle("pc working abc", 3000);
  CHECK(t.view(4000).since == 3000);
}

static void comemoracao_acaba_e_depois_dorme() {
  Tracker t;
  t.handle("pc done abc", 0);
  CHECK(t.view(19 * kSecond).state == State::Done);
  CHECK(t.view(21 * kSecond).state == State::Idle);
  CHECK(t.view(21 * kSecond + 6 * kMinute).state == State::Sleep);
}

static void mostra_a_sessao_mais_urgente() {
  Tracker t;
  t.handle("pc working a", 0);
  t.handle("cloud waiting b", 10);
  t.handle("phone thinking c", 20);
  const View v = t.view(30);
  CHECK(v.state == State::Waiting);
  CHECK(v.source == Source::Cloud);
  CHECK(v.sessions == 3);

  t.handle("cloud end b", 40);
  CHECK(t.view(50).state == State::Working);
  CHECK(t.view(50).source == Source::Pc);
}

static void mesmo_id_em_origens_diferentes_sao_sessoes_distintas() {
  Tracker t;
  t.handle("pc working a", 0);
  t.handle("cloud working a", 0);
  CHECK(t.view(1).sessions == 2);
}

static void sessao_sem_eventos_expira() {
  Tracker t;
  t.handle("pc working a", 0);
  CHECK(t.view(29 * kMinute).state == State::Working);
  CHECK(t.view(31 * kMinute).state == State::Sleep);
  CHECK(t.view(31 * kMinute).sessions == 0);
}

static void tabela_cheia_descarta_a_mais_antiga() {
  Tracker t;
  char line[32];
  for (int i = 0; i < 9; i++) {
    std::snprintf(line, sizeof(line), "pc working s%d", i);
    t.handle(line, i * 10);
  }
  CHECK(t.view(100).sessions == 8);
  // s0 saiu: encerrar de novo não muda a contagem.
  t.handle("pc end s0", 110);
  CHECK(t.view(120).sessions == 8);
  t.handle("pc end s8", 130);
  CHECK(t.view(140).sessions == 7);
}

static void recusa_linhas_invalidas() {
  Tracker t;
  CHECK(!t.handle("", 0));
  CHECK(!t.handle("pc", 0));
  CHECK(!t.handle("tv working a", 0));
  CHECK(!t.handle("pc dancing a", 0));
  CHECK(!t.handle("HUD ST7735 96x54", 0));
  CHECK(t.view(1).sessions == 0);
}

static void aceita_linha_sem_id_e_com_fim_de_linha() {
  Tracker t;
  CHECK(t.handle("pc working\r\n", 0));
  CHECK(t.handle("pc done", 10));
  CHECK(t.view(11).sessions == 1);
  CHECK(t.view(11).state == State::Done);
}

static void guarda_projeto_texto_e_medidas() {
  Tracker t;
  CHECK(t.handle("pc working abc p=claude-hud c=42 u=123 l=63 | Editando render.cpp", 0));
  Scene s;
  t.scene(1000, &s);
  CHECK(s.count == 1);
  CHECK(s.limit == 63);
  CHECK(s.rows[0].state == State::Working);
  CHECK(s.rows[0].since == 1000);
  CHECK(std::strcmp(s.rows[0].id, "abc") == 0);
  CHECK(std::strcmp(s.rows[0].project, "claude-hud") == 0);
  CHECK(std::strcmp(s.rows[0].text, "Editando render.cpp") == 0);
  CHECK(s.rows[0].context == 42);
  CHECK(s.rows[0].cents == 123);
}

static void guarda_o_tipo_de_trabalho() {
  Tracker t;
  Scene s;
  t.handle("pc working abc", 0);
  t.scene(1, &s);
  CHECK(s.rows[0].kind == Kind::Other);
  t.handle("pc working abc k=code | Editando a.cpp", 2);
  t.scene(3, &s);
  CHECK(s.rows[0].kind == Kind::Code);
  // Sem a chave, o tipo anterior fica.
  t.handle("pc thinking abc", 4);
  t.scene(5, &s);
  CHECK(s.rows[0].kind == Kind::Code);
  t.handle("pc working abc k=novidade", 6);
  t.scene(7, &s);
  CHECK(s.rows[0].kind == Kind::Other);
}

static void sessao_nova_ainda_nao_tem_medidas() {
  Tracker t;
  t.handle("pc working abc", 0);
  Scene s;
  t.scene(1, &s);
  CHECK(s.limit == kUnknown);
  CHECK(s.rows[0].context == kUnknown);
  CHECK(s.rows[0].cents == 0);
  CHECK(s.rows[0].project[0] == '\0');
  CHECK(s.rows[0].text[0] == '\0');
}

static void texto_fica_ate_ser_trocado_ou_apagado() {
  Tracker t;
  Scene s;
  t.handle("pc working abc | Rodando make test", 0);
  // Pedido de permissão: chega sem texto, e o que está em jogo é o comando.
  t.handle("pc waiting abc", 10);
  t.scene(20, &s);
  CHECK(s.rows[0].state == State::Waiting);
  CHECK(std::strcmp(s.rows[0].text, "Rodando make test") == 0);
  t.handle("pc working abc | Lendo a.txt", 30);
  t.scene(40, &s);
  CHECK(std::strcmp(s.rows[0].text, "Lendo a.txt") == 0);
  t.handle("pc done abc |", 50);
  t.scene(60, &s);
  CHECK(s.rows[0].text[0] == '\0');
}

static void texto_longo_nao_corta_caractere_pelo_meio() {
  Tracker t;
  char line[400] = "pc working abc | ";
  // 126 letras e um "é": o segundo byte do acento não cabe.
  for (int i = 0; i < 126; i++) std::strcat(line, "a");
  std::strcat(line, "\xC3\xA9 resto");
  t.handle(line, 0);
  Scene s;
  t.scene(1, &s);
  CHECK(std::strlen(s.rows[0].text) == 126);
  CHECK(s.rows[0].text[125] == 'a');
}

static void info_atualiza_sem_mudar_o_estado() {
  Tracker t;
  Scene s;
  t.handle("pc working abc | Lendo a.txt", 0);
  CHECK(t.handle("pc info abc c=80 u=1050", 5000));
  t.scene(6000, &s);
  CHECK(s.rows[0].state == State::Working);
  CHECK(s.rows[0].since == 6000);
  CHECK(s.rows[0].context == 80);
  CHECK(s.rows[0].cents == 1050);
  CHECK(std::strcmp(s.rows[0].text, "Lendo a.txt") == 0);
}

static void info_de_sessao_desconhecida_nao_cria_sessao() {
  Tracker t;
  CHECK(t.handle("pc info abc c=80", 0));
  CHECK(t.view(1).sessions == 0);
}

static void conta_subagentes() {
  Tracker t;
  Scene s;
  t.handle("pc working abc", 0);
  t.handle("pc info abc a=-1", 1);
  t.scene(2, &s);
  CHECK(s.rows[0].agents == 0);
  t.handle("pc info abc a=+1", 3);
  t.handle("pc info abc a=+1", 4);
  t.handle("pc info abc a=-1", 5);
  t.scene(6, &s);
  CHECK(s.rows[0].agents == 1);
  t.handle("pc thinking abc a=3", 7);
  t.scene(8, &s);
  CHECK(s.rows[0].agents == 3);
  t.handle("pc start abc", 9);
  t.scene(10, &s);
  CHECK(s.rows[0].agents == 0);
}

static void ignora_medida_invalida_e_chave_desconhecida() {
  Tracker t;
  Scene s;
  CHECK(t.handle("pc working abc c=250 u=x z=9 solto p=proj", 0));
  t.scene(1, &s);
  CHECK(s.rows[0].context == kUnknown);
  CHECK(s.rows[0].cents == 0);
  CHECK(std::strcmp(s.rows[0].project, "proj") == 0);
}

static void lista_em_ordem_estavel_e_aponta_a_mais_urgente() {
  Tracker t;
  Scene s;
  t.handle("pc working a", 0);
  t.handle("cloud thinking b", 10);
  t.handle("phone idle c", 20);
  t.scene(30, &s);
  CHECK(s.count == 3);
  CHECK(std::strcmp(s.rows[0].id, "a") == 0);
  CHECK(std::strcmp(s.rows[2].id, "c") == 0);
  CHECK(s.urgent == 0);

  t.handle("phone waiting c", 40);
  t.scene(50, &s);
  CHECK(std::strcmp(s.rows[0].id, "a") == 0);
  CHECK(s.urgent == 2);
}

static void sessao_parada_ha_muito_tempo_dorme_na_lista() {
  Tracker t;
  Scene s;
  t.handle("pc idle a", 0);
  t.scene(6 * kMinute, &s);
  CHECK(s.rows[0].state == State::Sleep);
}

static void reset_esquece_todas_as_sessoes() {
  Tracker t;
  t.handle("pc working a", 0);
  t.handle("cloud waiting b", 0);
  CHECK(t.handle("reset", 10));
  CHECK(t.view(20).sessions == 0);
  CHECK(t.view(20).state == State::Sleep);
}

static void reset_esquece_o_limite_de_uso() {
  Tracker t;
  Scene s;
  t.handle("pc working a l=40", 0);
  t.handle("reset", 10);
  t.scene(20, &s);
  CHECK(s.count == 0);
  CHECK(s.limit == kUnknown);
}

int main() {
  sem_sessoes_dorme();
  segue_o_ciclo_de_uma_sessao();
  since_conta_desde_a_troca_de_estado();
  comemoracao_acaba_e_depois_dorme();
  mostra_a_sessao_mais_urgente();
  mesmo_id_em_origens_diferentes_sao_sessoes_distintas();
  sessao_sem_eventos_expira();
  tabela_cheia_descarta_a_mais_antiga();
  recusa_linhas_invalidas();
  aceita_linha_sem_id_e_com_fim_de_linha();
  guarda_projeto_texto_e_medidas();
  guarda_o_tipo_de_trabalho();
  sessao_nova_ainda_nao_tem_medidas();
  texto_fica_ate_ser_trocado_ou_apagado();
  texto_longo_nao_corta_caractere_pelo_meio();
  info_atualiza_sem_mudar_o_estado();
  info_de_sessao_desconhecida_nao_cria_sessao();
  conta_subagentes();
  ignora_medida_invalida_e_chave_desconhecida();
  lista_em_ordem_estavel_e_aponta_a_mais_urgente();
  sessao_parada_ha_muito_tempo_dorme_na_lista();
  reset_esquece_todas_as_sessoes();
  reset_esquece_o_limite_de_uso();

  if (failures) {
    std::printf("%d falha(s)\n", failures);
    return EXIT_FAILURE;
  }
  std::printf("ok\n");
  return EXIT_SUCCESS;
}
