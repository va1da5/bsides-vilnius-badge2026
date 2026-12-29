#include "lcd.h"
#include "font.h"
#include "spi.h"
#include <stdbool.h>
#include <string.h>

#define TILE_W 16
#define TILE_H 8

typedef uint32_t __attribute__((may_alias)) word_t;
uint16_t fb[LCD_H][LCD_W] __attribute__((aligned(4)));
uint16_t bg[LCD_H][LCD_W] __attribute__((aligned(4)));
static uint16_t shown[LCD_H][LCD_W] __attribute__((aligned(4))); // what the panel displays now

static void send(GPIO_PinState dc, const uint8_t *data, uint16_t len) {
  HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, dc);
  if (HAL_SPI_Transmit(&hspi3, data, len, 100) != HAL_OK) Error_Handler();
}

static void cmd(uint8_t c, const uint8_t *data, uint16_t len) {
  send(GPIO_PIN_RESET, &c, 1);
  if (len) send(GPIO_PIN_SET, data, len);
}

static void window(int x, int y, int w, int h) {
  int x2 = x + w - 1, y2 = y + h - 1;
  cmd(0x2A, (uint8_t[]){x >> 8, x, x2 >> 8, x2}, 4);
  cmd(0x2B, (uint8_t[]){y >> 8, y, y2 >> 8, y2}, 4);
}

static bool tile_changed(int x, int y) {
  for (int r = y; r < y + TILE_H; r++) {
    const word_t *a = (const word_t *)&fb[r][x], *b = (const word_t *)&shown[r][x];
#pragma GCC unroll 8 // every tile is compared in every frame
    for (int i = 0; i < TILE_W / 2; i++)
      if (a[i] != b[i]) return true;
  }
  return false;
}

// A whole frame takes 61 ms to send, so send only runs of changed tiles.
static void flush(bool all) {
  static uint8_t out[LCD_W * TILE_H * 2];
  for (int y = 0; y < LCD_H; y += TILE_H)
    for (int x = 0; x < LCD_W; x += TILE_W) {
      int end = x;
      while (end < LCD_W && (all || tile_changed(end, y))) end += TILE_W;
      if (end == x) continue;
      uint8_t *p = out;
      for (int r = y; r < y + TILE_H; r++)
        for (int c = x; c < end; c++) {
          uint16_t v = shown[r][c] = fb[r][c];
          *p++ = v >> 8;
          *p++ = v;
        }
      window(x, y, end - x, TILE_H);
      cmd(0x2C, out, p - out);
      x = end;
    }
}

void lcd_flush(void) { flush(false); }

// Same sequence the stock firmware gets from LVGL's lv_st7789 driver.
void lcd_init(void) {
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET);
  HAL_Delay(10);
  HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET);
  HAL_Delay(120);
  cmd(0x11, 0, 0); // sleep out
  HAL_Delay(120);
  cmd(0x3A, (uint8_t[]){0x55}, 1); // RGB565
  cmd(0xB7, (uint8_t[]){0x44}, 1);
  cmd(0xBB, (uint8_t[]){0x24}, 1);
  cmd(0xC3, (uint8_t[]){0x13}, 1);
  cmd(0xD0, (uint8_t[]){0xA4, 0xA1}, 2);
  cmd(0xB0, (uint8_t[]){0x00, 0xC0}, 2);
  cmd(0xE0, (uint8_t[]){0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17}, 14);
  cmd(0xE1, (uint8_t[]){0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31, 0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E}, 14);
  cmd(0x26, (uint8_t[]){0x01}, 1);
  cmd(0x21, 0, 0);                 // inversion on
  cmd(0x36, (uint8_t[]){0xA0}, 1); // landscape, buttons at the bottom
  flush(true);
  cmd(0x29, 0, 0); // display on
}

void lcd_pixel(int x, int y, uint16_t color) {
  if (x >= 0 && x < LCD_W && y >= 0 && y < LCD_H) fb[y][x] = color;
}

void lcd_fill(int x, int y, int w, int h, uint16_t color) {
  int x2 = x + w > LCD_W ? LCD_W : x + w, y2 = y + h > LCD_H ? LCD_H : y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  for (; y < y2; y++)
    for (int i = x; i < x2; i++) fb[y][i] = color;
}

// GCC would turn a plain loop into calls to memcpy, which in newlib-nano copies single bytes (13 ms for the whole screen).
// A memcpy of 32 bytes is compiled into a few word copies instead.
__attribute__((optimize("no-tree-loop-distribute-patterns")))
void lcd_restore(int x, int y, int w, int h) {
  int x2 = x + w > LCD_W ? LCD_W : x + w, y2 = y + h > LCD_H ? LCD_H : y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  for (; y < y2; y++) {
    int i = x;
    for (; i + 16 <= x2; i += 16) memcpy(&fb[y][i], &bg[y][i], 32);
    for (; i < x2; i++) fb[y][i] = bg[y][i];
  }
}

void lcd_disc(int cx, int cy, int r, uint16_t color) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r) lcd_pixel(cx + x, cy + y, color);
}

void lcd_text_big(int x, int y, int scale, uint16_t color, const char *s) {
  for (; *s; s++, x += 9 * scale) {
    const uint8_t *glyph = font[*s >= 32 && *s <= 126 ? *s - 32 : '?' - 32];
    for (int r = 0; r < 16; r++)
      for (int c = 0; c < 8; c++)
        if (glyph[r] & 0x80 >> c) lcd_fill(x + c * scale, y + r * scale, scale, scale, color);
  }
}

static int dot(const uint8_t *glyph, int c, int r) {
  return c >= 0 && c < 8 && r >= 0 && r < 16 && glyph[r] & 0x80 >> c;
}

void lcd_text_smooth(int x, int y, int scale, uint16_t color, const char *s) {
  for (; *s; s++, x += 9 * scale) {
    const uint8_t *glyph = font[*s >= 32 && *s <= 126 ? *s - 32 : '?' - 32];
    for (int j = 0; j < 16 * scale; j++)
      for (int i = 0; i < 8 * scale; i++) {
        // Blend the four nearest font dots, then sharpen the edge to about a pixel.
        float u = (i + 0.5f) / scale + 0.5f, v = (j + 0.5f) / scale + 0.5f;
        int c = u, r = v;
        u -= c, v -= r;
        float ink = (dot(glyph, c - 1, r - 1) * (1 - u) + dot(glyph, c, r - 1) * u) * (1 - v) +
                    (dot(glyph, c - 1, r) * (1 - u) + dot(glyph, c, r) * u) * v;
        int cover = ((ink - 0.5f) * scale + 0.5f) * 32;
        int px = x + i, py = y + j;
        if (cover > 0 && px >= 0 && px < LCD_W && py >= 0 && py < LCD_H) fb[py][px] = mix(fb[py][px], color, cover < 32 ? cover : 32);
      }
  }
}

void lcd_text(int x, int y, uint16_t fg, uint16_t bg, const char *s) {
  lcd_fill(x, y, 9 * strlen(s), 16, bg);
  lcd_text_big(x, y, 1, fg, s);
}

uint16_t mix(uint16_t a, uint16_t b, int t) {
  int r = (a >> 11) + ((b >> 11) - (a >> 11)) * t / 32;
  int g = (a >> 5 & 63) + ((b >> 5 & 63) - (a >> 5 & 63)) * t / 32;
  int l = (a & 31) + ((b & 31) - (a & 31)) * t / 32;
  return r << 11 | g << 5 | l;
}

void hsv(uint8_t h, int s, int v, uint8_t rgb[3]) {
  int f = h * 6 % 256, p = v * (255 - s) / 255;
  int down = v * (255 - s * f / 255) / 255, up = v * (255 - s * (255 - f) / 255) / 255;
  int c[6][3] = {{v, up, p}, {down, v, p}, {p, v, up}, {p, down, v}, {up, p, v}, {v, p, down}};
  for (int i = 0; i < 3; i++) rgb[i] = c[h * 6 / 256][i];
}

uint16_t hue(uint8_t h, int s, int v) {
  uint8_t c[3];
  hsv(h, s, v, c);
  return RGB(c[0], c[1], c[2]);
}
