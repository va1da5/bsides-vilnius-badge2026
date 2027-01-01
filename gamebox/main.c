// Badge game box: welcome animation, then the game menu.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include <stdlib.h>
#include <string.h>

#define WHITE RGB(255, 255, 255)
#define HORIZON 140

void leds_rainbow(int phase) {
  led_rgb_t leds[LED_COUNT];
  for (int i = 0; i < LED_COUNT; i++) {
    uint8_t c[3];
    hsv(phase + i * 256 / LED_COUNT, 255, 28, c);
    leds[i] = (led_rgb_t){c[0], c[1], c[2]};
  }
  badge_leds(leds);
}

void leds_all(uint8_t r, uint8_t g, uint8_t b) {
  led_rgb_t leds[LED_COUNT];
  for (int i = 0; i < LED_COUNT; i++) leds[i] = (led_rgb_t){r, g, b};
  badge_leds(leds);
}

void button_hints(const char *const labels[5], uint16_t color) {
  for (int i = 0; i < 5; i++)
    if (labels[i]) lcd_text_big(5 + i * 62 + (62 - 9 * (int)strlen(labels[i])) / 2, 222, 1, color, labels[i]);
}

static void stars(int count, int height, int t) {
  uint32_t r = 12345;
  for (int i = 0; i < count; i++) {
    r = r * 1664525 + 1013904223;
    int x = (r >> 8) % LCD_W, y = (r >> 18) % height;
    int glow = (t / 8 + i * 37) % 64; // twinkle: up and down again
    lcd_pixel(x, y, mix(fb[y][x], WHITE, glow < 32 ? glow : 63 - glow));
  }
}

// Falls in, then bounces twice. t and the result run from 0 to 1.
static float bounce(float t) {
  if (t >= 1) return 1;
  if (t < 0.5f) return 4 * t * t;
  if (t < 0.8f) { t = (t - 0.65f) / 0.15f; return 0.8f + 0.2f * t * t; }
  t = (t - 0.9f) / 0.1f;
  return 0.93f + 0.07f * t * t;
}

static void splash_draw(int t) {
  // Sunset sky with a striped sun rising behind the title.
  for (int y = 0; y < HORIZON; y++) lcd_fill(0, y, LCD_W, 1, mix(RGB(20, 0, 60), RGB(230, 40, 120), y * 32 / HORIZON));
  stars(50, HORIZON - 40, t);
  int sun = t < 1500 ? HORIZON + 60 - 90 * t / 1500 : HORIZON - 30;
  for (int y = -60; y <= 60 && sun + y < HORIZON; y++) {
    if (y > 0 && y % 12 < y / 10) continue;
    int half = 60;
    while (half * half + y * y > 3600) half--;
    lcd_fill(LCD_W / 2 - half, sun + y, 2 * half, 1, mix(RGB(255, 240, 60), RGB(255, 50, 130), (y + 60) * 32 / 120));
  }
  // Neon floor rushing towards the viewer.
  lcd_fill(0, HORIZON, LCD_W, LCD_H - HORIZON, RGB(16, 0, 40));
  uint16_t neon = hue(t / 20 + 120, 255, 255);
  for (int y = HORIZON; y < LCD_H; y++)
    for (int i = -12; i <= 12; i++) lcd_pixel(LCD_W / 2 + i * (y - HORIZON + 12) / 2, y, mix(neon, 0, 14));
  for (int k = 0; k < 8; k++) {
    int z = k * 100 + t / 4 % 100;
    lcd_fill(0, HORIZON + z * z / 6400, LCD_W, 1 + k / 5, neon);
  }
  // Letters drop in one after another.
  static const char title[] = "BSIDES";
  for (int i = 0; title[i]; i++) {
    char c[2] = {title[i]};
    float p = (t - 300 - i * 150) / 900.0f;
    if (p <= 0) continue;
    int x = 27 + i * 45, y = -80 + (int)(bounce(p) * 108);
    lcd_text_big(x + 4, y + 4, 5, RGB(20, 0, 40), c);
    lcd_text_big(x, y, 5, hue(t / 8 + i * 24, 170, 255), c);
  }
  if (t > 2000) {
    int x = t < 2400 ? LCD_W - (t - 2000) * (LCD_W - 53) / 400 : 53;
    lcd_text_big(x + 3, 153, 3, RGB(20, 0, 40), "GAME BOX");
    lcd_text_big(x, 150, 3, WHITE, "GAME BOX");
  }
  if (t > 2600) lcd_text_big(79, 212, 1, RGB(255, 240, 60), "Welcome to Vilnius!");
}

static void splash(void) {
  uint32_t start = badge_ms();
  int t;
  while ((t = badge_ms() - start) < 5000) {
    splash_draw(t);
    leds_rainbow(t / 3);
    if (badge_frame()) return; // any button skips
  }
}

static void maze_icon(int x, int y) {
  lcd_fill(x, y, 46, 46, RGB(30, 60, 140));
  lcd_fill(x, y, 46, 4, RGB(255, 170, 40));
  lcd_fill(x, y + 14, 30, 4, RGB(255, 170, 40));
  lcd_fill(x + 16, y + 28, 30, 4, RGB(255, 170, 40));
  lcd_fill(x, y + 42, 46, 4, RGB(255, 170, 40));
  lcd_disc(x + 9, y + 23, 4, 0);
  lcd_disc(x + 37, y + 22, 4, WHITE);
}

static void bunny_icon(int x, int y) {
  lcd_fill(x, y, 46, 46, RGB(110, 200, 80));
  lcd_fill(x, y + 36, 46, 10, RGB(72, 74, 90));
  for (int i = 0; i < 2; i++) {
    lcd_fill(x + 14 + i * 11, y + 4, 7, 16, WHITE);
    lcd_fill(x + 16 + i * 11, y + 7, 3, 12, RGB(255, 140, 170));
    lcd_fill(x + 15 + i * 12, y + 23, 4, 5, RGB(20, 20, 40));
  }
  lcd_fill(x + 10, y + 18, 26, 5, WHITE);
  lcd_fill(x + 10, y + 28, 26, 8, WHITE);
  lcd_fill(x + 10, y + 23, 5, 5, WHITE);
  lcd_fill(x + 19, y + 23, 8, 5, WHITE);
  lcd_fill(x + 31, y + 23, 5, 5, WHITE);
  lcd_fill(x + 21, y + 28, 4, 3, RGB(255, 140, 170));
}

static void blackjack_icon(int x, int y) {
  lcd_fill(x, y, 46, 46, RGB(24, 112, 64));
  lcd_fill(x + 5, y + 4, 22, 32, RGB(208, 32, 56));
  lcd_fill(x + 7, y + 6, 18, 28, RGB(248, 200, 72));
  lcd_fill(x + 17, y + 9, 24, 33, RGB(20, 10, 24));
  lcd_fill(x + 18, y + 10, 22, 31, RGB(248, 240, 216));
  for (int i = 0; i < 8; i++) lcd_fill(x + 28 - i, y + 14 + i, 2 * i + 2, 1, RGB(20, 10, 24)); // ace of spades
  lcd_disc(x + 25, y + 24, 4, RGB(20, 10, 24));
  lcd_disc(x + 32, y + 24, 4, RGB(20, 10, 24));
  lcd_fill(x + 28, y + 24, 2, 11, RGB(20, 10, 24));
  lcd_fill(x + 26, y + 34, 6, 2, RGB(20, 10, 24));
}

static void moon_icon(int x, int y) {
  lcd_fill(x, y, 46, 46, RGB(12, 12, 28));
  for (int i = 0; i < 46; i++) { // cave walls
    int w = 4 + (i * 7 / 5 + i / 9 * 5) % 9;
    lcd_fill(x, y + i, w, 1, RGB(56, 56, 88));
    lcd_fill(x + w, y + i, 1, 1, RGB(168, 168, 208));
    lcd_fill(x + 45 - w, y + i, w + 1, 1, RGB(56, 56, 88));
    lcd_fill(x + 44 - w, y + i, 1, 1, RGB(168, 168, 208));
  }
  lcd_disc(x + 23, y + 17, 6, RGB(96, 224, 240));
  lcd_fill(x + 14, y + 17, 18, 7, WHITE);
  lcd_fill(x + 14, y + 17, 18, 3, RGB(232, 48, 56));
  for (int i = 0; i < 9; i++) { // flames at 45 degrees
    lcd_fill(x + 14 - i / 2, y + 25 + i, 5 - i / 2, 1, RGB(255, 144, 32));
    lcd_fill(x + 27 + i, y + 25 + i, 5 - i / 2, 1, RGB(255, 144, 32));
  }
}

static void hover_icon(int x, int y) {
  for (int i = 0; i < 24; i++) lcd_fill(x, y + i, 46, 1, mix(RGB(88, 80, 208), RGB(255, 168, 160), i * 32 / 24));
  lcd_disc(x + 33, y + 14, 7, RGB(255, 244, 176));
  lcd_fill(x, y + 24, 46, 22, RGB(56, 188, 164));
  for (int i = 0; i < 22; i++) { // road
    lcd_fill(x + 21 - i, y + 24 + i, 4 + 2 * i, 1, RGB(255, 80, 168));
    lcd_fill(x + 22 - i, y + 24 + i, 2 + 2 * i, 1, RGB(80, 64, 140));
  }
  for (int i = 0; i < 7; i++) lcd_fill(x + 18 - i, y + 27 + i, 10 + 2 * i, 1, i < 4 ? RGB(56, 88, 176) : RGB(255, 96, 72));
  for (int i = 0; i < 2; i++) { // engine pods
    lcd_fill(x + 7 + i * 25, y + 31, 7, 8, RGB(236, 228, 255));
    lcd_disc(x + 10 + i * 25, y + 35, 2, RGB(96, 240, 255));
  }
}

static void dot(int cx, int cy, int r, uint16_t color) { // rounder than lcd_disc(), which has a point on each side
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r + r / 2) lcd_pixel(cx + x, cy + y, color);
}

static void owl_icon(int x, int y) { // the title's sun wheel
  static const uint16_t seeds[] = {RGB(255, 190, 40), RGB(56, 176, 248), RGB(240, 72, 60), RGB(84, 208, 76), RGB(160, 88, 236)};
  static const int8_t ring[5][2] = {{0, -18}, {10, -15}, {17, -6}, {17, 5}, {11, 14}}; // half of the seeds
  const uint16_t stone = RGB(130, 146, 176), brass = RGB(226, 168, 76), dark = RGB(20, 24, 38);
  lcd_fill(x, y, 46, 46, RGB(24, 30, 52));
  dot(x + 23, y + 23, 22, RGB(144, 157, 184));
  dot(x + 23, y + 23, 21, RGB(86, 97, 120));
  for (int i = 0; i < 9; i++) dot(x + 23 + (i < 5 ? ring[i][0] : -ring[i - 4][0]), y + 23 + ring[i < 5 ? i : i - 4][1], 3, seeds[i * 3 % 5]);
  dot(x + 23, y + 23, 15, RGB(144, 157, 184));
  dot(x + 23, y + 23, 14, dark);
  lcd_fill(x + 12, y + 18, 23, 12, stone); // the face, in steps
  lcd_fill(x + 14, y + 29, 19, 4, stone);
  lcd_fill(x + 18, y + 32, 11, 3, stone);
  lcd_fill(x + 21, y + 17, 5, 4, brass);
  for (int i = 0; i < 2; i++) {
    lcd_fill(x + (i ? 30 : 12), y + 12, 5, 8, stone);
    lcd_fill(x + (i ? 32 : 13), y + 13, 2, 5, brass);
    dot(x + 17 + i * 12, y + 23, 6, dark);
    dot(x + 17 + i * 12, y + 23, 5, RGB(204, 214, 236));
    dot(x + 17 + i * 12, y + 23, 4, RGB(255, 192, 72));
    dot(x + 17 + i * 12, y + 23, 2, dark);
    lcd_pixel(x + 16 + i * 12, y + 22, WHITE);
  }
  for (int i = 0; i < 6; i++) lcd_fill(x + 21 + i / 2, y + 24 + i, 5 - i / 2 * 2, 1, brass);
  lcd_fill(x + 19, y + 32, 9, 1, brass);
}

static void aether_icon(int x, int y) {
  lcd_fill(x, y, 46, 46, RGB(34, 42, 56));
  for (int i = 11; i < 46; i += 12) {
    lcd_fill(x + i, y, 1, 46, RGB(25, 32, 43));
    lcd_fill(x, y + i, 46, 1, RGB(25, 32, 43));
  }
  lcd_fill(x + 24, y + 30, 22, 16, RGB(11, 14, 20)); // the void, and a wall with its face
  lcd_fill(x + 24, y + 30, 22, 1, RGB(75, 91, 115));
  lcd_fill(x, y, 46, 7, RGB(75, 91, 115));
  lcd_fill(x, y, 46, 1, RGB(112, 133, 163));
  lcd_fill(x, y + 7, 46, 4, RGB(28, 34, 46));
  for (int i = 0; i < 5; i++) dot(x + 6 + i * 3, y + 39 - i * 3, 1 + i, mix(RGB(34, 42, 56), RGB(0, 240, 255), 4 + i * 4)); // trail
  dot(x + 26, y + 25, 9, RGB(8, 12, 18));
  dot(x + 24, y + 22, 9, RGB(0, 70, 80));
  dot(x + 24, y + 22, 8, RGB(0, 240, 255));
  dot(x + 23, y + 20, 5, RGB(115, 247, 255));
  dot(x + 22, y + 18, 2, WHITE);
}

static void patch_icon(int x, int y) { // the padlock on its board, above two flippers
  const uint16_t pink = RGB(255, 61, 127), cyan = RGB(47, 230, 208);
  lcd_fill(x, y, 46, 46, RGB(12, 26, 54));
  lcd_fill(x, y, 46, 2, RGB(180, 203, 232));
  lcd_fill(x, y, 2, 46, RGB(180, 203, 232));
  lcd_fill(x + 44, y, 2, 46, RGB(180, 203, 232));
  for (int i = 0; i < 4; i++) lcd_fill(x + 5 + i * 10, y + 16, 6, 2, RGB(150, 40, 90)); // a broken trace
  dot(x + 23, y + 11, 7, RGB(255, 160, 190));
  dot(x + 23, y + 11, 4, RGB(12, 26, 54));
  lcd_fill(x + 14, y + 12, 19, 14, pink);
  lcd_fill(x + 22, y + 16, 3, 6, RGB(40, 8, 24));
  for (int i = 0; i < 12; i++) {
    lcd_fill(x + 7 + i, y + 33 + i / 2, 2, 4, cyan);
    lcd_fill(x + 37 - i, y + 33 + i / 2, 2, 4, cyan);
  }
  dot(x + 29, y + 31, 2, WHITE);
}

static void room_icon(int x, int y) {
  lcd_fill(x, y, 46, 46, RGB(74, 46, 48));
  for (int i = 0; i < 3; i++) lcd_fill(x + 12 + i * 7 + i % 2, y + 6 + i % 2 * 3, 2, 8, RGB(214, 178, 156)); // steam
  lcd_disc(x + 33, y + 28, 7, RGB(255, 236, 210));
  lcd_disc(x + 33, y + 28, 4, RGB(74, 46, 48));
  lcd_fill(x + 8, y + 19, 24, 20, RGB(255, 236, 210));
  lcd_fill(x + 10, y + 19, 20, 3, RGB(170, 90, 40));
  lcd_disc(x + 17, y + 28, 3, RGB(224, 70, 80));
  lcd_disc(x + 22, y + 28, 3, RGB(224, 70, 80));
  for (int i = 0; i < 6; i++) lcd_fill(x + 14 + i, y + 30 + i, 12 - 2 * i, 1, RGB(224, 70, 80));
}

static void test_icon(int x, int y) {
  static const uint8_t hues[] = {0, 43, 85, 128, 170};
  for (int i = 0; i < 5; i++) lcd_fill(x + i * 9, y + 4 + i * 3, 8, 38 - i * 3, hue(hues[i], 220, 255));
}

static const struct {
  const char *name, *about;
  void (*icon)(int x, int y);
  void (*run)(void);
} games[] = {
  {"BUNNY RUN", "Hop far, beware of cars", bunny_icon, bunny_run},
  {"OWLWELL", "Burst the rolling seeds", owl_icon, owlwell_run},
  {"AETHER ORB", "Tilt, hop, brake, escape", aether_icon, aether_run},
  {"PATCH NIGHT", "Pinball for the on-call", patch_icon, patch_run},
  {"BLACKJACK", "Beat the masked jester", blackjack_icon, blackjack_run},
  {"HOVER HAVOC", "Race across alien worlds", hover_icon, hover_run},
  {"MOON CAVE", "Two thrusters, no brakes", moon_icon, moon_run},
  {"TILT MAZE", "Roll it! Mind the holes", maze_icon, maze_run},
  {"COSY ROOM", "Temperature and humidity", room_icon, room_run},
  {"SELF TEST", "Check the badge hardware", test_icon, selftest_run},
};
#define GAME_COUNT ((int)(sizeof games / sizeof *games))

static int battery_mv; // 0 = unknown
static bool charging;

static void battery_update(void) {
  int mv = badge_battery(&charging);
  if (!mv || abs(mv - battery_mv) > 30) battery_mv = mv; // noise must not make the bars flicker
}

// Voltage only hints at the charge left, so four bars rather than a percentage. It reads high while charging.
static int battery_bars(int mv) { return (mv >= 3550) + (mv >= 3700) + (mv >= 3800) + (mv >= 3950); }

static void battery_icon(int x, int y) {
  if (!battery_mv) return;
  int bars = battery_bars(battery_mv);
  uint16_t frame = bars || charging ? WHITE : RGB(255, 60, 60);
  lcd_fill(x, y, 26, 14, frame);
  lcd_fill(x + 26, y + 4, 3, 6, frame);
  lcd_fill(x + 2, y + 2, 22, 10, RGB(20, 0, 40));
  for (int i = 0; i < bars; i++) lcd_fill(x + 3 + i * 5, y + 3, 4, 8, bars > 1 ? RGB(80, 220, 100) : RGB(255, 170, 40));
  if (!charging) return;
  for (int edge = 1; edge >= 0; edge--) // lightning bolt with a dark outline
    for (int i = 0; i < 12; i++) {
      int left = i < 7 ? 14 - i : 18 - i, width = i < 5 ? 4 : i < 7 ? 9 - (i - 5) : 12 - i;
      lcd_fill(x + left - edge, y + 1 + i - edge, width + 2 * edge, 1 + 2 * edge, edge ? RGB(20, 0, 40) : RGB(255, 240, 60));
    }
}

static void menu_draw(int selected, int t) {
  static const char *const hints[5] = {[4] = "PLAY"};
  for (int y = 0; y < LCD_H; y++) lcd_fill(0, y, LCD_W, 1, mix(RGB(10, 10, 50), RGB(70, 10, 90), y * 32 / LCD_H));
  stars(40, LCD_H, t);
  battery_icon(22, 222);
  int first = selected ? selected - 1 : 0; // three cards fit
  if (first > GAME_COUNT - 3) first = GAME_COUNT - 3;
  for (int i = 0; i < GAME_COUNT; i++) lcd_disc(315, 67 + i * 12, i == selected ? 3 : 1, WHITE);
  for (int i = first; i < first + 3; i++) {
    int x = 10, y = 6 + (i - first) * 70;
    bool on = i == selected;
    if (on)
      for (int k = 0; k < 300; k += 10) { // rainbow frame running around the card
        lcd_fill(x + k, y - 3, 10, 68, hue(k / 2 + t / 6, 230, 255));
      }
    lcd_fill(x + 3, y, 294, 62, on ? RGB(50, 30, 110) : RGB(28, 20, 66));
    games[i].icon(x + 11, y + 8);
    lcd_text_big(x + 68, y + 8, 2, on ? WHITE : RGB(150, 140, 180), games[i].name);
    // 24 characters fit beside the icon.
    lcd_text_big(x + 68, y + 41, 1, on ? RGB(255, 220, 90) : RGB(120, 110, 150), games[i].about);
  }
  button_hints(hints, RGB(200, 200, 255));
  for (int i = -6; i <= 6; i++) { // carets above UP and DOWN; the font has none that points down
    lcd_fill(97 + i, 226 + abs(i), 2, 2, RGB(200, 200, 255));
    lcd_fill(159 + i, 232 - abs(i), 2, 2, RGB(200, 200, 255));
  }
}

int main(void) {
  badge_init();
  splash();
  int selected = 0, second = -1;
  while (1) {
    int t = badge_ms() % 1000000;
    if (t / 1000 != second) {
      second = t / 1000;
      battery_update();
      badge_addon_text("BSIDES");
    }
    menu_draw(selected, t);
    leds_rainbow(t / 12);
    uint8_t pressed = badge_frame();
    if (pressed & BTN_UP) selected = (selected + GAME_COUNT - 1) % GAME_COUNT;
    if (pressed & BTN_DOWN) selected = (selected + 1) % GAME_COUNT;
    if (pressed & BTN_RIGHT) games[selected].run();
  }
}
