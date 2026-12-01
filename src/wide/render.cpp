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

// Lado de um "pixel" do boneco, em pixels da tela.
constexpr int S = 6;

enum class Eyes { Open, Closed, Happy };

struct Pose {
  int dx = 0;
  int dy = 0;
  Eyes eyes = Eyes::Open;
  int eyeDx = 0;
  int eyeDy = 0;
  bool armLeftUp = false;
  bool armRightUp = false;
  int legPhase = 0;  // 0 parado, 1 e 2 alternam os pares de pernas
  uint16_t body = kOrange;
};

// Boneco em uma grade de 14x9, com o canto superior esquerdo em (x0, y0).
void mascot(int x0, int y0, const Pose& p) {
  x0 += p.dx;
  y0 += p.dy;

  rect(x0 + 2 * S, y0, 10 * S, 7 * S, p.body);
  rect(x0, y0 + (p.armLeftUp ? 1 : 3) * S, 2 * S, 2 * S, p.body);
  rect(x0 + 12 * S, y0 + (p.armRightUp ? 1 : 3) * S, 2 * S, 2 * S, p.body);

  const int legCols[4] = {2, 4, 9, 11};
  for (int i = 0; i < 4; i++) {
    const bool lifted = p.legPhase != 0 && ((i % 2 == 0) == (p.legPhase == 1));
    rect(x0 + legCols[i] * S, y0 + 7 * S, S, lifted ? S : 2 * S, p.body);
  }

  const int eyeCols[2] = {4, 9};
  for (int col : eyeCols) {
    const int ex = x0 + col * S + p.eyeDx;
    const int ey = y0 + 2 * S + p.eyeDy;
    switch (p.eyes) {
      case Eyes::Open:
        rect(ex, ey, S, 2 * S, kBlack);
        break;
      case Eyes::Closed:
        rect(ex - 2, ey + S + 2, S + 4, 4, kBlack);
        break;
      case Eyes::Happy:
        // Um "^": cinco degraus que sobem e descem.
        for (int i = 0; i < 5; i++) {
          const int rise = i <= 2 ? i : 4 - i;
          rect(ex - 2 + i * 2, ey + 8 - rise * 2, 2, 4, kBlack);
        }
        break;
    }
  }
}

void letterZ(int x, int y, int n, uint16_t c) {
  rect(x, y, n, 2, c);
  rect(x, y + n - 2, n, 2, c);
  for (int i = 0; i < n; i++) rect(x + n - 2 - i, y + i, 2, 1, c);
}

void confetti(uint32_t since) {
  const uint16_t palette[4] = {kYellow, kGreen, kBlue, kWhite};
  for (uint32_t i = 0; i < 36; i++) {
    const uint32_t h = hash(i + 1);
    const int x = static_cast<int>(h % W);
    const uint32_t speed = 9 + (h >> 8) % 9;  // ms por pixel
    const int y = static_cast<int>((since / speed + (h >> 16)) % (H + 20)) - 10;
    rect(x, y, 4, 4, palette[i % 4]);
  }
}

// Boneco e enfeites do estado, com o canto do boneco em (x0, y0).
void actor(int x0, int y0, State state, uint32_t now, uint32_t since) {
  Pose p;
  switch (state) {
    case State::Sleep: {
      p.body = kOrangeDim;
      p.eyes = Eyes::Closed;
      p.dy = static_cast<int>((now / 1500) % 2) * 2;
      const int step = static_cast<int>((now / 600) % 4);
      if (step >= 1) letterZ(x0 + 62, y0 - 8, 6, kGray);
      if (step >= 2) letterZ(x0 + 72, y0 - 18, 8, kGray);
      if (step >= 3) letterZ(x0 + 84, y0 - 30, 10, kWhite);
      break;
    }
    case State::Idle: {
      p.dy = static_cast<int>((now / 1200) % 2) * 2;
      if (now % 4000 < 160) p.eyes = Eyes::Closed;
      break;
    }
    case State::Thinking: {
      const int look = static_cast<int>((now / 700) % 4);
      p.eyeDx = look == 1 ? 4 : look == 3 ? -4 : 0;
      p.eyeDy = -4;
      const int lit = static_cast<int>((now / 350) % 4);
      for (int i = 0; i < 3; i++) disc(x0 + 28 + i * 14, y0 - 14, 4, i < lit ? kWhite : kDark);
      break;
    }
    case State::Working: {
      const int step = static_cast<int>((now / 110) % 2);
      p.legPhase = step + 1;
      p.dy = step * 2;
      for (int i = 0; i < 3; i++) {
        const int offset = static_cast<int>((now / 20 + i * 9) % 22);
        rect(x0 - 2 - offset, y0 + 8 + i * 16, 8, 2, kGray);
      }
      break;
    }
    case State::Waiting: {
      const int t = static_cast<int>(now % 800);
      p.dy = -(14 * 4 * t * (800 - t)) / (800 * 800);
      p.armRightUp = (now / 200) % 2 == 0;
      if ((now / 400) % 2 == 0) {
        rect(x0 + 90, y0 - 24, 6, 16, kYellow);
        rect(x0 + 90, y0 - 4, 6, 6, kYellow);
      }
      break;
    }
    case State::Done: {
      p.eyes = Eyes::Happy;
      const bool party = since < 4000;
      p.armLeftUp = p.armRightUp = party;
      if (party) p.dy = -static_cast<int>((now / 150) % 2) * 4;
      break;
    }
  }
  mascot(x0, y0, p);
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

// ---- Páginas ----

// Linha de uma sessão: bolinha, projeto, o que ela faz e há quanto tempo.
// right é onde a linha termina.
void session_line(int y, const Row& row, uint32_t now, int right) {
  const bool waiting = row.state == State::Waiting;
  if (!waiting || (now / 400) % 2 == 0) disc(12, y + 7, 4, tint(row.state));
  label(22, y, row.project[0] ? row.project : row.id, 12, kSmall, kWhite);

  char time[12];
  age(row.since, time, sizeof(time));
  label_right(right, y, time, kSmall, kGray);

  const int cols = (right - 5 * kSmall.width - 6 - 114) / kSmall.width;
  label(114, y, row.text[0] ? row.text : title(row.state), cols, kSmall, waiting ? kYellow : kGray);
}

void page_focus(const Scene& s, int focus) {
  constexpr int kTextX = 128;
  constexpr int kTextCols = (W - 8 - kTextX) / kSmall.width;

  if (s.count == 0) {
    actor(22, 44, State::Sleep, s.now, 0);
    label(kTextX, 40, title(State::Sleep), 15, kBig, tint(State::Sleep));
    label(kTextX, 72, "Nenhuma sess\xC3\xA3o aberta", kTextCols, kSmall, kGray);
    if (s.limit != kUnknown) {
      char text[8];
      snprintf(text, sizeof(text), "%d%%", s.limit);
      label(8, 150, "limite de 5h", 12, kSmall, kGray);
      meter(100, 154, 170, 8, s.limit);
      label_right(W - 8, 150, text, kSmall, kWhite);
    }
    return;
  }

  const Row& row = s.rows[focus];
  actor(22, 30, row.state, s.now, row.since);

  label(kTextX, 6, title(row.state), 15, kBig, tint(row.state));

  char time[12];
  age(row.since, time, sizeof(time));
  label_right(W - 8, 38, time, kSmall, kGray);
  icon_source(kTextX, 39, row.source);
  label(kTextX + 20, 38, row.project[0] ? row.project : row.id, 19, kSmall, kWhite);

  paragraph(kTextX, 58, row.text, kTextCols, 2, kSmall, row.state == State::Waiting ? kYellow : kGray);

  // Medidas da sessão em destaque.
  constexpr int kMeterY = 99;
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

  // As outras sessões.
  constexpr int kListY = 122;
  constexpr int kLineH = 17;
  constexpr int kLines = 3;
  const int others = s.count - 1;
  if (others > 0) rect(8, 117, W - 16, 1, kDark);
  int line = 0;
  for (int i = 0; i < s.count && line < kLines; i++) {
    if (i == focus) continue;
    if (line == kLines - 1 && others > kLines) {
      snprintf(text, sizeof(text), "+%d sess\xC3\xB5" "es", others - (kLines - 1));
      label(22, kListY + line * kLineH, text, 20, kSmall, kGray);
      break;
    }
    session_line(kListY + line * kLineH, s.rows[i], s.now, W - 8);
    line++;
  }

  if (row.state == State::Done && row.since < 4000) confetti(row.since);
}

void page_list(const Scene& s, int focus) {
  char text[24];
  snprintf(text, sizeof(text), s.count == 1 ? "%d sess\xC3\xA3o" : "%d sess\xC3\xB5" "es", s.count);
  label(8, 3, text, 12, kSmall, kWhite);
  if (s.limit != kUnknown) {
    snprintf(text, sizeof(text), "%d%%", s.limit);
    label_right(W - 8, 3, text, kSmall, kWhite);
    meter(W - 8 - 4 * kSmall.width - 60, 7, 56, 8, s.limit);
    label_right(W - 8 - 4 * kSmall.width - 66, 3, "limite de 5h", kSmall, kGray);
  }
  rect(8, 20, W - 16, 1, kDark);

  if (s.count == 0) {
    label_center(W / 2, 84, "Nenhuma sess\xC3\xA3o aberta", kSmall, kGray);
    return;
  }

  constexpr int kLineH = 18;
  for (int i = 0; i < s.count; i++) {
    const int y = 25 + i * kLineH;
    if (i == focus) rect(2, y, 2, kSmall.height, kOrange);
    session_line(y, s.rows[i], s.now, W - 44);
    if (s.rows[i].context != kUnknown) meter(W - 38, y + 4, 30, 8, s.rows[i].context);
  }
}

}  // namespace

void render(const Scene& s, const Panel& p, uint16_t* out) {
  fb = out;
  rect(0, 0, W, H, kBlack);

  const bool pinned = p.focus >= 0 && p.focus < s.count;
  const int focus = pinned ? p.focus : s.urgent;

  if (p.page == Page::List) page_list(s, focus);
  else page_focus(s, focus);

  if (s.offline) icon_offline(W - 26, p.page == Page::List ? 150 : 2);
  if (pinned && p.page == Page::Focus) {
    char text[8];
    snprintf(text, sizeof(text), "%d/%d", focus + 1, s.count);
    label(4, 2, text, 5, kSmall, kGray);
  }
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
