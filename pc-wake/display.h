// Minimal ST7789 driver for the Waveshare ESP32-C6-LCD-1.47: whole-screen fills and a tiny text routine.
// The panel is 172x320 but its controller RAM is 240x320, so filling all of it needs no column offset.
// Text is kept in x 40..160, which is visible whichever column offset the panel really has.
#pragma once
#include <SPI.h>

constexpr int LCD_MOSI = 6, LCD_SCLK = 7, LCD_MISO = 5, LCD_CS = 14, LCD_DC = 15, LCD_RST = 21, LCD_BL = 22;
constexpr uint8_t LCD_BL_DUTY = 3;  // of 255: as dim as is still visible in a dark room

constexpr uint16_t LCD_BLACK = 0x0000;
constexpr uint16_t LCD_RED = 0xF800;
constexpr uint16_t LCD_WHITE = 0xFFFF;

static const SPISettings lcdSpi(40000000, MSBFIRST, SPI_MODE0);

static void lcdCmd(uint8_t c, const uint8_t *data = nullptr, size_t n = 0) {
  SPI.beginTransaction(lcdSpi);
  digitalWrite(LCD_CS, LOW);
  digitalWrite(LCD_DC, LOW);
  SPI.transfer(c);
  digitalWrite(LCD_DC, HIGH);
  for (size_t i = 0; i < n; i++) SPI.transfer(data[i]);
  digitalWrite(LCD_CS, HIGH);
  SPI.endTransaction();
}

static void lcdWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  const uint8_t cols[] = {uint8_t(x0 >> 8), uint8_t(x0), uint8_t(x1 >> 8), uint8_t(x1)};
  const uint8_t rows[] = {uint8_t(y0 >> 8), uint8_t(y0), uint8_t(y1 >> 8), uint8_t(y1)};
  lcdCmd(0x2A, cols, 4);
  lcdCmd(0x2B, rows, 4);
}

static void lcdPixelsBegin() {
  SPI.beginTransaction(lcdSpi);
  digitalWrite(LCD_CS, LOW);
  digitalWrite(LCD_DC, LOW);
  SPI.transfer(0x2C);
  digitalWrite(LCD_DC, HIGH);
}

static void lcdPixelsEnd() {
  digitalWrite(LCD_CS, HIGH);
  SPI.endTransaction();
}

static void lcdFill(uint16_t color) {
  lcdWindow(0, 0, 239, 319);
  static uint8_t line[512];  // 256 pixels
  for (size_t i = 0; i < sizeof line; i += 2) {
    line[i] = color >> 8;
    line[i + 1] = color & 0xFF;
  }
  lcdPixelsBegin();
  for (uint32_t sent = 0; sent < 240UL * 320 * 2; sent += sizeof line) SPI.writeBytes(line, sizeof line);
  lcdPixelsEnd();
}

// 5x7 font, one byte per column, bit 0 = top row. Only what a temperature readout needs.
static const uint8_t *lcdGlyph(char c) {
  static const uint8_t font[][5] = {
      {0x3E, 0x51, 0x49, 0x45, 0x3E},  // 0
      {0x00, 0x42, 0x7F, 0x40, 0x00},  // 1
      {0x42, 0x61, 0x51, 0x49, 0x46},  // 2
      {0x21, 0x41, 0x45, 0x4B, 0x31},  // 3
      {0x18, 0x14, 0x12, 0x7F, 0x10},  // 4
      {0x27, 0x45, 0x45, 0x45, 0x39},  // 5
      {0x3C, 0x4A, 0x49, 0x49, 0x30},  // 6
      {0x01, 0x71, 0x09, 0x05, 0x03},  // 7
      {0x36, 0x49, 0x49, 0x49, 0x36},  // 8
      {0x06, 0x49, 0x49, 0x29, 0x1E},  // 9
      {0x00, 0x60, 0x60, 0x00, 0x00},  // .
      {0x3E, 0x41, 0x41, 0x41, 0x22},  // C
      {0x08, 0x08, 0x08, 0x08, 0x08},  // -
      {0x00, 0x00, 0x00, 0x00, 0x00},  // space
  };
  if (c >= '0' && c <= '9') return font[c - '0'];
  if (c == '.') return font[10];
  if (c == 'C') return font[11];
  if (c == '-') return font[12];
  return font[13];
}

// Draws s in `cells` character cells (padding with blanks, so the old text is erased), scaled up by `scale`.
static void lcdText(uint16_t x, uint16_t y, uint8_t scale, const char *s, uint16_t fg, uint16_t bg, uint8_t cells) {
  static uint8_t line[400];
  const uint16_t w = cells * 6 * scale;
  if (w * 2 > sizeof line) return;
  const size_t len = strlen(s);

  lcdWindow(x, y, x + w - 1, y + 7 * scale - 1);
  lcdPixelsBegin();
  for (uint8_t row = 0; row < 7; row++) {
    size_t n = 0;
    for (uint8_t c = 0; c < cells; c++) {
      const uint8_t *g = lcdGlyph(c < len ? s[c] : ' ');
      for (uint8_t col = 0; col < 6; col++) {
        const uint16_t px = (col < 5 && ((g[col] >> row) & 1)) ? fg : bg;
        for (uint8_t k = 0; k < scale; k++) {
          line[n++] = px >> 8;
          line[n++] = px & 0xFF;
        }
      }
    }
    for (uint8_t k = 0; k < scale; k++) SPI.writeBytes(line, n);
  }
  lcdPixelsEnd();
}

static void lcdInit() {
  pinMode(LCD_CS, OUTPUT);
  digitalWrite(LCD_CS, HIGH);
  pinMode(LCD_DC, OUTPUT);
  pinMode(LCD_RST, OUTPUT);
  ledcAttach(LCD_BL, 5000, 8);
  ledcWrite(LCD_BL, 0);  // stay dark until the first fill

  SPI.begin(LCD_SCLK, LCD_MISO, LCD_MOSI, -1);
  digitalWrite(LCD_RST, LOW);
  delay(20);
  digitalWrite(LCD_RST, HIGH);
  delay(120);

  lcdCmd(0x01);
  delay(150);
  lcdCmd(0x11);
  delay(120);
  const uint8_t colmod = 0x55, madctl = 0x00;  // RGB565, default orientation
  lcdCmd(0x3A, &colmod, 1);
  lcdCmd(0x36, &madctl, 1);
  lcdCmd(0x21);  // inversion on: these IPS panels need it for true colours
  lcdCmd(0x13);
  lcdCmd(0x29);
  lcdFill(LCD_BLACK);
  ledcWrite(LCD_BL, LCD_BL_DUTY);
}
