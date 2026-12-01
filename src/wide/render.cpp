#include "render.h"

#include <stdio.h>
#include <string.h>

#include "font.h"

namespace hud {
namespace wide {
namespace {

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

constexpr uint16_t kBlack = 0x0000;
constexpr uint16_t kOrange = rgb(217, 119, 87);
constexpr uint16_t kOrangeDim = rgb(120, 62, 44);
constexpr uint16_t kWhite = rgb(240, 236, 228);
constexpr uint16_t kGray = rgb(130, 126, 120);
constexpr uint16_t kDark = rgb(52, 50, 48);
constexpr uint16_t kYellow = rgb(255, 208, 64);
constexpr uint16_t kGreen = rgb(110, 200, 120);
constexpr uint16_t kBlue = rgb(110, 170, 240);
constexpr uint16_t kRed = rgb(230, 80, 70);
constexpr uint16_t kAmber = rgb(255, 170, 40);
constexpr uint16_t kLid = rgb(70, 74, 82);
constexpr uint16_t kPaper = rgb(232, 228, 216);
constexpr uint16_t kInk = rgb(90, 84, 70);
constexpr uint16_t kBrown = rgb(150, 100, 60);
constexpr uint16_t kDeepBlue = rgb(36, 80, 150);

using font::Font;
using font::kBig;
using font::kSmall;

uint16_t* fb = nullptr;

// ---- Formas ----

void px(int x, int y, uint16_t c) {
  if (x >= 0 && x < W && y >= 0 && y < H) fb[y * W + x] = c;
}

void rect(int x, int y, int w, int h, uint16_t c) {
  if (x < 0) w += x, x = 0;
  if (y < 0) h += y, y = 0;
  if (x + w > W) w = W - x;
  if (y + h > H) h = H - y;
  for (int j = 0; j < h; j++) {
    uint16_t* row = fb + (y + j) * W + x;
    for (int i = 0; i < w; i++) row[i] = c;
  }
}

void frame(int x, int y, int w, int h, int t, uint16_t c) {
  rect(x, y, w, t, c);
  rect(x, y + h - t, w, t, c);
  rect(x, y, t, h, c);
  rect(x + w - t, y, t, h, c);
}

void disc(int cx, int cy, int r, uint16_t c) {
  for (int j = -r; j <= r; j++)
    for (int i = -r; i <= r; i++)
      if (i * i + j * j <= r * r + r / 2) px(cx + i, cy + j, c);
}

// Mistura c sobre o que já está na tela; a vai de 0 (nada) a 15 (tudo).
void blend(int x, int y, uint16_t c, int a) {
  if (a <= 0 || x < 0 || x >= W || y < 0 || y >= H) return;
  uint16_t& d = fb[y * W + x];
  if (a >= 15) {
    d = c;
    return;
  }
  const int r = ((c >> 11) * a + (d >> 11) * (15 - a)) / 15;
  const int g = (((c >> 5) & 0x3F) * a + ((d >> 5) & 0x3F) * (15 - a)) / 15;
  const int b = ((c & 0x1F) * a + (d & 0x1F) * (15 - a)) / 15;
  d = static_cast<uint16_t>(r << 11 | g << 5 | b);
}

uint32_t hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

// ---- Texto ----

bool continues(uint8_t byte) { return (byte & 0xC0) == 0x80; }

// Lê um caractere UTF-8 de *p e avança. Sequência quebrada vira "?".
uint32_t next_char(const char** p) {
  const uint8_t* s = reinterpret_cast<const uint8_t*>(*p);
  uint32_t c = *s++;
  if (c < 0x80) {
  } else if (c >= 0xC0 && c < 0xE0 && continues(s[0])) {
    c = (c & 0x1F) << 6 | (s[0] & 0x3F);
    s += 1;
  } else if (c >= 0xE0 && c < 0xF0 && continues(s[0]) && continues(s[1])) {
    c = (c & 0x0F) << 12 | (s[0] & 0x3F) << 6 | (s[1] & 0x3F);
    s += 2;
  } else if (c >= 0xF0 && continues(s[0]) && continues(s[1]) && continues(s[2])) {
    c = 0xFFFD;
    s += 3;
  } else {
    c = '?';
  }
  *p = reinterpret_cast<const char*>(s);
  return c;
}

constexpr uint16_t kEllipsis = 0x2026;

// Converte s em caracteres. Devolve quantos couberam em out.
int decode(const char* s, uint16_t* out, int max) {
  int n = 0;
  while (*s && n < max) out[n++] = static_cast<uint16_t>(next_char(&s));
  return n;
}

int cell(uint16_t c) {
  if (c >= 0x20 && c < 0x7F) return c - 0x20;
  if (c >= 0xA0 && c < 0x100) return font::kLatin1 + c - 0xA0;
  for (unsigned i = 0; i < sizeof(font::kExtras) / sizeof(font::kExtras[0]); i++)
    if (font::kExtras[i] == c) return font::kExtra + static_cast<int>(i);
  // Aspas curvas têm equivalente simples; o resto não tem letra aqui.
  if (c == 0x2018 || c == 0x2019) return '\'' - 0x20;
  if (c == 0x201C || c == 0x201D) return '"' - 0x20;
  return '?' - 0x20;
}

void glyph(int x, int y, uint16_t c, const Font& f, uint16_t color) {
  const int stride = (f.width + 1) / 2;
  const uint8_t* rows = f.cells + cell(c) * stride * f.height;
  for (int j = 0; j < f.height; j++) {
    for (int i = 0; i < f.width; i++) {
      const uint8_t pair = rows[j * stride + i / 2];
      blend(x + i, y + j, color, i % 2 ? pair & 0x0F : pair >> 4);
    }
  }
}

void chars(int x, int y, const uint16_t* text, int n, const Font& f, uint16_t color) {
  for (int i = 0; i < n; i++) glyph(x + i * f.width, y, text[i], f, color);
}

constexpr int kMaxChars = 128;

// Escreve s em uma linha de até cols caracteres; o que sobra vira reticências.
// Devolve a largura escrita, em pixels.
int label(int x, int y, const char* s, int cols, const Font& f, uint16_t color) {
  uint16_t text[kMaxChars];
  int n = decode(s, text, kMaxChars);
  if (cols > kMaxChars) cols = kMaxChars;
  if (n > cols) {
    n = cols;
    if (n > 0) text[n - 1] = kEllipsis;
  }
  chars(x, y, text, n, f, color);
  return n * f.width;
}

// Igual a label, mas termina em right.
void label_right(int right, int y, const char* s, const Font& f, uint16_t color) {
  uint16_t text[kMaxChars];
  const int n = decode(s, text, kMaxChars);
  chars(right - n * f.width, y, text, n, f, color);
}

void label_center(int cx, int y, const char* s, const Font& f, uint16_t color) {
  uint16_t text[kMaxChars];
  const int n = decode(s, text, kMaxChars);
  chars(cx - n * f.width / 2, y, text, n, f, color);
}

// Escreve s quebrando nas palavras, em até lines linhas de cols caracteres.
void paragraph(int x, int y, const char* s, int cols, int lines, const Font& f, uint16_t color) {
  uint16_t text[kMaxChars];
  const int n = decode(s, text, kMaxChars);
  int start = 0;
  for (int line = 0; line < lines && start < n; line++) {
    int end = start + cols;
    if (end >= n) {
      end = n;
    } else if (line == lines - 1) {
      text[end - 1] = kEllipsis;
    } else {
      // Volta até o último espaço, se houver um na linha.
      int space = end;
      while (space > start && text[space] != ' ') space--;
      if (space > start) end = space;
    }
    chars(x, y + line * (f.height + 2), text + start, end - start, f, color);
    start = end;
    while (start < n && text[start] == ' ') start++;
  }
}

void age(uint32_t ms, char* out, size_t size) {
  const uint32_t seconds = ms / 1000;
  if (seconds < 60) snprintf(out, size, "%us", static_cast<unsigned>(seconds));
  else if (seconds < 3600) snprintf(out, size, "%umin", static_cast<unsigned>(seconds / 60));
  else snprintf(out, size, "%uh%02u", static_cast<unsigned>(seconds / 3600), static_cast<unsigned>(seconds / 60 % 60));
}

// ---- Estados ----

const char* title(State s) {
  switch (s) {
    case State::Sleep:
      return "Dormindo";
    case State::Idle:
      return "Parado";
    case State::Thinking:
      return "Pensando";
    case State::Working:
      return "Trabalhando";
    case State::Waiting:
      return "Esperando voc\xC3\xAA";
    case State::Done:
      return "Terminou";
  }
  return "";
}

uint16_t tint(State s) {
  switch (s) {
    case State::Sleep:
      return kGray;
    case State::Idle:
      return kWhite;
    case State::Thinking:
      return kBlue;
    case State::Working:
      return kOrange;
    case State::Waiting:
      return kYellow;
    case State::Done:
      return kGreen;
  }
  return kWhite;
}

uint16_t meter_tint(int percent) { return percent >= 85 ? kRed : percent >= 60 ? kYellow : kGreen; }

void meter(int x, int y, int w, int h, int percent) {
  rect(x, y, w, h, kDark);
  rect(x, y, w * percent / 100, h, meter_tint(percent));
}

// ---- Boneco ----

enum class Eyes { Open, Closed, Happy };

struct Pose {
  int dx = 0;
  int dy = 0;
  Eyes eyes = Eyes::Open;
  int eyeDx = 0;
  int eyeDy = 0;
  int armLeft = 3;   // linha da grade em que o braço fica: 1 é erguido
  int armRight = 3;
  int legPhase = 0;  // 0 parado, 1 e 2 alternam os pares de pernas
  uint16_t body = kOrange;
};

// Boneco em uma grade de 14x9 quadrados de lado s, com o canto superior
// esquerdo em (x0, y0).
void mascot(int x0, int y0, int s, const Pose& p) {
  x0 += p.dx;
  y0 += p.dy;

  rect(x0 + 2 * s, y0, 10 * s, 7 * s, p.body);
  rect(x0, y0 + p.armLeft * s, 2 * s, 2 * s, p.body);
  rect(x0 + 12 * s, y0 + p.armRight * s, 2 * s, 2 * s, p.body);

  const int legCols[4] = {2, 4, 9, 11};
  for (int i = 0; i < 4; i++) {
    const bool lifted = p.legPhase != 0 && ((i % 2 == 0) == (p.legPhase == 1));
    rect(x0 + legCols[i] * s, y0 + 7 * s, s, lifted ? s : 2 * s, p.body);
  }

  const int eyeCols[2] = {4, 9};
  for (int col : eyeCols) {
    const int ex = x0 + col * s + p.eyeDx;
    const int ey = y0 + 2 * s + p.eyeDy;
    switch (p.eyes) {
      case Eyes::Open:
        rect(ex, ey, s, 2 * s, kBlack);
        break;
      case Eyes::Closed:
        rect(ex - s / 3, ey + s + s / 3, s + 2 * (s / 3), s / 2 + 1, kBlack);
        break;
      case Eyes::Happy: {
        // Um "^": cinco degraus que sobem e descem.
        const int step = s < 4 ? 1 : 2;
        for (int i = 0; i < 5; i++) {
          const int rise = i <= 2 ? i : 4 - i;
          rect(ex - step + i * step, ey + (4 - rise) * step, step, 2 * step, kBlack);
        }
        break;
      }
    }
  }
}

// ---- Palco ----
//
// O boneco e os objetos da cena, em uma área de kStageW x kStageH. As
// coordenadas das cenas partem do canto do palco.

constexpr int kStageW = 120;
constexpr int kStageH = 98;
// Lado de um quadrado do boneco, e onde ele pisa.
constexpr int S = 5;
constexpr int kFloor = 96;
constexpr int kFeet = kFloor - 9 * S;

int sx = 0;
int sy = 0;

void box(int x, int y, int w, int h, uint16_t c) { rect(sx + x, sy + y, w, h, c); }
void ring(int x, int y, int w, int h, int t, uint16_t c) { frame(sx + x, sy + y, w, h, t, c); }
void dot(int cx, int cy, int r, uint16_t c) { disc(sx + cx, sy + cy, r, c); }
void actor(int x, const Pose& p, int s = S) { mascot(sx + x, sy + kFloor - 9 * s, s, p); }

// Folha de papel com linhas escritas.
void sheet(int x, int y, int w, int h, uint16_t paper) {
  box(x, y, w, h, paper);
  for (int i = 0; y + 5 + i * 6 < y + h - 3; i++) box(x + 3, y + 5 + i * 6, (w - 6) * (5 + (i * 7) % 4) / 8, 2, kInk);
}

void letterZ(int x, int y, int n, uint16_t c) {
  box(x, y, n, 2, c);
  box(x, y + n - 2, n, 2, c);
  for (int i = 0; i < n; i++) box(x + n - 2 - i, y + i, 2, 1, c);
}

// Escrevendo código: atrás de um notebook, com os braços nas teclas e
// pedaços de código subindo da tela.
void scene_code(uint32_t now) {
  Pose p;
  p.eyeDy = 3;
  const int tap = static_cast<int>((now / 140) % 4);
  p.armLeft = tap == 0 ? 4 : 3;
  p.armRight = tap == 2 ? 4 : 3;
  actor(25, p);

  static const char kBits[] = "{}<>/;=()";
  for (uint32_t i = 0; i < 4; i++) {
    const uint32_t t = now + i * 450;
    const uint32_t cycle = t / 1800;
    const int rise = static_cast<int>(t % 1800) * 44 / 1800;
    const uint32_t h = hash(cycle * 4 + i);
    const uint16_t c = rise < 16 ? kGreen : rise < 32 ? kGray : kDark;
    glyph(sx + 30 + static_cast<int>(h % 56), sy + 34 - rise, static_cast<uint16_t>(kBits[(h >> 8) % 9]), kSmall, c);
  }

  // A tampa, vista por trás, e a base sobre o chão.
  box(36, 68, 48, 28, kLid);
  box(36, 68, 48, 2, kGray);
  box(57, 79, 6, 6, kOrange);
  box(30, 94, 60, 3, kGray);
}

// Esperando um comando terminar: confere uma folha enquanto o terminal roda.
void scene_run(uint32_t now) {
  const int t = static_cast<int>(now % 2600);
  Pose p;
  p.armRight = 2;
  p.eyeDx = 3;
  p.eyeDy = t * 5 / 2600 - 2;
  actor(6, p);

  // Terminal: o comando e os pontinhos de quem espera.
  box(72, 6, 44, 26, kDark);
  ring(72, 6, 44, 26, 1, kGray);
  glyph(sx + 76, sy + 11, '$', kSmall, kGreen);
  const int dots = static_cast<int>((now / 300) % 4);
  for (int i = 0; i < dots; i++) box(87 + i * 7, 21, 3, 3, kWhite);
  if ((now / 300) % 2 == 0) box(87 + dots * 7, 16, 5, 9, kGreen);

  // Folhas na mão; de tempos em tempos a de cima sobe para a de baixo aparecer.
  sheet(80, 46, 30, 40, kGray);
  sheet(76, t < 300 ? 44 : 50, 30, 40, kPaper);
}

// Lendo e buscando: uma lupa passeia pelas linhas de um documento.
void scene_read(uint32_t now) {
  const int line = static_cast<int>((now / 900) % 5);
  const int sweep = static_cast<int>(now % 900) * 14 / 900;
  Pose p;
  p.armRight = 2;
  p.eyeDx = 3;
  p.eyeDy = line - 2;
  actor(6, p);

  sheet(82, 34, 34, 56, kPaper);
  const int cx = 90 + sweep;
  const int cy = 42 + line * 9;
  for (int i = 0; i < 12; i++) box(cx - 8 - i, cy + 6 + i, 3, 2, kBrown);
  dot(cx, cy, 9, kBlue);
  dot(cx, cy, 6, kWhite);
  box(cx - 4, cy - 1, 8, 3, kInk);
}

// Na internet: um globo girando.
void scene_web(uint32_t now) {
  Pose p;
  p.eyeDx = 3;
  p.armRight = (now / 500) % 2 ? 2 : 3;
  actor(6, p);

  constexpr int cx = 97, cy = 58, r = 19;
  dot(cx, cy, r, kDeepBlue);
  for (int i = 0; i < 3; i++) {
    const int off = static_cast<int>((now / 70 + i * 13) % (2 * r)) - r;
    int half = 0;
    while ((half + 1) * (half + 1) + off * off <= r * r) half++;
    box(cx + off, cy - half, 1, 2 * half + 1, kBlue);
  }
  box(cx - r, cy, 2 * r + 1, 1, kBlue);
  box(cx - 16, cy - 10, 33, 1, kBlue);
  box(cx - 16, cy + 10, 33, 1, kBlue);
}

// Com subagentes: dois bonequinhos correm enquanto o grande aponta.
void scene_agent(uint32_t now, int agents) {
  Pose p;
  p.armRight = 1;
  p.eyeDx = 3;
  actor(6, p);

  for (int i = 0; i < 2; i++) {
    Pose mini;
    mini.body = i ? kBlue : kGreen;
    const int step = static_cast<int>((now / 120 + i) % 2);
    mini.legPhase = step + 1;
    mini.dy = -step;
    mini.dx = static_cast<int>((now / 90 + i * 9) % 8) - 4;
    if (i) box(80, 60, 38, 1, kDark);
    mascot(sx + 86 - i * 2, sy + (i ? 60 : kFloor) - 18, 2, mini);
  }
  if (agents > 2) {
    char text[16];
    snprintf(text, sizeof(text), "\xC3\x97%d", agents);
    label(sx + 92, sy + 18, text, 4, kSmall, kBlue);
  }
}

// Outras ferramentas: engrenagens girando.
void gear(int cx, int cy, int r, bool turned, uint16_t c) {
  const int t = r / 3 + 1;
  if (turned) {
    const int d = r * 3 / 4;
    for (int i = -1; i <= 1; i += 2)
      for (int j = -1; j <= 1; j += 2) box(cx + i * d - t, cy + j * d - t, 2 * t, 2 * t, c);
  } else {
    box(cx - t, cy - r - t, 2 * t, 2 * (r + t), c);
    box(cx - r - t, cy - t, 2 * (r + t), 2 * t, c);
  }
  dot(cx, cy, r, c);
  dot(cx, cy, r / 3, kBlack);
}

void scene_other(uint32_t now) {
  const bool turned = (now / 220) % 2;
  Pose p;
  p.armRight = turned ? 2 : 3;
  p.eyeDx = 3;
  actor(6, p);
  gear(96, 52, 13, turned, kGray);
  gear(108, 80, 7, !turned, kWhite);
}

// Na nuvem: mexendo em um rack de servidores, com as luzes piscando.
void scene_rack(uint32_t now) {
  const bool reach = (now / 400) % 2;
  Pose p;
  p.eyeDx = 3;
  p.armRight = reach ? 2 : 3;
  actor(4, p);

  // A nuvem, por cima do rack.
  dot(90, 14, 5, kBlue);
  dot(98, 10, 7, kBlue);
  dot(107, 14, 5, kBlue);
  box(90, 14, 18, 6, kBlue);

  box(82, 26, 36, 70, kLid);
  box(84, 28, 32, 66, kBlack);
  for (int unit = 0; unit < 6; unit++) {
    const int y = 30 + unit * 11;
    box(86, y, 28, 9, kDark);
    for (int led = 0; led < 2; led++) {
      const uint32_t h = hash(static_cast<uint32_t>(unit * 2 + led) * 977 + now / (led ? 230 : 410));
      const uint16_t c = h % 5 == 0 ? kDark : led ? kYellow : kGreen;
      box(88 + led * 5, y + 3, 3, 3, c);
    }
    for (int vent = 0; vent < 3; vent++) box(101 + vent * 4, y + 2, 2, 5, kBlack);
  }
  // O cabo, da mão até o rack.
  const int hand = kFeet + p.armRight * S + 4;
  box(74, hand, 6, 2, kBlue);
  box(78, hand, 2, 70 - hand, kBlue);
  box(78, 68, 6, 2, kBlue);
}

// No celular: uma conversa aparece na tela.
void scene_phone(uint32_t now) {
  Pose p;
  p.eyeDx = 3;
  p.armRight = (now / 300) % 2 ? 2 : 3;
  actor(6, p);

  box(84, 34, 30, 54, kWhite);
  box(86, 38, 26, 44, kBlack);
  box(95, 84, 8, 2, kGray);
  const int shown = static_cast<int>((now / 600) % 5);
  for (int i = 0; i < shown && i < 4; i++) {
    const bool mine = i % 2;
    box(mine ? 96 : 88, 41 + i * 10, 14, 7, mine ? kGreen : kGray);
  }
}

// Pensando: um balão de pensamento com os três pontinhos.
void scene_thinking(uint32_t now) {
  Pose p;
  const int look = static_cast<int>((now / 700) % 4);
  p.eyeDx = look == 1 ? 3 : look == 3 ? -3 : 0;
  p.eyeDy = -3;
  actor(18, p);

  dot(84, 42, 2, kWhite);
  dot(91, 34, 3, kWhite);
  box(68, 6, 48, 22, kWhite);
  box(66, 8, 52, 18, kWhite);
  const int lit = static_cast<int>((now / 350) % 4);
  for (int i = 0; i < 3; i++) dot(80 + i * 12, i == lit ? 15 : 17, 3, i == lit ? kBlack : kGray);
}

// Esperando você: pula, acena e mostra uma exclamação.
void scene_waiting(uint32_t now) {
  Pose p;
  const int t = static_cast<int>(now % 800);
  p.dy = -(18 * 4 * t * (800 - t)) / (800 * 800);
  p.armRight = (now / 200) % 2 ? 3 : 1;
  actor(18, p);
  if ((now / 400) % 2 == 0) {
    box(102, 6, 8, 24, kYellow);
    box(102, 34, 8, 8, kYellow);
  }
}

// Terminou: festa por alguns segundos, depois um sinal de feito.
void scene_done(uint32_t now, uint32_t since) {
  Pose p;
  p.eyes = Eyes::Happy;
  const bool party = since < 4000;
  if (party) {
    p.armLeft = p.armRight = 1;
    p.dy = -static_cast<int>((now / 150) % 2) * 4;
  }
  actor(18, p);

  // Um "feito": a perna curta desce, a comprida sobe.
  for (int i = 0; i < 6; i++) box(92 + i, 20 + i, 3, 4, kGreen);
  for (int i = 0; i < 12; i++) box(98 + i, 24 - i, 3, 4, kGreen);

  if (party) {
    const uint16_t palette[4] = {kYellow, kGreen, kBlue, kWhite};
    for (uint32_t i = 0; i < 16; i++) {
      const uint32_t h = hash(i + 1);
      const uint32_t speed = 12 + (h >> 8) % 10;  // ms por pixel
      const int y = static_cast<int>((since / speed + (h >> 16)) % (kStageH - 4));
      box(static_cast<int>(h % (kStageW - 4)), y, 4, 4, palette[i % 4]);
    }
  }
}

// Parado: uma caneca de café fumegando ao lado.
void scene_idle(uint32_t now) {
  Pose p;
  p.dy = static_cast<int>((now / 1200) % 2) * 2;
  if (now % 4000 < 160) p.eyes = Eyes::Closed;
  actor(14, p);

  box(96, 80, 14, 16, kWhite);
  ring(108, 83, 8, 9, 2, kWhite);
  box(98, 82, 10, 2, kBrown);
  for (int i = 0; i < 2; i++) {
    for (int k = 0; k < 5; k++) {
      const int wave = static_cast<int>((now / 220 + k + i * 2) % 4);
      box(99 + i * 6 + (wave == 1 ? 1 : wave == 3 ? -1 : 0), 74 - k * 4, 2, 3, k < 3 ? kGray : kDark);
    }
  }
}

void scene_sleep(uint32_t now) {
  Pose p;
  p.body = kOrangeDim;
  p.eyes = Eyes::Closed;
  p.dy = static_cast<int>((now / 1500) % 2) * 2;
  actor(18, p);
  const int step = static_cast<int>((now / 600) % 4);
  if (step >= 1) letterZ(84, 40, 6, kGray);
  if (step >= 2) letterZ(94, 28, 8, kGray);
  if (step >= 3) letterZ(106, 14, 10, kWhite);
}

// Desenha a cena de uma sessão com o canto do palco em (x, y).
void stage(int x, int y, State state, Source source, Kind kind, int agents, uint32_t now, uint32_t since) {
  sx = x;
  sy = y;
  box(4, kFloor, kStageW - 8, 1, kDark);
  switch (state) {
    case State::Sleep:
      scene_sleep(now);
      break;
    case State::Idle:
      scene_idle(now);
      break;
    case State::Thinking:
      scene_thinking(now);
      break;
    case State::Waiting:
      scene_waiting(now);
      break;
    case State::Done:
      scene_done(now, since);
      break;
    case State::Working:
      // De onde a sessão roda diz mais do que a ferramenta da vez.
      if (source == Source::Cloud) scene_rack(now);
      else if (source == Source::Phone) scene_phone(now);
      else if (kind == Kind::Code) scene_code(now);
      else if (kind == Kind::Run) scene_run(now);
      else if (kind == Kind::Read) scene_read(now);
      else if (kind == Kind::Web) scene_web(now);
      else if (kind == Kind::Agent) scene_agent(now, agents);
      else scene_other(now);
      break;
  }
}

void stage(int x, int y, const Row& row, uint32_t now) {
  stage(x, y, row.state, row.source, row.kind, row.agents, now, row.since);
}

// ---- Ícones ----

void icon_source(int x, int y, Source source) {
  switch (source) {
    case Source::Pc:
      frame(x, y + 1, 14, 9, 1, kWhite);
      rect(x + 6, y + 10, 2, 2, kWhite);
      rect(x + 3, y + 12, 8, 1, kWhite);
      break;
    case Source::Cloud:
      disc(x + 4, y + 8, 3, kBlue);
      disc(x + 8, y + 5, 4, kBlue);
      disc(x + 11, y + 8, 3, kBlue);
      rect(x + 4, y + 8, 8, 4, kBlue);
      break;
    case Source::Phone:
      frame(x + 3, y, 8, 13, 1, kGreen);
      rect(x + 6, y + 10, 2, 1, kGreen);
      break;
  }
}

// Barrinhas de sinal riscadas.
void icon_offline(int x, int y) {
  for (int i = 0; i < 4; i++) rect(x + i * 5, y + 9 - i * 3, 3, 3 + i * 3, kGray);
  for (int i = 0; i < 14; i++) rect(x + 1 + i, y + i, 3, 1, kRed);
}

void limit_meter(int x, int y, int w, int limit) {
  char text[8];
  snprintf(text, sizeof(text), "%d%%", limit);
  label(x, y, "limite de 5h", 12, kSmall, kGray);
  label_right(x + w, y, text, kSmall, kWhite);
  meter(x, y + 19, w, 6, limit);
}

// ---- Painel geral ----
//
// O boneco da sessão em destaque à esquerda e todas as sessões à direita, com
// as que esperam por você no topo e em amarelo.

constexpr int kListX = 124;

// Uma sessão na lista. Com tall, ganha uma segunda linha para o texto.
void session_row(int y, int h, bool tall, const Row& row, bool focused, uint32_t now) {
  const bool waiting = row.state == State::Waiting;
  uint16_t name = kWhite, detail = kGray;
  if (waiting) {
    rect(kListX, y, W - kListX, h - 2, (now / 400) % 2 ? kAmber : kYellow);
    name = kBlack;
    detail = kInk;
    rect(kListX + 7, y + 3, 3, 8, kBlack);
    rect(kListX + 7, y + 13, 3, 3, kBlack);
  } else {
    disc(kListX + 8, y + 9, 4, tint(row.state));
  }
  if (focused) rect(kListX - 3, y, 3, h - 2, kOrange);

  const int x = kListX + 18;
  const int right = W - 5;
  // Na linha baixa o nome sobe, para a barra de contexto caber embaixo dele.
  const int top = y + (tall ? 3 : 1);
  char time[12];
  age(row.since, time, sizeof(time));
  label_right(right, top, time, kSmall, detail);
  const int cols = (right - x) / kSmall.width - 6;
  const int used = label(x, top, row.project[0] ? row.project : row.id, cols, kSmall, name);
  if (row.agents > 0) {
    char text[16];
    snprintf(text, sizeof(text), "+%d", row.agents);
    if (used / kSmall.width + 4 <= cols) label(x + used + 5, top, text, 3, kSmall, waiting ? kInk : kBlue);
  }

  if (tall) label(x, y + 20, row.text[0] ? row.text : title(row.state), (right - x) / kSmall.width, kSmall, detail);

  if (row.context != kUnknown) {
    const int w = right - x;
    if (!waiting) rect(x, y + h - 4, w, 2, kDark);
    rect(x, y + h - 4, w * row.context / 100, 2, waiting ? kBlack : meter_tint(row.context));
  }
}

void page_dash(const Scene& s, int focus) {
  rect(kListX - 4, 4, 1, H - 8, kDark);

  if (s.count == 0) {
    stage(0, 0, State::Sleep, Source::Pc, Kind::Other, 0, s.now, 0);
    label(4, 102, title(State::Sleep), 16, kSmall, tint(State::Sleep));
    label_center((kListX + W) / 2, 50, "Nenhuma sess\xC3\xA3o", kSmall, kGray);
    label_center((kListX + W) / 2, 68, "aberta", kSmall, kGray);
    if (s.limit != kUnknown) limit_meter(kListX + 8, 134, W - kListX - 14, s.limit);
    return;
  }

  // À esquerda, a sessão em destaque.
  const Row& row = s.rows[focus];
  stage(0, 0, row, s.now);
  label(4, 102, title(row.state), 16, kSmall, tint(row.state));
  paragraph(4, 119, row.text, 16, 2, kSmall, kGray);
  char text[24];
  int x = 4;
  if (row.context != kUnknown) {
    snprintf(text, sizeof(text), "%d%%", row.context);
    x += label(x, 155, text, 4, kSmall, meter_tint(row.context)) + 7;
  }
  if (row.cents > 0) {
    snprintf(text, sizeof(text), "$%u.%02u", static_cast<unsigned>(row.cents / 100), static_cast<unsigned>(row.cents % 100));
    label(x, 155, text, 9, kSmall, kGray);
  }

  // À direita, todas: primeiro as que esperam por você, depois as outras, na
  // ordem de sempre.
  const bool tall = s.count <= 4;
  const int h = tall ? 42 : 21;
  int line = 0;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < s.count; i++) {
      if ((s.rows[i].state == State::Waiting) != (pass == 0)) continue;
      session_row(2 + line * h, h, tall, s.rows[i], i == focus, s.now);
      line++;
    }
  }
  if (s.limit != kUnknown && 2 + line * h <= 132) limit_meter(kListX + 18, 138, W - 5 - kListX - 18, s.limit);
}

// ---- Detalhe ----
//
// Uma sessão por inteiro: o texto completo e todas as medidas.

void page_detail(const Scene& s, int focus) {
  constexpr int kTextX = 128;
  constexpr int kTextCols = (W - 8 - kTextX) / kSmall.width;

  if (s.count == 0) {
    stage(4, 0, State::Sleep, Source::Pc, Kind::Other, 0, s.now, 0);
    label(kTextX, 40, title(State::Sleep), 15, kBig, tint(State::Sleep));
    label(kTextX, 72, "Nenhuma sess\xC3\xA3o aberta", kTextCols, kSmall, kGray);
    if (s.limit != kUnknown) limit_meter(8, 136, W - 16, s.limit);
    return;
  }

  const Row& row = s.rows[focus];
  stage(4, 0, row, s.now);

  label(kTextX, 6, title(row.state), 15, kBig, tint(row.state));

  char time[12];
  age(row.since, time, sizeof(time));
  label_right(W - 8, 38, time, kSmall, kGray);
  icon_source(kTextX, 39, row.source);
  label(kTextX + 20, 38, row.project[0] ? row.project : row.id, 19, kSmall, kWhite);

  paragraph(kTextX, 58, row.text, kTextCols, 2, kSmall, row.state == State::Waiting ? kYellow : kGray);

  constexpr int kMeterY = 104;
  int x = 8;
  char text[24];
  if (row.context != kUnknown) {
    x += label(x, kMeterY, "contexto", 8, kSmall, kGray) + 6;
    meter(x, kMeterY + 4, 72, 8, row.context);
    x += 72 + 6;
    snprintf(text, sizeof(text), "%d%%", row.context);
    x += label(x, kMeterY, text, 4, kSmall, kWhite) + 14;
  }
  if (row.cents > 0) {
    snprintf(text, sizeof(text), "$%u.%02u", static_cast<unsigned>(row.cents / 100), static_cast<unsigned>(row.cents % 100));
    label(x, kMeterY, text, 9, kSmall, kWhite);
  }
  if (row.agents > 0) {
    snprintf(text, sizeof(text), "%d agente%s", row.agents, row.agents > 1 ? "s" : "");
    label_right(W - 8, kMeterY, text, kSmall, kBlue);
  }

  rect(8, 126, W - 16, 1, kDark);
  if (s.limit != kUnknown) limit_meter(8, 132, W - 16, s.limit);
  snprintf(text, sizeof(text), "%d de %d", focus + 1, s.count);
  if (s.limit == kUnknown) label(8, 140, text, 10, kSmall, kGray);
}

}  // namespace

void render(const Scene& s, const Panel& p, uint16_t* out) {
  fb = out;
  rect(0, 0, W, H, kBlack);

  const int focus = p.focus >= 0 && p.focus < s.count ? p.focus : s.urgent;
  if (p.page == Page::Detail) page_detail(s, focus);
  else page_dash(s, focus);

  if (s.offline) icon_offline(p.page == Page::Detail ? W - 26 : 4, p.page == Page::Detail ? 150 : 2);
}

Rgb led(const Scene& s) {
  if (s.count == 0) return {0, 0, 0};
  const Row& row = s.rows[s.urgent];
  switch (row.state) {
    case State::Thinking: {
      // Respira: sobe e desce a cada 2,4 s.
      const int t = static_cast<int>(s.now % 2400);
      const int level = 4 + (t < 1200 ? t : 2400 - t) / 60;
      return {static_cast<uint8_t>(level / 4), static_cast<uint8_t>(level / 2), static_cast<uint8_t>(level)};
    }
    case State::Working:
      return {28, 9, 0};
    case State::Waiting:
      return (s.now / 400) % 2 == 0 ? Rgb{70, 0, 0} : Rgb{0, 0, 0};
    case State::Done:
      return row.since < 4000 ? Rgb{0, 40, 0} : Rgb{0, 6, 0};
    default:
      return {0, 0, 0};
  }
}

bool resting(const Scene& s) { return s.count == 0 || s.rows[s.urgent].state == State::Sleep; }

}  // namespace wide
}  // namespace hud
