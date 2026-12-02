// Painel de 320x172: sessão em destaque, lista, LED e botão.

#include "../screen.h"

#include <Preferences.h>

#include "config.h"
#include "lcd.h"
#include "render.h"

namespace screen {
namespace {

using hud::wide::H;
using hud::wide::W;

constexpr uint32_t kFrameMs = 50;
constexpr uint32_t kDebounceMs = 30;
constexpr uint32_t kHoldMs = 600;
constexpr uint32_t kFlipMs = 3000;
// Sem toques por este tempo, o destaque volta para a sessão mais urgente.
constexpr uint32_t kPinMs = 30 * 1000;

uint16_t fb[W * H];
hud::Scene scene;
uint32_t last_frame = 0;

hud::wide::Page page = hud::wide::Page::Dash;
// Sessão escolhida no botão; sem id, vale a mais urgente.
char pinned_id[12] = "";
hud::Source pinned_source = hud::Source::Pc;
uint32_t pinned_at = 0;

int8_t pinned_row() {
  if (!pinned_id[0]) return -1;
  for (int i = 0; i < scene.count; i++)
    if (scene.rows[i].source == pinned_source && strcmp(scene.rows[i].id, pinned_id) == 0) return static_cast<int8_t>(i);
  return -1;
}

// Um toque: destaca a sessão seguinte; depois da última, volta ao automático.
void click(uint32_t now) {
  const int next = pinned_row() + 1;
  if (next < scene.count) {
    strcpy(pinned_id, scene.rows[next].id);
    pinned_source = scene.rows[next].source;
    pinned_at = now;
  } else {
    pinned_id[0] = '\0';
  }
}

// Toque longo: troca de página.
void hold() { page = page == hud::wide::Page::Dash ? hud::wide::Page::Detail : hud::wide::Page::Dash; }

// A placa pode ficar com o cabo para qualquer lado: a escolha fica gravada.
bool flipped = false;

bool load_flipped() {
  Preferences prefs;
  if (!prefs.begin("hud-ui", true)) return false;
  const bool value = prefs.isKey("flip") && prefs.getBool("flip");
  prefs.end();
  return value;
}

// Toque de 3 segundos: vira a tela de cabeça para baixo.
void flip() {
  flipped = !flipped;
  lcd::flip(flipped);
  Preferences prefs;
  if (prefs.begin("hud-ui", false)) {
    prefs.putBool("flip", flipped);
    prefs.end();
  }
}

bool button_down = false;
bool button_flipped = false;
uint32_t button_changed = 0;

// O toque longo só vale ao soltar: até lá, ainda pode virar o de 3 segundos.
void read_button(uint32_t now) {
  const bool down = digitalRead(BUTTON_PIN) == LOW;
  if (down != button_down) {
    if (now - button_changed < kDebounceMs) return;
    const uint32_t held = now - button_changed;
    button_changed = now;
    button_down = down;
    if (!down && !button_flipped) {
      if (held >= kHoldMs) hold();
      else click(now);
    }
    button_flipped = false;
  } else if (down && !button_flipped && now - button_changed >= kFlipMs) {
    button_flipped = true;
    flip();
  }
}

hud::wide::Rgb led_now = {0, 0, 0};

void set_led(hud::wide::Rgb c) {
  if (c.r == led_now.r && c.g == led_now.g && c.b == led_now.b) return;
  led_now = c;
  rgbLedWriteOrdered(LED_PIN, LED_ORDER, c.r, c.g, c.b);
}

int light_now = -1;

void set_light(int level) {
  if (level == light_now) return;
  light_now = level;
  lcd::backlight(static_cast<uint8_t>(level));
}

// Passeio de demonstração: um roteiro de eventos, tocado em um controle de
// sessões à parte.
struct Cue {
  uint32_t at;
  const char* event;
};

const Cue kDemo[] = {
    {0, "pc start a1 p=claude-hud l=41 |"},
    {1500, "pc thinking a1 c=12 u=8 | Aumenta o painel para a tela nova"},
    // Uma cena para cada tipo de trabalho.
    {4500, "pc working a1 k=read | Lendo render.cpp"},
    {8000, "pc working a1 k=code c=18 u=21 | Editando render.cpp"},
    {11500, "pc working a1 k=run | Rodando make test"},
    {15000, "pc working a1 k=web | Pesquisando ST7789"},
    {18000, "pc working a1 k=agent a=3 c=24 u=40 | Agente: revisar o desenho"},
    {21500, "pc working a1 k=other a=0 | Consultando a agenda"},
    // E uma para cada origem.
    {24500, "pc thinking a1"},
    {25000, "cloud working b2 p=notas k=run c=55 u=210 | Rodando os testes"},
    {29000, "cloud thinking b2"},
    {29500, "phone working c3 p=cardapio k=code c=71 u=96 | Editando menu.json"},
    {33000, "phone thinking c3"},
    {33500, "pc working a1 k=run | Rodando make flash"},
    {35000, "pc waiting a1"},
    {40000, "pc working a1 c=31 u=47 l=44 | Rodando make flash"},
    {42000, "cloud waiting b2 c=86 | Posso apagar a pasta out/ e tudo o que est\xC3\xA1 dentro dela?"},
    {46000, "cloud done b2 c=88 u=260 |"},
    {47000, "phone done c3 |"},
    {48000, "pc done a1 c=36 u=58 | Pronto, gravado na placa."},
    {56000, "reset"},
};
constexpr size_t kDemoCues = sizeof(kDemo) / sizeof(kDemo[0]);
constexpr uint32_t kDemoMs = 60000;

bool demo_on = false;
uint32_t demo_start = 0;
size_t demo_next = 0;
hud::Tracker demo_tracker;

void play_demo(uint32_t now) {
  if (now - demo_start >= kDemoMs) {
    demo_start = now;
    demo_next = 0;
  }
  while (demo_next < kDemoCues && now - demo_start >= kDemo[demo_next].at) {
    demo_tracker.handle(kDemo[demo_next].event, now);
    demo_next++;
  }
}

}  // namespace

void begin() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  flipped = load_flipped();
  lcd::begin(flipped);
  set_led({0, 0, 0});
}

void update(hud::Tracker& tracker, uint32_t now, bool offline) {
  read_button(now);
  if (now - last_frame < kFrameMs) return;
  last_frame = now;

  if (demo_on) {
    play_demo(now);
    demo_tracker.scene(now, &scene);
  } else {
    tracker.scene(now, &scene);
  }
  scene.offline = offline;

  if (pinned_id[0] && (now - pinned_at > kPinMs || pinned_row() < 0)) pinned_id[0] = '\0';

  hud::wide::render(scene, hud::wide::Panel{page, pinned_row()}, fb);
  lcd::push(fb);
  // A luz só acende com o primeiro quadro já na tela.
  set_light(hud::wide::resting(scene) ? LCD_DIM : LCD_BRIGHT);
  set_led(hud::wide::led(scene));
}

void set_demo(bool on, uint32_t now) {
  demo_on = on;
  demo_start = now;
  demo_next = 0;
  demo_tracker.handle("reset", now);
}

bool demo() { return demo_on; }

// Um quadro tem muita cor repetida: cada trecho sai como a cor e quantos
// pixels seguidos ela ocupa, em hexadecimal.
void shot(Print& out) {
  out.printf("SHOT %d %d rle\n", W, H);
  for (int y = 0; y < H; y++) {
    const uint16_t* row = fb + y * W;
    for (int x = 0; x < W;) {
      int run = 1;
      while (x + run < W && row[x + run] == row[x] && run < 255) run++;
      out.printf("%04x%02x", row[x], run);
      x += run;
    }
    out.println();
    out.flush();
  }
  out.println("END");
}

bool command(const char* text, uint32_t now) {
  if (strcmp(text, "click") == 0) click(now);
  else if (strcmp(text, "hold") == 0) hold();
  else if (strcmp(text, "flip") == 0) flip();
  else return false;
  return true;
}

}  // namespace screen
