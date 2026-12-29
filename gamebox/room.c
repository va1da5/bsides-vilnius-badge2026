// Cosy Room: temperature and humidity on two cards, next to a cat whose window shows how the air feels.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Made to run for long on battery and to stay cool, as the badge's own heat spoils the reading.
#define FRAME_EVERY 1000 // ms
#define READ_EVERY 10000 // ms, also between chart points
#define POINTS 61        // 10 minutes
#define BREATH 4000      // ms the LEDs take to fade in and out after a reading, only if the air needs attention
#define BREATH_STEP 40   // ms between LED updates; the screen is left alone
#define BRIGHT_FOR 30000 // ms after the last button press; the backlight uses the most power by far
#define DIM 20           // percent

#define WALL RGB(44, 26, 32)
#define CARD RGB(74, 46, 48)
#define CREAM RGB(255, 236, 210)
#define SOFT RGB(214, 178, 156)
#define WOOD RGB(156, 100, 66)
#define FUR RGB(236, 150, 74)
#define DARK RGB(60, 32, 30)

typedef enum { COMFY, COLD, HOT, DRY, HUMID, LOST } mood_t;
static const struct { const char *line1, *line2; uint8_t led[3]; } moods[] = {
  [COMFY] = {"Just right,", "purrfect", {0, 0, 0}},
  [COLD] = {"Bit chilly,", "grab a scarf", {4, 10, 30}},
  [HOT] = {"Too toasty,", "fetch a fan", {34, 4, 0}},
  [DRY] = {"Air is dry,", "sip some tea", {30, 20, 2}},
  [HUMID] = {"Rather damp,", "air the room", {0, 20, 20}},
  [LOST] = {"No answer", "from sensor", {8, 6, 6}},
};

// All readings are in tenths: of a degree Celsius, of a percent.
typedef struct {
  const char *name;
  int y, step, max; // the chart's scale ends on multiples of `step`
  uint16_t color;
  int16_t history[POINTS];
} card_t;
static card_t cards[2] = {
  {.name = "Temperature", .y = 12, .step = 5, .max = 1300, .color = RGB(224, 128, 60)},
  {.name = "Humidity", .y = 112, .step = 50, .max = 1000, .color = RGB(31, 163, 189)},
};
static int points;

static mood_t judge(int temp, int humidity) {
  return temp < 190 ? COLD : temp > 260 ? HOT : humidity < 300 ? DRY : humidity > 600 ? HUMID : COMFY;
}

// Near a limit the old mood stays, so sensor noise does not make it flicker.
static mood_t next_mood(mood_t old, int temp, int humidity) {
  mood_t new = judge(temp, humidity);
  for (int i = 0; i < 4; i++)
    if (old != LOST && judge(temp + (i & 1 ? 2 : -2), humidity + (i & 2 ? 10 : -10)) == old) return old;
  return new;
}

// Smooth-edged line whose thickness goes from r1 to r2; also draws discs, ears and tails. alpha = 32 is solid.
static void stroke(float x1, float y1, float r1, float x2, float y2, float r2, uint16_t color, int alpha) {
  float dx = x2 - x1, dy = y2 - y1, len2 = dx * dx + dy * dy;
  int left = fminf(x1 - r1, x2 - r2) - 1, right = fmaxf(x1 + r1, x2 + r2) + 2;
  int top = fminf(y1 - r1, y2 - r2) - 1, bottom = fmaxf(y1 + r1, y2 + r2) + 2;
  for (int y = top; y < bottom; y++)
    for (int x = left; x < right; x++) {
      float t = len2 > 0 ? fmaxf(0, fminf(1, ((x - x1) * dx + (y - y1) * dy) / len2)) : 0;
      float ex = x - x1 - t * dx, ey = y - y1 - t * dy;
      float cover = r1 + (r2 - r1) * t + 0.5f - sqrtf(ex * ex + ey * ey);
      if (cover > 0 && x >= 0 && x < LCD_W && y >= 0 && y < LCD_H)
        fb[y][x] = mix(fb[y][x], color, cover >= 1 ? alpha : (int)(cover * alpha));
    }
}

static void disc(float x, float y, float r, uint16_t color) { stroke(x, y, r, x, y, r, color, 32); }

static void panel(int x, int y, int w, int h, uint16_t color) {
  enum { R = 9 };
  lcd_fill(x + R, y, w - 2 * R, h, color);
  lcd_fill(x, y + R, w, h - 2 * R, color);
  for (int i = 0; i < 4; i++) disc(i & 1 ? x + w - R - 0.5f : x + R - 0.5f, i & 2 ? y + h - R - 0.5f : y + R - 0.5f, R, color);
}

static void tenths(char out[16], int v) { snprintf(out, 16, "%s%d.%d", v < 0 ? "-" : "", abs(v) / 10, abs(v) % 10); }

// Rounds down to a multiple of `step`, also below zero.
static int floor_to(int v, int step) { return (v >= 0 ? v : v - step + 1) / step * step; }

static void draw_card(const card_t *c, bool ok, int value) {
  enum { X = 148, W = 104, H = 28 };
  char s[16], *dot;
  int y = c->y;
  bool temp = c == cards;
  lcd_fill(X - 2, y + 4, 160, 84, CARD);
  disc(X + 3, y + 13, 3, c->color);
  lcd_text_big(X + 12, y + 5, 1, SOFT, c->name);

  // The whole part big, the rest small.
  tenths(s, value);
  if (!ok) strcpy(s, "--");
  if ((dot = strchr(s, '.'))) *dot = 0;
  lcd_text_smooth(X, y + 17, 3, CREAM, s);
  int x = X + 27 * (int)strlen(s);
  if (dot && temp) {
    *dot = '.';
    lcd_text_smooth(x - 5, y + 28, 2, CREAM, dot);
    x += 31;
  }
  if (temp) {
    disc(x + 7, y + 25, 3.5f, SOFT);
    disc(x + 7, y + 25, 1.7f, CARD);
    x += 13;
  }
  lcd_text_smooth(x + 2, y + 17, 2, SOFT, temp ? "C" : "%");

  if (!points) return;
  int lo = c->history[0], hi = lo;
  for (int i = 1; i < points; i++) {
    if (c->history[i] < lo) lo = c->history[i];
    if (c->history[i] > hi) hi = c->history[i];
  }
  lo = floor_to(lo, c->step);
  hi = floor_to(hi, c->step) + c->step;
  if (hi > c->max) { hi = c->max; if (lo == hi) lo -= c->step; }
  int top = y + 56, base = top + H;
  lcd_fill(X, top, W, 1, mix(CARD, SOFT, 6));
  lcd_fill(X, base, W, 1, mix(CARD, SOFT, 6));
  for (int i = 0; i < 2; i++) {
    tenths(s, i ? lo : hi);
    if (!temp) *strchr(s, '.') = 0; // always whole
    lcd_text_big(302 - 9 * (int)strlen(s), (i ? base : top) - 7, 1, SOFT, s);
  }
  // The newest point is at the right end.
  float px = 0, py = 0;
  for (int i = 0; i < points; i++) {
    float x = X + (W - 3) * (float)(POINTS - points + i) / (POINTS - 1), y = base - (float)(c->history[i] - lo) * H / (hi - lo);
    if (i) {
      for (int k = ceilf(px); k < x; k++) { // soft glow under the line
        int from = py + (y - py) * (k - px) / (x - px) + 1;
        for (int j = from; j < base; j++) fb[j][k] = mix(CARD, c->color, 9);
      }
      stroke(px, py, 0.8f, x, y, 0.8f, c->color, 32);
    }
    px = x;
    py = y;
  }
  disc(px, py, 4.5f, CARD);
  disc(px, py, 3, c->color);
}

// The glass is 106 x 126 at 18, 18.
static void draw_window(mood_t mood, int t) {
  lcd_restore(0, 0, 137, 160);
  for (int i = 0; i < 26; i++) {
    int x = i * 67 % 104, y = i * 41 % 84;
    if (mood == COLD) {
      x = (int)(x + 104 + 5 * sinf(t / 900.0f + i)) % 104;
      y = (i * i * 29 + t / (28 + i % 3 * 12)) % 124;
      lcd_fill(18 + x, 18 + y, 1 + i % 2, 1 + i % 2, RGB(235, 240, 255));
    } else if (mood == HUMID) {
      y = (i * i * 29 + t / 4) % 118;
      lcd_fill(18 + x, 18 + y, 1, 6, RGB(110, 140, 190));
    } else {
      int glow = (t / 60 + i * 37) % 64;
      lcd_pixel(18 + x, 18 + y, mix(fb[18 + y][18 + x], CREAM, 6 + (glow < 32 ? glow : 63 - glow) * 26 / 32));
    }
  }
  lcd_fill(69, 18, 4, 126, WOOD);
  lcd_fill(18, 66, 106, 4, WOOD);

  // Fairy lights.
  static const uint16_t bulbs[] = {RGB(255, 190, 90), RGB(255, 120, 90), RGB(255, 220, 150)};
  for (int i = 0; i < 9; i++) {
    float a = i / 8.0f, sag = 18 * (1 - 4 * (a * 2 - (int)(a * 2) - 0.5f) * (a * 2 - (int)(a * 2) - 0.5f));
    int x = 14 + 114 * a, y = 13 + sag, glow = (t / 50 + i * 23) % 64;
    glow = glow < 32 ? glow : 63 - glow;
    stroke(x, y, 6, x, y, 6, bulbs[i % 3], 2 + glow / 5);
    disc(x, y, 2.5f, mix(DARK, bulbs[i % 3], 20 + glow * 12 / 32));
  }

  // Mug of tea.
  for (int i = 0; i < 16; i++) { // two wisps of steam, thinning out upwards
    int k = i / 2;
    float x = 30 + i % 2 * 8, wave = i % 2 * 2 - t / 600.0f;
    stroke(x + k * 0.4f * sinf(k * 0.8f + wave), 128 - k * 4, 1, x + (k + 1) * 0.4f * sinf((k + 1) * 0.8f + wave), 124 - k * 4, 1, CREAM, 14 - k * 3 / 2);
  }
  disc(45, 139, 5, CREAM);
  disc(45, 139, 2.5f, RGB(80, 60, 100));
  stroke(30, 136, 4, 38, 136, 4, CREAM, 32);
  stroke(30, 143, 4, 38, 143, 4, CREAM, 32);
  stroke(28, 134, 1, 40, 134, 1, RGB(170, 90, 40), 32);

  // The cat, asleep when all is well.
  float sway = sinf(t / 700.0f), breath = 0.8f * sinf(t / 900.0f);
  bool asleep = mood == COMFY, closed = asleep || t % 4200 < 160;
  uint16_t stripe = RGB(200, 108, 48), inner = RGB(255, 180, 170);
  stroke(106, 146, 4, 120, 151 + sway, 4, FUR, 32);
  stroke(120, 151 + sway, 4, 124 + 3 * sway, 164, 3, stripe, 32);
  stroke(94, 130, 18 + breath, 94, 116, 12, FUR, 32);
  stroke(94, 134, 9, 94, 124, 6, CREAM, 32);
  stroke(87, 145, 4, 88, 146, 4, CREAM, 32);
  stroke(101, 145, 4, 100, 146, 4, CREAM, 32);
  float y = 98 + (asleep ? 3 + breath : 0);
  for (int side = -1; side <= 1; side += 2) {
    stroke(94 + side * 11, y - 8, 6, 94 + side * 15, y - 20, 1, FUR, 32);
    stroke(94 + side * 11, y - 9, 3, 94 + side * 14, y - 16, 0.5f, inner, 32);
  }
  stroke(89, y, 15, 99, y, 15, FUR, 32);
  for (int i = -1; i <= 1; i++) stroke(94 + i * 5, y - 14, 1, 94 + i * 5, y - (i ? 10 : 8), 0.8f, stripe, 32);
  stroke(90, y + 7, 4, 98, y + 7, 4, CREAM, 32);
  for (int side = -1; side <= 1; side += 2) {
    float x = 94 + side * 8;
    if (closed) {
      stroke(x - 3, y, 0.8f, x, y + 2, 0.8f, DARK, 32);
      stroke(x, y + 2, 0.8f, x + 3, y, 0.8f, DARK, 32);
    } else {
      disc(x, y, 3, DARK);
      disc(x + 1, y - 1, 1, CREAM);
    }
    if (asleep) { // a smile
      stroke(94, y + 6, 0.6f, 94 + side * 2.5f, y + 8, 0.6f, DARK, 32);
      stroke(94 + side * 2.5f, y + 8, 0.6f, 94 + side * 5, y + 6.5f, 0.6f, DARK, 32);
    } else stroke(94, y + 6, 0.6f, 94 + side * 3, y + 8, 0.6f, DARK, 32);
    stroke(94 + side * 11, y + 5, 0.4f, 94 + side * 19, y + 3, 0.4f, CREAM, 24);
  }
  disc(94, y + 4.5f, 1.5f, RGB(230, 110, 110));
  if (mood == HOT) stroke(94, y + 9, 2, 94, y + 11, 2, RGB(240, 110, 120), 32);
  if (mood == COLD) {
    stroke(82, 115, 4, 106, 115, 4, RGB(200, 60, 70), 32);
    stroke(102, 117, 4, 104, 131, 4, RGB(200, 60, 70), 32);
    stroke(99, 128, 1, 107, 127, 1, CREAM, 32);
  }
  if (asleep)
    for (int i = 0; i < 2; i++) {
      int rise = (t / 90 + i * 16) % 32;
      uint16_t under = fb[70 - rise][112 + rise / 4];
      lcd_text_big(110 + rise / 4, 74 - rise, 1, mix(under, CREAM, 31 - rise), "z");
    }
}

static void draw_room(void) {
  static const char *const hints[5] = {"BACK"};
  lcd_fill(0, 0, LCD_W, LCD_H, WALL);
  panel(12, 12, 118, 138, WOOD);
  for (int y = 0; y < 126; y++) lcd_fill(18, 18 + y, 106, 1, mix(RGB(24, 28, 66), RGB(112, 76, 120), y * 32 / 126));
  disc(46, 47, 12, RGB(255, 240, 200));
  disc(51, 43, 10, RGB(38, 38, 76));
  for (int x = 18; x < 124; x++) { // hills
    int h = 20 + 7 * sinf(x / 17.0f);
    lcd_fill(x, 144 - h, 1, h, RGB(52, 50, 88));
  }
  panel(4, 144, 134, 18, RGB(176, 116, 76)); // sill
  lcd_fill(18, 126, 106, 18, RGB(52, 50, 88));
  panel(4, 168, 134, 36, CARD);
  for (int i = 0; i < 2; i++) panel(140, cards[i].y, 172, 92, CARD);
  lcd_text_big(312 - 19 * 9, 206, 1, mix(WALL, SOFT, 18), "charts: last 10 min");
  button_hints(hints, SOFT);
  memcpy(bg, fb, sizeof fb);
}

static void draw_message(mood_t mood) {
  lcd_fill(12, 170, 118, 32, CARD);
  lcd_text_big(71 - 9 * (int)strlen(moods[mood].line1) / 2, 170, 1, CREAM, moods[mood].line1);
  lcd_text_big(71 - 9 * (int)strlen(moods[mood].line2) / 2, 186, 1, SOFT, moods[mood].line2);
}

static void add_point(int temp, int humidity) {
  int value[2] = {temp, humidity};
  bool full = points == POINTS;
  points -= full;
  for (int i = 0; i < 2; i++) {
    if (full) memmove(cards[i].history, cards[i].history + 1, points * sizeof *cards[i].history); // drop the oldest
    cards[i].history[points] = value[i];
  }
  points++;
}

void room_run(void) {
  uint32_t start = badge_ms(), next_read = start, read_at = start, touched = start;
  mood_t mood = LOST;
  bool dim = false;
  uint8_t pressed;
  points = 0;
  draw_room();
  do {
    uint32_t now = badge_ms();
    if ((int32_t)(now - next_read) >= 0) {
      int temp = 0, humidity = 0;
      bool ok = badge_air(&temp, &humidity);
      next_read += READ_EVERY;
      read_at = badge_ms();
      mood = ok ? next_mood(mood, temp, humidity) : LOST;
      if (ok) add_point(temp, humidity);
      draw_card(&cards[0], ok, temp);
      draw_card(&cards[1], ok, humidity);
      draw_message(mood);
    }
    draw_window(mood, (now - start) / 8); // slow motion, so that one frame per second looks calm
    lcd_flush();
    int left, wait;
    do { // until the next frame
      uint32_t t = badge_ms() - read_at;
      bool lit = mood != COMFY && t < BREATH;
      float glow = lit ? sinf(t * 3.14159f / BREATH) : 0;
      const uint8_t *led = moods[mood].led;
      glow *= glow; // starts and ends gently
      leds_all(led[0] * glow + 0.5f, led[1] * glow + 0.5f, led[2] * glow + 0.5f);
      left = FRAME_EVERY - (int)(badge_ms() - now);
      wait = lit && left > BREATH_STEP ? BREATH_STEP : left > 0 ? left : 0;
      pressed = badge_idle(wait);
    } while (!pressed && left > wait);
    if (pressed) touched = badge_ms();
    if (dim != (badge_ms() - touched >= BRIGHT_FOR)) {
      dim = !dim;
      badge_backlight(dim ? DIM : 100);
    }
  } while (!(pressed & BTN_MENU));
  badge_backlight(100);
}
