#pragma once
#include <stdint.h>

#define LCD_W 320
#define LCD_H 240
#define RGB(r, g, b) ((uint16_t)(((r) & 0xF8) << 8 | ((g) & 0xFC) << 3 | (b) >> 3))

// Everything draws into fb; lcd_flush() sends what changed to the panel.
extern uint16_t fb[LCD_H][LCD_W];
// Spare picture for games with a fixed background: draw it once, then restore what sprites covered.
extern uint16_t bg[LCD_H][LCD_W];

void lcd_init(void);
void lcd_flush(void);
void lcd_restore(int x, int y, int w, int h); // copies bg to fb
void lcd_pixel(int x, int y, uint16_t color);
void lcd_fill(int x, int y, int w, int h, uint16_t color);
void lcd_disc(int cx, int cy, int r, uint16_t color);
void lcd_text(int x, int y, uint16_t fg, uint16_t bg, const char *s);           // 9x16 px per character
void lcd_text_big(int x, int y, int scale, uint16_t color, const char *s);      // transparent background
void lcd_text_smooth(int x, int y, int scale, uint16_t color, const char *s);   // the same with rounded edges, slower

uint16_t mix(uint16_t a, uint16_t b, int t);       // t = 0 gives a, 32 gives b
void hsv(uint8_t h, int s, int v, uint8_t rgb[3]); // all 0..255
uint16_t hue(uint8_t h, int s, int v);             // hsv as a screen colour
