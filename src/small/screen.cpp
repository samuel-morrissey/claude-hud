// Visor de 96x54: o boneco da sessão mais urgente.

#include "../screen.h"

#include "lcd.h"
#include "render.h"

namespace screen {
namespace {

constexpr uint32_t kFrameMs = 40;
constexpr uint32_t kDemoStepMs = 4000;

uint16_t fb[hud::W * hud::H];

bool demo_on = false;
uint32_t demo_start = 0;
uint32_t last_frame = 0;

hud::View demo_view(uint32_t now) {
  static const hud::State states[] = {hud::State::Sleep,   hud::State::Idle,    hud::State::Thinking,
                                      hud::State::Working, hud::State::Waiting, hud::State::Done};
  static const hud::Source sources[] = {hud::Source::Pc, hud::Source::Cloud, hud::Source::Phone};
  const uint32_t elapsed = now - demo_start;
  const uint32_t step = elapsed / kDemoStepMs;
  return hud::View{states[step % 6], sources[(step / 6) % 3], static_cast<uint8_t>(1 + (step / 6) % 3), now,
                   elapsed % kDemoStepMs, false};
}

}  // namespace

void begin() { lcd::begin(); }

void update(hud::Tracker& tracker, uint32_t now, bool offline) {
  if (now - last_frame < kFrameMs) return;
  last_frame = now;
  hud::View view = demo_on ? demo_view(now) : tracker.view(now);
  view.offline = offline;
  hud::render(view, fb);
  lcd::push(fb);
}

void set_demo(bool on, uint32_t now) {
  demo_on = on;
  demo_start = now;
}

bool demo() { return demo_on; }

void shot(Print& out) {
  out.printf("SHOT %d %d\n", hud::W, hud::H);
  for (int y = 0; y < hud::H; y++) {
    for (int x = 0; x < hud::W; x++) out.printf("%04x", fb[y * hud::W + x]);
    out.println();
  }
  out.println("END");
}

bool command(const char*, uint32_t) { return false; }

}  // namespace screen
