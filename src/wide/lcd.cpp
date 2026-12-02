#include "lcd.h"

#include <Arduino.h>
#include <SPI.h>

#include "config.h"
#include "render.h"

namespace lcd {
namespace {

constexpr uint8_t SWRESET = 0x01;
constexpr uint8_t SLPOUT = 0x11;
constexpr uint8_t NORON = 0x13;
constexpr uint8_t INVOFF = 0x20;
constexpr uint8_t INVON = 0x21;
constexpr uint8_t DISPON = 0x29;
constexpr uint8_t CASET = 0x2A;
constexpr uint8_t RASET = 0x2B;
constexpr uint8_t RAMWR = 0x2C;
constexpr uint8_t MADCTL = 0x36;
constexpr uint8_t COLMOD = 0x3A;

// Deitado: troca linhas por colunas e espelha um dos eixos. Qual dos dois
// decide o lado que fica para cima. O recorte visível é o mesmo nos dois casos:
// a área fica no meio da memória do controlador.
uint8_t madctl(bool flipped) { return (LCD_ROTATE_180 != 0) != flipped ? 0xA0 : 0x60; }

using hud::wide::H;
using hud::wide::W;

constexpr int kChunkRows = 8;
uint8_t chunk[W * 2 * kChunkRows];

void command(uint8_t cmd, const uint8_t* data = nullptr, size_t len = 0) {
  digitalWrite(LCD_PIN_DC, LOW);
  SPI.writeBytes(&cmd, 1);
  digitalWrite(LCD_PIN_DC, HIGH);
  if (len) SPI.writeBytes(data, len);
}

void open() {
  SPI.beginTransaction(SPISettings(LCD_SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(LCD_PIN_CS, LOW);
}

void close() {
  digitalWrite(LCD_PIN_CS, HIGH);
  SPI.endTransaction();
}

void window() {
  const uint16_t x0 = LCD_COL_OFFSET, x1 = LCD_COL_OFFSET + W - 1;
  const uint16_t y0 = LCD_ROW_OFFSET, y1 = LCD_ROW_OFFSET + H - 1;
  const uint8_t cols[4] = {static_cast<uint8_t>(x0 >> 8), static_cast<uint8_t>(x0), static_cast<uint8_t>(x1 >> 8),
                           static_cast<uint8_t>(x1)};
  const uint8_t rows[4] = {static_cast<uint8_t>(y0 >> 8), static_cast<uint8_t>(y0), static_cast<uint8_t>(y1 >> 8),
                           static_cast<uint8_t>(y1)};
  command(CASET, cols, 4);
  command(RASET, rows, 4);
  command(RAMWR);
}

}  // namespace

void begin(bool flipped) {
  pinMode(SD_PIN_CS, OUTPUT);
  digitalWrite(SD_PIN_CS, HIGH);
  pinMode(LCD_PIN_CS, OUTPUT);
  digitalWrite(LCD_PIN_CS, HIGH);
  pinMode(LCD_PIN_DC, OUTPUT);
  digitalWrite(LCD_PIN_DC, HIGH);
  pinMode(LCD_PIN_BL, OUTPUT);
  digitalWrite(LCD_PIN_BL, LOW);

  pinMode(LCD_PIN_RST, OUTPUT);
  digitalWrite(LCD_PIN_RST, LOW);
  delay(20);
  digitalWrite(LCD_PIN_RST, HIGH);
  delay(120);

  SPI.begin(LCD_PIN_SCL, -1, LCD_PIN_SDA, -1);

  open();
  command(SWRESET);
  close();
  delay(150);
  open();
  command(SLPOUT);
  close();
  delay(120);

  open();
  const uint8_t colmod = 0x55;  // 16 bits por pixel
  command(COLMOD, &colmod, 1);
  const uint8_t direction = madctl(flipped);
  command(MADCTL, &direction, 1);
  command(LCD_INVERT ? INVON : INVOFF);
  command(NORON);
  close();

  // Apaga a área visível antes de acender: a memória acorda com lixo.
  memset(chunk, 0, sizeof(chunk));
  open();
  window();
  for (int row = 0; row < H; row += kChunkRows) {
    const int rows = H - row < kChunkRows ? H - row : kChunkRows;
    SPI.writeBytes(chunk, rows * W * 2);
  }
  command(DISPON);
  close();
  delay(20);

  ledcAttach(LCD_PIN_BL, 5000, 8);
  ledcWrite(LCD_PIN_BL, 0);
}

void push(const uint16_t* fb) {
  open();
  window();
  for (int row = 0; row < H; row += kChunkRows) {
    const int rows = H - row < kChunkRows ? H - row : kChunkRows;
    const uint16_t* in = fb + row * W;
    for (int i = 0; i < rows * W; i++) {
      chunk[i * 2] = in[i] >> 8;
      chunk[i * 2 + 1] = in[i] & 0xFF;
    }
    SPI.writeBytes(chunk, rows * W * 2);
  }
  close();
}

void flip(bool flipped) {
  const uint8_t direction = madctl(flipped);
  open();
  command(MADCTL, &direction, 1);
  close();
}

void backlight(uint8_t level) { ledcWrite(LCD_PIN_BL, level); }

}  // namespace lcd
