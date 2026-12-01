// Ligação e calibração da Waveshare ESP32-C6-LCD-1.47.
#pragma once

// Visor ST7789 de 172x320, usado deitado. O cartão SD divide o barramento com
// ele; sem uso aqui, fica só com a seleção desligada.
#define LCD_PIN_SCL 7
#define LCD_PIN_SDA 6
#define LCD_PIN_CS 14
#define LCD_PIN_DC 15
#define LCD_PIN_RST 21
#define LCD_PIN_BL 22
#define SD_PIN_CS 4
#define LCD_SPI_HZ 40000000

// A área visível é um recorte da memória de 240x320 do controlador.
#define LCD_COL_OFFSET 0
#define LCD_ROW_OFFSET 34
#define LCD_INVERT 1

// 1 desenha a imagem de cabeça para baixo, para a placa montada invertida.
#define LCD_ROTATE_180 0

// Brilho da tela, de 0 a 255: em uso e quando nada acontece.
#define LCD_BRIGHT 255
#define LCD_DIM 40

// LED endereçável da placa e a ordem em que ele espera as cores.
#define LED_PIN 8
#define LED_ORDER LED_COLOR_ORDER_RGB

// Botão BOOT: fecha para o terra quando apertado.
#define BUTTON_PIN 9
