#include "ui.h"
#include "lcd.h"
#include <stdio.h>
#include <string.h>

#define WHITE RGB(255, 255, 255)
#define GREEN RGB(0, 255, 0)
#define RED RGB(255, 0, 0)
#define YELLOW RGB(255, 255, 0)
#define GRAY RGB(96, 96, 96)

static void line(int y, uint16_t color, const char *s) {
  char buf[35]; // padded so it overwrites the previous text
  snprintf(buf, sizeof buf, "%-34s", s);
  lcd_text(7, y, color, 0, buf);
}

// At rest the accelerometer must read 1 g in total, +-20%.
bool gravity_ok(const int a[3]) {
  int sq = a[0] * a[0] + a[1] * a[1] + a[2] * a[2];
  return sq > 800 * 800 && sq < 1200 * 1200;
}

void ui_init(void) {
  static const struct { const char *name; uint16_t color; } bars[] = {
    {"RED", RED}, {"GREEN", GREEN}, {"BLUE", RGB(0, 0, 255)}, {"WHITE", WHITE}, {"YELLOW", YELLOW},
  };
  lcd_fill(0, 0, LCD_W, LCD_H, 0);
  // One pixel frame: all four edges must be visible.
  lcd_fill(0, 0, LCD_W, 1, WHITE);
  lcd_fill(0, LCD_H - 1, LCD_W, 1, WHITE);
  lcd_fill(0, 0, 1, LCD_H, WHITE);
  lcd_fill(LCD_W - 1, 0, 1, LCD_H, WHITE);
  line(6, WHITE, "SELF TEST   (hold MENU to exit)");
  for (int i = 0; i < 5; i++) {
    lcd_fill(5 + i * 62, 26, 62, 28, bars[i].color);
    lcd_text(5 + i * 62 + (62 - 9 * (int)strlen(bars[i].name)) / 2, 58, WHITE, 0, bars[i].name);
  }
}

void ui_leds(const char *what) {
  char s[35];
  snprintf(s, sizeof s, "LEDS should be: %s", what);
  line(84, WHITE, s);
}

void ui_imu(const imu_view_t *v) {
  char s[35];
  if (v->id != IMU_ID) {
    snprintf(s, sizeof s, "IMU FAIL id=%02X want %02X (mode %d)", v->id, IMU_ID, v->mode);
    line(108, RED, s);
    line(126, GRAY, "acc: no data");
    line(144, GRAY, "gyr: no data");
    return;
  }
  snprintf(s, sizeof s, "IMU %s id=%02X (mode %d)", v->pass ? "PASS" : "hold still", v->id, v->mode);
  line(108, v->pass ? GREEN : YELLOW, s);
  snprintf(s, sizeof s, "acc mg  %6d %6d %6d", v->acc[0], v->acc[1], v->acc[2]);
  line(126, WHITE, s);
  snprintf(s, sizeof s, "gyr dps %6d %6d %6d", v->gyr[0], v->gyr[1], v->gyr[2]);
  line(144, WHITE, s);
}

void ui_addon(const char *text, const uint8_t found[], int count) {
  char s[35];
  int n = snprintf(s, sizeof s, "ADD-ON %s", text ? text : count ? "?" : "none");
  if (count) n += snprintf(s + n, sizeof s - n, " I2C");
  for (int i = 0; i < count && n < (int)sizeof s; i++) n += snprintf(s + n, sizeof s - n, " %02X", found[i]);
  line(162, text ? GREEN : count ? YELLOW : GRAY, s);
}

void ui_buttons(uint8_t down, uint8_t seen) {
  static const char *const names[] = {"MENU", "UP", "DOWN", "LEFT", "RIGHT"};
  line(180, seen == 0x1F ? GREEN : WHITE, seen == 0x1F ? "BUTTONS PASS" : "BUTTONS: press each one");
  for (int i = 0; i < 5; i++) {
    uint16_t color = down >> i & 1 ? YELLOW : seen >> i & 1 ? GREEN : GRAY;
    lcd_fill(5 + i * 62, 198, 60, 36, color);
    lcd_text(5 + i * 62 + (60 - 9 * (int)strlen(names[i])) / 2, 208, 0, color, names[i]);
  }
}
