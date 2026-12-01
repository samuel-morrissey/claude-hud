// Gera uma folha com telas do painel de 320x172, em PPM, na saída padrão.
// Cada tela nasce dos mesmos eventos que a placa recebe.

#include <cstdio>
#include <vector>

#include "../src/tracker.h"
#include "../src/wide/render.h"

using namespace hud;

namespace {

struct Shot {
  wide::Page page;
  int8_t focus;
  bool offline;
  uint32_t later;  // ms entre o último evento e o quadro
  std::vector<const char*> events;
};

const std::vector<Shot> kShots = {
    {wide::Page::Focus, -1, false, 1500, {"pc info x l=41"}},
    {wide::Page::Focus, -1, false, 2300, {"pc thinking a1 p=claude-hud c=12 u=8 | Aumenta o painel para a tela nova"}},
    {wide::Page::Focus,
     -1,
     false,
     64000,
     {"cloud thinking b2 p=notas c=55 u=210 | Resume as notas de ontem",
      "phone idle c3 p=cardapio c=71 u=96",
      "pc working a1 p=claude-hud c=38 u=147 a=2 | Rodando pio run -t upload"}},
    {wide::Page::Focus,
     1,
     false,
     200,
     {"pc working a1 p=claude-hud c=38 u=147 | Editando render.cpp",
      "cloud waiting b2 p=notas c=88 u=1210 | Posso apagar a pasta out/ e tudo o que est\xC3\xA1 dentro dela? "
      "Isso n\xC3\xA3o tem volta.",
      "phone thinking c3 p=cardapio"}},
    {wide::Page::Focus, -1, false, 1500, {"cloud idle b2 p=notas", "pc done a1 p=claude-hud c=36 u=58 | Pronto. Tudo gravado na placa."}},
    {wide::Page::List,
     -1,
     false,
     125000,
     {"pc working a1 p=claude-hud c=38 u=147 l=63 | Editando render.cpp",
      "cloud waiting b2 p=notas c=88 | Posso apagar a pasta out/?",
      "phone thinking c3 p=cardapio c=71",
      "pc idle d4 p=site c=9",
      "cloud done e5 p=relay c=64 |"}},
    {wide::Page::Focus,
     -1,
     true,
     4000,
     {"pc working a1 p=claude-hud c=91 u=12345 a=1 | Buscando \"tracker\" em src/",
      "cloud thinking b2 p=notas",
      "phone thinking c3 p=cardapio",
      "pc idle d4 p=site",
      "cloud idle e5 p=relay",
      "pc idle f6"}},
    {wide::Page::Focus, -1, false, 30000, {"pc idle a1 p=claude-hud c=36 u=58"}},
};

}  // namespace

int main() {
  constexpr int kCols = 2;
  constexpr int kGap = 6;
  const int rows = (static_cast<int>(kShots.size()) + kCols - 1) / kCols;
  const int sheet_w = kCols * (wide::W + kGap) + kGap;
  const int sheet_h = rows * (wide::H + kGap) + kGap;
  std::vector<uint8_t> sheet(sheet_w * sheet_h * 3, 60);
  std::vector<uint16_t> fb(wide::W * wide::H);

  for (size_t i = 0; i < kShots.size(); i++) {
    const Shot& shot = kShots[i];
    Tracker tracker;
    uint32_t now = 1000;
    for (const char* event : shot.events) tracker.handle(event, now += 10);
    now += shot.later;

    Scene scene;
    tracker.scene(now, &scene);
    scene.offline = shot.offline;
    wide::render(scene, wide::Panel{shot.page, shot.focus}, fb.data());

    const int ox = kGap + static_cast<int>(i % kCols) * (wide::W + kGap);
    const int oy = kGap + static_cast<int>(i / kCols) * (wide::H + kGap);
    for (int y = 0; y < wide::H; y++) {
      for (int x = 0; x < wide::W; x++) {
        const uint16_t p = fb[y * wide::W + x];
        uint8_t* out = &sheet[((oy + y) * sheet_w + ox + x) * 3];
        out[0] = (p >> 11) << 3;
        out[1] = ((p >> 5) & 0x3F) << 2;
        out[2] = (p & 0x1F) << 3;
      }
    }
  }

  std::printf("P6\n%d %d\n255\n", sheet_w, sheet_h);
  std::fwrite(sheet.data(), 1, sheet.size(), stdout);
  return 0;
}
