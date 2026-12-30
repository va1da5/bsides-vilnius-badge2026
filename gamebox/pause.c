// Holding MENU during a game: a bar fills, its first half pauses the game, its second half leaves it.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include <string.h>

#define PAUSE_MS 500 // the bar's first half
#define EXIT_MS 1000 // the whole bar

#define X 60
#define Y 86
#define W 200
#define H 68
#define BAR 176
#define WHITE RGB(255, 255, 255)
#define DARK RGB(40, 20, 90)
#define GOLD RGB(255, 220, 90)
#define RED RGB(255, 80, 80)

static uint32_t stopped; // ms spent frozen so far

uint32_t play_ms(void) { return badge_ms() - stopped; }

static void panel_draw(int filled, bool holding) {
  bool paused = filled >= PAUSE_MS;
  const char *text = !paused ? "keep holding" : holding ? "let go to pause" : "any arrow: go on";
  int w = BAR * filled / EXIT_MS, x = X + (W - BAR) / 2, half = BAR / 2;
  lcd_fill(X, Y, W, H, WHITE);
  lcd_fill(X + 3, Y + 3, W - 6, H - 6, DARK);
  lcd_text_big(x + (half - 5 * 9) / 2, Y + 5, 1, paused ? GOLD : WHITE, "PAUSE");
  lcd_text_big(x + half + (half - 4 * 9) / 2, Y + 5, 1, RED, "EXIT");
  lcd_fill(x, Y + 24, BAR, 16, RGB(16, 8, 40));
  lcd_fill(x, Y + 24, w < half ? w : half, 16, GOLD);
  if (w > half) lcd_fill(x + half, Y + 24, w - half, 16, RED);
  lcd_fill(x + half - 1, Y + 22, 2, 20, WHITE);
  lcd_text_big(X + (W - 9 * (int)strlen(text)) / 2, Y + 45, 1, WHITE, text);
}

// The game stands still while this waits, from the moment MENU goes down.
static uint8_t menu_held(uint8_t pressed) {
  static uint16_t under[H][W]; // Tilt Maze redraws only what moves, so put back what the panel covered
  uint32_t start = badge_ms(), last = start;
  int filled = 0;
  for (int y = 0; y < H; y++) memcpy(under[y], &fb[Y + y][X], sizeof under[y]);
  while (1) {
    bool holding = badge_buttons() & BTN_MENU;
    panel_draw(filled, holding);
    uint8_t now = badge_frame();
    uint32_t t = badge_ms();
    if (badge_buttons() & BTN_MENU) {
      filled += t - last;
      if (filled >= EXIT_MS) { pressed = BTN_EXIT; break; }
    } else if (filled < PAUSE_MS) {
      pressed |= now | BTN_MENU; // a click
      break;
    } else {
      filled = PAUSE_MS; // paused; holding MENU again fills the second half
      if (now & ~BTN_MENU) { pressed = 0; break; }
    }
    last = t;
  }
  for (int y = 0; y < H; y++) memcpy(&fb[Y + y][X], under[y], sizeof under[y]);
  stopped += badge_ms() - start;
  return pressed;
}

uint8_t play_frame(void) {
  uint8_t pressed = badge_frame();
  return (pressed | badge_buttons()) & BTN_MENU ? menu_held(pressed) : pressed;
}
