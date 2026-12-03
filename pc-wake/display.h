// Minimal ST7789 driver for the Waveshare ESP32-C6-LCD-1.47: whole-screen fills only.
// The panel is 172x320 but its controller RAM is 240x320, so filling all of it needs no column offset.
#pragma once
#include <SPI.h>

constexpr int LCD_MOSI = 6, LCD_SCLK = 7, LCD_MISO = 5, LCD_CS = 14, LCD_DC = 15, LCD_RST = 21, LCD_BL = 22;
constexpr uint8_t LCD_BL_DUTY = 3;  // of 255: as dim as is still visible in a dark room

constexpr uint16_t LCD_BLACK = 0x0000;
constexpr uint16_t LCD_RED = 0xF800;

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

static void lcdFill(uint16_t color) {
  static const uint8_t cols[] = {0, 0, 0, 239}, rows[] = {0, 0, 1, 63};  // 0..239, 0..319
  lcdCmd(0x2A, cols, 4);
  lcdCmd(0x2B, rows, 4);

  static uint8_t line[512];  // 256 pixels
  for (size_t i = 0; i < sizeof line; i += 2) {
    line[i] = color >> 8;
    line[i + 1] = color & 0xFF;
  }
  SPI.beginTransaction(lcdSpi);
  digitalWrite(LCD_CS, LOW);
  digitalWrite(LCD_DC, LOW);
  SPI.transfer(0x2C);
  digitalWrite(LCD_DC, HIGH);
  for (uint32_t sent = 0; sent < 240UL * 320 * 2; sent += sizeof line) SPI.writeBytes(line, sizeof line);
  digitalWrite(LCD_CS, HIGH);
  SPI.endTransaction();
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
