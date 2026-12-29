// Blackjack against a masked jester. A port of the TypeScript game in bsides2026-badge-games-sandbox, whose DESIGN.md
// explains the rules and timings. Everything animated follows game_ms, which runs faster while the player is impatient.
#include "badge.h"
#include "font.h"
#include "games.h"
#include "lcd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define WHITE RGB(255, 255, 255)
#define GOLD RGB(248, 200, 72)
#define DARK_GOLD RGB(152, 96, 24)
#define INK RGB(20, 10, 24)
#define RED RGB(208, 32, 56)
#define PURPLE RGB(104, 48, 168)
#define CREAM RGB(248, 240, 216)
#define TEAL RGB(24, 144, 144)
#define KEY RGB(248, 0, 248) // transparent in the card sprite

#define MIN_BET 10 // bets are multiples of this, which keeps 3:2 whole
#define MAX_BET 200
#define START_CHIPS 100
#define RESHUFFLE_BELOW 20 // more than one round can ever use
#define MAX_HAND 12        // 11 cards at most make 21

#define CARD_W 34
#define CARD_H 46
#define CARD_BACK -1
#define RAIL_Y 86
#define DECK_X 276
#define DECK_Y 100
#define DEALER_Y 99
#define PLAYER_Y 169
#define HAND_X 165 // middle of both hands
#define SPOT_X 36  // the bet circle
#define SPOT_Y 197
#define TRAY_X 40  // where the player's chips are counted
#define TRAY_Y 12
#define REST_X 224 // the dealing hand
#define REST_Y 86
#define CONFETTI 60

typedef enum { CALM, SMUG, NERVOUS, SHOCKED, LAUGH, SULK } mood_t;
typedef enum { WARM, CHASE, WIN, LOSS, PUSH, RAINBOW } lights_t;

// A card is 0 to 51: rank = card % 13 (0 = ace, 12 = king), suit = card / 13.
// turn: 0 = back, 1 = face, between = flipping. lift = height above the table.
typedef struct { int card; float x, y, turn, lift; bool moving; } card_t;
typedef struct { card_t cards[MAX_HAND]; int count; } hand_t;
typedef struct { int amount; float x, y; int drop; } pile_t;

// What the jester says. The bubble fits 3 rows of 11 characters; / starts a new row.
typedef enum { SAY_HELLO, SAY_BET, SAY_DEAL, SAY_SMUG, SAY_NERVOUS, SAY_DOUBLE, SAY_BUST, SAY_LOSE, SAY_WIN, SAY_BLACKJACK, SAY_PUSH, SAY_SHUFFLE, SAY_BROKE, SAY_GIFT } topic_t;
static const char *const lines[][13] = { // each list ends with a null
  [SAY_HELLO] = {
    "WELCOME TO/MY TABLE!", "A NEW FOOL!/SIT DOWN!", "AH, FRESH/CHIPS!", "NICE BADGE./NICE PURSE?", "I SMELL/BEGINNER.",
  },
  [SAY_BET] = { // while the player hesitates
    "FEELING/LUCKY?", "DARE TO/RAISE?", "MY HAT HAS/MORE NERVE.", "I AGE WELL./YOU DO NOT.", "BET LIKE/NOBODY IS/WATCHING.",
    "CHIPS, NOT/CRISPS. PUT/THEM DOWN.", "YOUR LUCK/RETURNED/ERROR 404.", "MY MASK IS/BORED TOO.", "EVEN DNS IS/FASTER THAN/YOU.",
    "IS YOUR PIN/ALSO 1234?", "I TAKE/CHIPS, NOT/EXCUSES.", "I CAN COUNT/TO 21. CAN/YOU?",
  },
  [SAY_DEAL] = {
    "HERE WE GO!", "WATCH MY/HANDS...", "NO TRICKS!/PROMISE.", "SHUFFLED BY/A TRUSTED/FOOL.", "CARDS UP,/HOPES DOWN.",
    "ENCRYPTED/WITH ROT13.",
  },
  [SAY_SMUG] = { // the dealer is ahead
    "OH DEAR,/OH DEAR...", "NEED A/HANKY?", "I HAVE SEEN/BETTER ON A/CLOCK.", "THAT HAND/NEEDS A/PATCH.", "PRAY TO THE/RNG GODS.",
    "HIT? STAND?/CRY?",
  },
  [SAY_NERVOUS] = { // the player has 20
    "HMM...", "LUCKY/GUESS!", "IS IT HOT/IN HERE?", "ARE YOU/COUNTING/CARDS?", "I DEALT/THAT?!",
  },
  [SAY_DOUBLE] = {
    "BOLD MOVE!", "OOH, BRAVE!", "TWICE THE/TEARS!", "SUDO BET/MORE? OK!", "DOUBLE THE/FOOL!",
  },
  [SAY_BUST] = {
    "TOO MANY!/HA HA HA!", "BOOM!/HA HA!", "BUFFER/OVERFLOW!", "IT IS 21,/NOT 31!", "MATHS IS/HARD, HUH?", "GREED: 1/YOU: 0",
    "STACK/SMASHING/DETECTED!", "AND THEY/CALL ME THE/FOOL!",
  },
  [SAY_LOSE] = {
    "MINE NOW!", "THE HOUSE/THANKS YOU", "YOU GOT/PWNED!", "NEW BELLS/FOR MY HAT!", "TRY/SOLITAIRE.", "SKILL/ISSUE.", "CHIPS/EXFILTRATED",
    "BEATEN BY A/MAN IN/TIGHTS!",
  },
  [SAY_WIN] = {
    "BAH! TAKE/IT...", "BEGINNERS/LUCK!", "EVEN A DEAD/CLOCK WINS/SOMETIMES.", "ENJOY IT./IT IS A/LOAN.", "I LET YOU/WIN. YES.",
    "FINE. NOW/DO IT AGAIN", "I DEMAND A/RECOUNT!",
  },
  [SAY_BLACKJACK] = {
    "WHAT?!/HOW?!", "WHO SAW/THAT?!", "ZERO-DAY!/THAT IS A/ZERO-DAY!", "CHECK THOSE/SLEEVES!", "MY BELLS!/MY POOR/BELLS!",
  },
  [SAY_PUSH] = {
    "A TIE?/HOW DULL.", "NOBODY/WINS. I/HATE THAT.", "WE ARE BOTH/FOOLS, THEN",
  },
  [SAY_SHUFFLE] = {
    "SHUFFLE/TIME!", "ROTATING/THE KEYS...", "MIXING UP/YOUR FATE.",
  },
  [SAY_BROKE] = {
    "BROKE!/HA HA HA!", "WALLET NOT/FOUND!", "SOLD YOUR/BADGE YET?",
  },
  [SAY_GIFT] = {
    "HERE, 100/ON ME.", "TAKE 100./I AM BORED.", "PITY CHIPS!/DO NOT CRY.",
  },
};

// ---- Rules ----

// Best total of the cards lying face up, or of all; one ace counts 11 when that does not bust.
static int hand_total(const hand_t *h, bool all) {
  int total = 0;
  bool ace = false;
  for (int i = 0; i < h->count; i++) {
    if (!all && (h->cards[i].moving || h->cards[i].turn != 1)) continue;
    int rank = h->cards[i].card % 13;
    total += rank < 9 ? rank + 1 : 10;
    ace |= rank == 0;
  }
  return ace && total <= 11 ? total + 10 : total;
}

static bool is_blackjack(const hand_t *h) { return h->count == 2 && hand_total(h, true) == 21; }

// Chips handed back at the end, stake included: 0 = lost, bet = tie.
static int payout(int bet, const hand_t *player, const hand_t *dealer) {
  int p = hand_total(player, true), d = hand_total(dealer, true);
  if (p > 21) return 0;
  if (is_blackjack(player) != is_blackjack(dealer)) return is_blackjack(player) ? bet * 5 / 2 : 0;
  if (d > 21 || p > d) return bet * 2;
  return p == d ? bet : 0;
}

static int max_bet(int chips) { return chips > MAX_BET ? MAX_BET : chips - chips % MIN_BET; }

// ---- Shapes, built from horizontal runs because those are cheap ----

static int nearest(float v) { return floorf(v + 0.5f); }
static float clamp(float v, float lo, float hi) { return fmaxf(lo, fminf(hi, v)); }

static void ellipse(float cx, float cy, float rx, float ry, uint16_t color) {
  int x = nearest(cx), y = nearest(cy);
  float flat = 1 / (ry * ry + 0.01f);
  for (int r = -(int)ry; r <= ry; r++) {
    int w = rx * sqrtf(1 - r * r * flat) + 0.5f;
    lcd_fill(x - w, y + r, 2 * w + 1, 1, color);
  }
}

// Curve from 0 to 2, pulled towards 1, with the radius going from ra to rb.
static void curve(float x0, float y0, float x1, float y1, float x2, float y2, float ra, float rb, uint16_t color) {
  float length = fabsf(x1 - x0) + fabsf(y1 - y0) + fabsf(x2 - x1) + fabsf(y2 - y1);
  int steps = fmaxf(2, ceilf(length / fmaxf(1, fminf(ra, rb) * 1.2f)));
  for (int i = 0; i <= steps; i++) {
    float t = (float)i / steps, u = 1 - t, r = ra + (rb - ra) * t;
    ellipse(u * u * x0 + 2 * u * t * x1 + t * t * x2, u * u * y0 + 2 * u * t * y1 + t * t * y2, r, r, color);
  }
}

static void text_shadow(int x, int y, int scale, uint16_t color, const char *s) {
  lcd_text_big(x + scale, y + scale, scale, INK, s);
  lcd_text_big(x, y, scale, color, s);
}

static void panel(int x, int y, int w, int h, uint16_t border, uint16_t fill) {
  lcd_fill(x + 1, y, w - 2, h, border);
  lcd_fill(x, y + 1, w, h - 2, border);
  lcd_fill(x + 1, y + 1, w - 2, h - 2, fill);
}

// ---- Table: drawn once into bg ----

// a to b in few steps with a 16-bit style dither between them.
static uint16_t dither(int x, int y, uint16_t a, uint16_t b, float t) {
  static const uint8_t bayer[] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  int step = clamp(t, 0, 1) * 8 + bayer[(y & 3) * 4 + (x & 3)] / 16.0f;
  return mix(a, b, (step > 8 ? 8 : step) * 4);
}

#define FACE_TOP -22
#define FACE_BOTTOM 33
static int8_t face_width[FACE_BOTTOM - FACE_TOP + 1]; // half the width of the mask in each row

static void draw_table(void) {
  for (int y = 0; y < LCD_H; y++)
    for (int x = 0; x < LCD_W; x++) {
      uint16_t color;
      if (y < RAIL_Y) {
        float edge = 66 - 22 * sinf((float)y / RAIL_Y * 2.6f); // the curtains are tied back
        int side = x < LCD_W - 1 - x ? x : LCD_W - 1 - x;
        if (side < edge) color = dither(x, y, RGB(168, 24, 48), RGB(56, 4, 28), 0.5f + 0.5f * sinf(side * 40 / (edge + 14)) + y / 400.0f);
        else if (side < edge + 2) color = DARK_GOLD;
        else {
          color = dither(x, y, RGB(152, 80, 56), RGB(32, 12, 40), hypotf(x - 160, (y - 40) * 1.2f) / 105);
          if ((x + y) % 24 == 0 || (x - y + 240) % 24 == 0) color = mix(color, INK, 8);
        }
      } else if (y < RAIL_Y + 10) {
        float grain = sinf(x * 0.11f + sinf(x * 0.031f) * 4 + y) * 0.2f;
        color = dither(x, y, RGB(184, 104, 48), RGB(72, 32, 24), (y - RAIL_Y) / 10.0f + grain);
        if (y == RAIL_Y) color = RGB(232, 168, 96);
        if (y == RAIL_Y + 9) color = INK;
      } else color = dither(x, y, RGB(24, 128, 72), RGB(8, 48, 40), hypotf(x - 160, (y - 150) * 1.4f) / 190);
      fb[y][x] = color;
    }
  // The jester's shoulders stay still, so they belong to the background.
  for (int y = 70; y < RAIL_Y; y++) {
    int w = 30 + (int)sqrtf((y - 70) * 60);
    lcd_fill(160 - w - 1, y, 2 * w + 3, 1, INK);
    lcd_fill(160 - w, y, w, 1, y < 74 ? RGB(240, 72, 88) : RED);
    lcd_fill(160, y, w, 1, y < 74 ? RGB(144, 88, 208) : PURPLE);
  }
  for (int i = -3; i <= 3; i++) { // ruff with bells
    curve(160 + i * 6, 72, 160 + i * 9, 76, 160 + i * 11, 80 - abs(i), 6, 2.5f, INK);
    curve(160 + i * 6, 72, 160 + i * 9, 76, 160 + i * 11, 79 - abs(i), 5, 1.5f, i & 1 ? GOLD : CREAM);
  }
  uint16_t line = RGB(72, 160, 96);
  for (int x = 60; x < 260; x++) { // two arcs around the lettering
    int dip = (x - 160) * (x - 160) / 2500;
    fb[149 - dip][x] = fb[166 - dip][x] = line;
  }
  lcd_text_big(66, 148, 1, line, "BLACKJACK PAYS 3 TO 2");
  ellipse(36, 199, 28, 13, line);
  ellipse(36, 199, 26, 11, RGB(16, 88, 56));
  lcd_fill(0, 221, LCD_W, 1, DARK_GOLD);
  lcd_fill(0, 222, LCD_W, LCD_H - 222, RGB(32, 12, 32));
  memcpy(bg, fb, sizeof fb);

  for (int y = FACE_TOP; y <= FACE_BOTTOM; y++) {
    float up = (y - 2) / 40.0f, down = (y - 2) / 32.0f;
    face_width[y - FACE_TOP] = y < 2 ? 24 * sqrtf(1 - up * up) : 3 + 21 * (1 - powf(down, 2.2f));
  }
}

// ---- Jester ----

// side: -1 = left, 0 = middle, 1 = right.
static void horn(int x, int y, int side, float sway, uint16_t color, uint16_t light) {
  int x0 = x + side * 13, y0 = y - 18, x1 = x + (side ? side * 36 : -4), y1 = y - (side ? 56 : 50);
  float x2 = x + (side ? side * 46 : 14) + sway, y2 = y - (side ? 8 : 34) + fabsf(sway) * 0.4f;
  curve(x0, y0, x1, y1, x2, y2, 12, 4, INK);
  curve(x0, y0, x1, y1, x2, y2, 11, 3, color);
  curve(x0 - 3, y0 - 3, x1 - 1, y1 + 1, x2 - 1, y2 - 5, 3, 1, light);
  ellipse(x2, y2 + 5, 5, 5, INK);
  ellipse(x2, y2 + 5, 4, 4, GOLD);
  lcd_fill(x2 - 2, y2 + 3, 2, 2, WHITE);
  lcd_fill(x2 - 2, y2 + 7, 5, 1, DARK_GOLD);
}

// look_x and look_y go from -1 to 1.
static void draw_jester(int now, mood_t mood, float look_x, float look_y, bool talking) {
  int x = 160, y = 45 + nearest(sinf(now / 700.0f)); // the bridge of the nose
  if (mood == LAUGH) y += now / 90 % 2 ? 2 : -1;
  if (mood == NERVOUS) x += now / 60 % 8 == 0;
  if (mood == SULK) y += 5;
  float sway = sinf(now / (mood == LAUGH ? 90.0f : mood == SHOCKED ? 130.0f : 600.0f)) * (mood == LAUGH ? 5 : mood == SHOCKED ? 4 : 2);

  horn(x, y, 0, sway, TEAL, RGB(96, 216, 200));
  horn(x, y, -1, sway, RED, RGB(255, 112, 120));
  horn(x, y, 1, sway, PURPLE, RGB(168, 112, 232));

  for (int r = FACE_TOP; r <= FACE_BOTTOM; r++) {
    int w = face_width[r - FACE_TOP];
    lcd_fill(x - w - 1, y + r, 2 * w + 3, 1, INK);
    lcd_fill(x - w, y + r, 2 * w + 1, 1, CREAM);
    lcd_fill(x + w - w / 3, y + r, w / 3 + 1, 1, RGB(208, 184, 184));
  }
  lcd_fill(x - 2, y + FACE_BOTTOM + 1, 5, 1, INK);

  // Hat band, dipping to a point on the forehead.
  lcd_fill(x - 25, y - 23, 25, 11, RED);
  lcd_fill(x, y - 23, 26, 11, PURPLE);
  for (int i = -26; i <= 26; i++) {
    int dip = abs(i) / 2 < 7 ? 7 - abs(i) / 2 : 0;
    lcd_fill(x + i, y - 13, 1, dip, i < 0 ? RED : PURPLE);
    lcd_fill(x + i, y - 13 + dip, 1, 2, GOLD);
    lcd_fill(x + i, y - 11 + dip, 1, 1, INK);
  }
  ellipse(x, y - 13, 3, 4, DARK_GOLD);
  ellipse(x, y - 13, 2, 3, RGB(96, 232, 216));

  // Cheeks and nose.
  ellipse(x - 15, y + 10, 4, 3, RGB(240, 144, 136));
  ellipse(x + 15, y + 10, 4, 3, RGB(224, 120, 128));
  lcd_fill(x + 1, y + 2, 2, 6, RGB(208, 184, 184));
  lcd_fill(x - 2, y + 8, 5, 1, RGB(168, 136, 144));

  for (int side = -1; side <= 1; side += 2) {
    int ex = x + side * 11, ey = y + 1;
    int inner = -7, outer = -6, arch = -11; // how high the ends of the brow are
    if (mood == SMUG) { inner = -4; arch = side > 0 ? -14 : -9; }
    if (mood == NERVOUS || mood == SULK) { inner = -10; outer = -4; arch = -8; }
    if (mood == SHOCKED) { inner = -11; outer = -10; arch = -17; }
    curve(ex - side * 6, ey + inner, ex, ey + arch, ex + side * 8, ey + outer, 1.2f, 0.6f, INK);

    if (mood == LAUGH) curve(ex - 5, ey + 2, ex, ey - 6, ex + 5, ey + 2, 1, 1, INK);
    else if (now % 3700 < 130) lcd_fill(ex - 5, ey + 1, 11, 2, INK); // a blink
    else {
      int open = mood == SHOCKED ? 6 : mood == SMUG || mood == SULK ? 3 : 4, pupil = mood == SHOCKED ? 1 : 2;
      ellipse(ex, ey, 6, open, INK);
      int px = ex + nearest(look_x * 3), py = ey + nearest(look_y * (open - 2)) + (mood == SULK);
      ellipse(px, py, pupil, pupil, GOLD);
      lcd_fill(px, py - 1, 1, 1, WHITE);
    }
  }

  int my = y + 17;
  uint16_t lip = RGB(176, 24, 48);
  int open = mood == LAUGH ? 4 + now / 90 % 2 * 2 : talking && now / 110 % 2 ? 3 : 0;
  if (mood == SHOCKED) {
    ellipse(x, my + 4, 4, 6, lip);
    ellipse(x, my + 4, 3, 5, INK);
  } else if (open) {
    ellipse(x, my + 2, mood == LAUGH ? 11 : 7, open + 1, lip);
    ellipse(x, my + 2, mood == LAUGH ? 10 : 6, open, INK);
    lcd_fill(x - 6, my + 3 - open, 13, 2, WHITE);
  } else if (mood == NERVOUS) {
    for (int i = -8; i <= 8; i++) lcd_fill(x + i, my + 2 + (i + 8) / 3 % 2, 1, 2, lip);
  } else if (mood == SULK) curve(x - 10, my + 5, x, my - 6, x + 10, my + 5, 0.8f, 0.8f, lip);
  else if (mood == SMUG) curve(x - 10, my, x, my + 10, x + 10, my - 3, 0.8f, 0.8f, lip);
  else curve(x - 10, my, x, my + 7, x + 10, my, 0.8f, 0.8f, lip);
  // Moustache and goatee, like the mask on the badge's stock screen.
  for (int side = -1; side <= 1; side += 2)
    curve(x + side * 2, y + 11, x + side * 9, y + 15, x + side * 15, y + (mood == SULK ? 16 : 9), 1.4f, 0.5f, INK);
  for (int i = 0; i < 5; i++) lcd_fill(x - 2 + i / 2, y + 28 + i, 5 - i / 2 * 2, 1, INK);

  if (mood == NERVOUS) ellipse(x + 21, y - 4 + now / 60 % 24, 1, 2, RGB(96, 200, 248)); // sweat
}

// side: -1 = left, 1 = right; x, y = palm.
static void draw_arm(int side, float x, float y) {
  float sx = 160 + side * 50, sy = 84, wx = x - side * 4, wy = y - 5;
  curve(sx, sy, (sx + wx) / 2, fminf(sy, wy) - 3, wx, wy, 7, 6, INK);
  curve(sx, sy, (sx + wx) / 2, fminf(sy, wy) - 3, wx, wy, 6, 5, side < 0 ? RED : PURPLE);
  ellipse(wx, wy + 1, 7, 4, INK);
  ellipse(wx, wy + 1, 6, 3, GOLD);
  for (int i = -1; i <= 1; i++) curve(x + i * 3, y, x + i * 4, y + 3, x + i * 5, y + 7, 3.2f, 2.6f, INK);
  ellipse(x, y, 7, 5, INK);
  for (int i = -1; i <= 1; i++) curve(x + i * 3, y, x + i * 4, y + 3, x + i * 5, y + 7, 2, 1.5f, WHITE);
  ellipse(x, y, 6, 4, WHITE);
  lcd_fill(x - 2, y - 1, 1, 4, RGB(176, 168, 184));
  lcd_fill(x + 2, y - 1, 1, 4, RGB(176, 168, 184));
}

// ---- Cards ----

static const char suits[4][7][8] = { // spade, heart, club, diamond
  {"...#...", "..###..", ".#####.", "#######", "#######", "##.#.##", "..###.."},
  {".##.##.", "#######", "#######", "#######", ".#####.", "..###..", "...#..."},
  {"..###..", "..###..", "##.#.##", "#######", "##.#.##", "...#...", "..###.."},
  {"...#...", "..###..", ".#####.", "#######", ".#####.", "..###..", "...#..."},
};

// g gold, r robe, h hair, s skin, k ink, w white
static const char faces[3][17][14] = {
  { // jack
    "......rrr.ww.", "....rrrrrww..", "..rrrrrrrrr..", "..ggggggggg..", "..hhssssshh..", "..hskssksh...",
    "..hsssssssh..", "..hssrrsssh..", "...hsssssh...", ".....sss.....", "...ggsssgg...", "..rrrgggrrr..",
    ".rrrrrgrrrrr.", "rrrwrrgrrwrrr", "rrrwrrgrrwrrr", "rrrwrrgrrwrrr", "ggggggggggggg",
  },
  { // queen
    "......g......", "...g.ggg.g...", "...ggggggg...", "...grgwgrg...", "..hhhhhhhhh..", ".hhsssssssh..",
    ".hhsksssksh..", ".hhsssssssh..", ".hhsssrsssh..", ".hhhsssssh...", ".hh..sss..h..", "..rrwsssrrr..",
    ".rrrrwwrrrrr.", "rrrgrrwrrgrrr", "rrrrgrrrgrrrr", "rrrgrrwrrgrrr", "ggggggggggggg",
  },
  { // king
    "..g...g...g..", "..gg.ggg.gg..", "..ggggggggg..", "..grggwggrg..", "..hhhhhhhhh..", "..hsssssssh..",
    "..hsksssksh..", "..hsssssssh..", "..hhhhhhhhh..", "..hhhrrrhhh..", "...hhhhhhh...", ".wwwhhhhhwww.",
    ".rrwwhhhwwrr.", "rrrrwwgwwrrrr", "rrgrrrgrrrgrr", "rrrrrrgrrrrrr", "ggggggggggggg",
  },
};

static uint16_t sprite[CARD_H][CARD_W]; // the card being drawn

static void sprite_fill(int x, int y, int w, int h, uint16_t color) {
  for (int r = y; r < y + h; r++)
    for (int c = x; c < x + w; c++) sprite[r][c] = color;
}

static void sprite_suit(int x, int y, int scale, int suit, uint16_t color) {
  for (int r = 0; r < 7; r++)
    for (int c = 0; c < 7; c++)
      if (suits[suit][r][c] == '#') sprite_fill(x + c * scale, y + r * scale, scale, scale, color);
}

static void sprite_face(int face, uint16_t robe) {
  static const uint16_t hair[] = {RGB(144, 80, 32), RGB(232, 176, 64), RGB(120, 104, 104)};
  for (int r = 0; r < 17; r++)
    for (int c = 0; c < 13; c++) {
      uint16_t *p = &sprite[23 + r][16 + c];
      switch (faces[face][r][c]) {
        case 'g': *p = DARK_GOLD; break;
        case 'r': *p = robe; break;
        case 'h': *p = hair[face]; break;
        case 's': *p = RGB(240, 184, 144); break;
        case 'k': *p = INK; break;
        case 'w': *p = WHITE; break;
      }
    }
}

static void sprite_glyph(int x, uint16_t color, char ch) {
  for (int r = 0; r < 16; r++)
    for (int c = 0; c < 8; c++)
      if (font[ch - 32][r] & 0x80 >> c) sprite[r + 1][x + c] = color;
}

static void render_card(int card) {
  static int rendered = -2;
  if (card == rendered) return;
  rendered = card;
  sprite_fill(0, 0, CARD_W, CARD_H, INK);
  sprite_fill(1, 1, CARD_W - 2, CARD_H - 2, CREAM);
  if (card == CARD_BACK) {
    for (int y = 3; y < CARD_H - 3; y++)
      for (int x = 3; x < CARD_W - 3; x++) {
        int a = (x + y + 1) % 8, b = (x - y + 48) % 8;
        sprite[y][x] = a == 0 || b == 0 ? GOLD : a == 4 && b == 4 ? CREAM : (x < CARD_W / 2) == (y < CARD_H / 2) ? RED : PURPLE;
      }
  } else {
    int rank = card % 13, suit = card / 13;
    uint16_t color = suit & 1 ? RED : INK;
    sprite_fill(1, CARD_H - 3, CARD_W - 2, 2, RGB(208, 192, 176));
    if (rank == 9) {
      sprite_glyph(1, color, '1');
      sprite_glyph(8, color, '0');
    } else sprite_glyph(3, color, "A23456789 JQK"[rank]);
    sprite_suit(3, 15, 1, suit, color);
    if (rank >= 10) {
      sprite_fill(13, 15, 19, 27, RGB(232, 208, 152));
      sprite_fill(14, 16, 17, 25, RGB(255, 248, 224));
      sprite_face(rank - 10, suit & 1 ? RED : RGB(48, 64, 144));
    } else if (rank == 0) sprite_suit(11, 20, 3, suit, color);
    else sprite_suit(16, 25, 2, suit, color);
  }
  sprite[0][0] = sprite[0][CARD_W - 1] = sprite[CARD_H - 1][0] = sprite[CARD_H - 1][CARD_W - 1] = KEY;
}

static void draw_card(float x, float y, int card, float turn, float lift) {
  render_card(turn < 0.5f ? CARD_BACK : card);
  int w = fmaxf(2, nearest(CARD_W * fabsf(cosf(turn * PI))));
  int left = nearest(x) + (CARD_W - w) / 2, top = nearest(y - lift);
  int sx = left + 2 + lift / 2, sy = top + 2 + lift;
  for (int r = sy < 0 ? 0 : sy; r < sy + CARD_H && r < LCD_H; r++)
    for (int c = sx < 0 ? 0 : sx; c < sx + w && c < LCD_W; c++) {
      if (r > top && r < top + CARD_H - 1 && c >= left && c < left + w) c = left + w; // hidden under the card
      if (c < sx + w && c < LCD_W) fb[r][c] = mix(fb[r][c], 0, 14);
    }
  for (int c = 0; c < w; c++) {
    if (left + c < 0 || left + c >= LCD_W) continue;
    int from = c * CARD_W / w;
    for (int r = 0; r < CARD_H; r++)
      if (sprite[r][from] != KEY && top + r >= 0 && top + r < LCD_H) fb[top + r][left + c] = sprite[r][from];
  }
}

// ---- Chips and speech ----

static void draw_chip(float x, float y, uint16_t color, uint16_t edge) {
  ellipse(x, y + 4, 14, 6, INK);
  for (int i = 3; i >= 0; i--) ellipse(x, y + i, 13, 5, i ? mix(color, 0, 10) : color);
  for (int dx = -9; dx <= 7; dx += 8) lcd_fill(x + dx, y + (dx == -1 ? 5 : 3), 3, 3, edge);
  ellipse(x, y, 8, 3, edge);
  ellipse(x, y, 7, 2, color);
}

// x, y = middle of the lowest chip; drop = height of the top chip while it falls.
static void draw_stack(const pile_t *pile) {
  static const struct { int value; uint16_t color, edge; } chip[] = {{100, RGB(48, 40, 64), GOLD}, {50, RGB(40, 88, 208), WHITE}, {10, RED, WHITE}};
  int amount = pile->amount;
  float y = pile->y;
  for (int i = 0; i < 3; i++)
    for (; amount >= chip[i].value; y -= 5) {
      amount -= chip[i].value;
      draw_chip(pile->x, y - (amount < 10 ? pile->drop : 0), chip[i].color, chip[i].edge); // 3:2 can leave 5 over, too little for a chip
    }
}

// Speech bubble with its tail towards the jester.
static void draw_bubble(const char *line) {
  char rows[3][12] = {{0}};
  int count = 0, longest = 0;
  for (const char *s = line; *s && count < 3; count++) {
    int length = strcspn(s, "/");
    snprintf(rows[count], sizeof rows[count], "%.*s", length, s);
    if (length > longest) longest = length;
    s += length + (s[length] == '/');
  }
  for (int i = 0; i < 9; i++) lcd_fill(203 + i, 42 + i / 4 * 2 - i, 1, i + 2, INK);
  panel(210, 26, longest * 9 + 9, count * 14 + 8, INK, WHITE);
  for (int i = 0; i < 8; i++) lcd_fill(205 + i, 42 + i / 4 * 2 - i, 1, i, WHITE);
  for (int i = 0; i < count; i++) lcd_text_big(215, 29 + i * 14, 1, INK, rows[i]);
}

// ---- The game's state ----

static bool quit; // MENU was pressed: every loop below ends at once
static bool busy; // an animation runs, so the arrows speed it up
static bool fast;
static int game_ms;
static uint32_t last_ms;

static int deck[52], deck_left;
static hand_t dealer, player;
static int chips; // saved; the counter on the screen rolls towards chips_goal
static int chips_goal, chips_shown, best, bet;
static pile_t stack, prize;

static mood_t mood;
static const char *said, *last_line;
static int said_at;
static struct { float x, y; } palm; // of the dealing hand
static const char *hints[5];
static lights_t lights;
static const char *banner; // or null
static uint16_t banner_color;
static int banner_at, shake_at;
static bool betting;
static struct { float x, y, vx, vy; uint16_t color; } confetti[CONFETTI];
static int confetti_left;

static void say(topic_t topic) {
  const char *others[13];
  int count = 0;
  for (int i = 0; lines[topic][i]; i++)
    if (lines[topic][i] != last_line) others[count++] = lines[topic][i]; // never the same joke twice in a row
  said = last_line = others[rnd(count)];
  said_at = game_ms;
}

static void show_banner(const char *text, uint16_t color) {
  banner = text;
  banner_color = color;
  banner_at = game_ms;
}

static void set_hints(const char *up, const char *down, const char *left, const char *right) {
  hints[0] = "EXIT";
  hints[1] = up;
  hints[2] = down;
  hints[3] = left;
  hints[4] = right;
}

static float hand_x(int index, int count) {
  float step = count > 1 ? fminf(CARD_W + 4, 116.0f / (count - 1)) : 0;
  return HAND_X - (step * (count - 1) + CARD_W) / 2 + step * index;
}

// ---- Drawing one frame ----

static void draw_hand(hand_t *h, int y, float dx) {
  for (int i = 0; i < h->count; i++) {
    card_t *c = &h->cards[i];
    if (!c->moving) c->x += (hand_x(i, h->count) - c->x) * 0.25f; // make room for new cards
    draw_card(c->x + dx, c->y, c->card, c->turn, c->lift);
  }
  int known = hand_total(h, false);
  if (!known) return;
  char text[4];
  snprintf(text, sizeof text, "%d", known);
  int x = (int)hand_x(0, h->count) - 33;
  panel(x, y + 14, 27, 18, GOLD, known > 21 ? RED : known == 21 ? GOLD : RGB(24, 16, 40));
  lcd_text_big(x + (28 - 9 * (int)strlen(text)) / 2, y + 15, 1, known == 21 ? INK : WHITE, text);
}

static void draw_banner(void) {
  int age = game_ms - banner_at, length = strlen(banner);
  int h = 22 * fminf(1, age / 140.0f), y = 156 - h / 2; // between the ranks of both hands
  lcd_fill(0, y - 2, LCD_W, h + 4, banner_color);
  lcd_fill(0, y, LCD_W, h, INK);
  if (age < 140) return;
  for (int i = 0; i < length; i++) {
    int since = age - 140 - i * 40;
    int hop = since < 188 ? fmaxf(0, 4 * sinf(since / 60.0f)) : 0;
    lcd_text_big(160 - length * 9 + i * 18, 143 - hop, 2, lights == RAINBOW ? hue(age / 8 - i * 16, 180, 255) : banner_color, (char[]){banner[i], 0});
  }
}

static void draw(void) {
  char text[20];
  lcd_restore(0, 0, LCD_W, LCD_H);
  float right = 0, down = 0;
  badge_tilt(&right, &down); // if it fails, he looks straight ahead
  draw_jester(game_ms, mood, clamp(right * 3, -1, 1), clamp(down * 3, -1, 1), said && game_ms - said_at < 900);

  for (int i = 0; i < 3 && i * 16 < deck_left; i++) draw_card(DECK_X + i, DECK_Y - i * 2, CARD_BACK, 0, 0);

  int shake = game_ms - shake_at;
  draw_hand(&dealer, DEALER_Y, 0);
  draw_arm(-1, 96, REST_Y);
  draw_arm(1, palm.x, palm.y);
  draw_hand(&player, PLAYER_Y, shake < 450 ? sinf(shake / 18.0f) * 6 * (1 - shake / 450.0f) : 0);

  if (banner) draw_banner();
  draw_stack(&stack);
  draw_stack(&prize);
  if (betting) {
    snprintf(text, sizeof text, "%d", bet);
    text_shadow(178, 176, 2, GOLD, text);
    text_shadow(178, 164, 1, WHITE, "YOUR BET");
  } else if (stack.amount && stack.x == SPOT_X) {
    snprintf(text, sizeof text, "%d", stack.amount);
    text_shadow(37 - strlen(text) * 4.5f, 205, 1, WHITE, text);
  }

  int gap = chips_goal - chips_shown;
  chips_shown += gap > 0 ? (gap + 11) / 12 : -((11 - gap) / 12);
  panel(3, 3, 74, 18, GOLD, INK);
  snprintf(text, sizeof text, "$%d", chips_shown);
  lcd_text_big(8, 4, 1, chips_shown == chips_goal ? WHITE : GOLD, text);
  snprintf(text, sizeof text, "TOP $%d", best);
  int w = 9 * strlen(text);
  panel(LCD_W - 12 - w, 3, 9 + w, 18, DARK_GOLD, INK);
  lcd_text_big(LCD_W - 7 - w, 4, 1, RGB(200, 176, 136), text);

  if (said && game_ms - said_at > 2600) said = 0;
  if (said) draw_bubble(said);
  for (int i = 0; i < confetti_left; i++) // tumbling
    lcd_fill(confetti[i].x, confetti[i].y, 1 + (int)(fabsf(sinf(game_ms / 90.0f + confetti[i].vx)) * 4), 3, confetti[i].color);
  for (int i = 0; i < 5; i++)
    if (hints[i]) lcd_text_big(5 + i * 62 + (62 - 9 * (int)strlen(hints[i])) / 2, 223, 1, i ? GOLD : RGB(168, 128, 144), hints[i]);
}

static void light_up(void) {
  float pulse = 0.5f + 0.5f * sinf(game_ms / 400.0f);
  if (lights == WARM) leds_all(10 + 14 * pulse, 4 + 6 * pulse, 0);
  if (lights == LOSS) leds_all(4 + 22 * pulse, 0, 0);
  if (lights == PUSH) leds_all(6 + 8 * pulse, 6 + 8 * pulse, 6 + 8 * pulse);
  if (lights == RAINBOW) leds_rainbow(game_ms / 5);
  if (lights != CHASE && lights != WIN) return;
  led_rgb_t leds[LED_COUNT];
  for (int i = 0; i < LED_COUNT; i++) {
    bool on = (i + game_ms / 60) % 7 < 2;
    leds[i] = lights == WIN ? (led_rgb_t){0, i % 2 == game_ms / 160 % 2 ? 28 : 6, 0} : on ? (led_rgb_t){28, 18, 0} : (led_rgb_t){3, 1, 0};
  }
  badge_leds(leds);
}

// Draws and shows one frame, moves the clock. Returns the newly pressed buttons.
static uint8_t frame(void) {
  if (quit) return 0; // the animations left over end without drawing
  draw();
  light_up();
  uint8_t pressed = badge_frame();
  uint32_t now = badge_ms();
  int dt = (now - last_ms > 60 ? 60 : now - last_ms) * (fast ? 4 : 1), kept = 0;
  last_ms = now;
  game_ms += dt;
  for (int i = 0; i < confetti_left; i++) {
    confetti[i].x += confetti[i].vx * dt / 1000;
    confetti[i].y += confetti[i].vy * dt / 1000;
    confetti[i].vy += dt * 0.15f;
    if (confetti[i].y < LCD_H) confetti[kept++] = confetti[i];
  }
  confetti_left = kept;
  if (pressed & BTN_MENU) quit = true;
  if (busy && pressed) fast = true;
  return pressed;
}

// ---- Animations. Each loop runs t from 0 to 1, always ending on 1. ----

static float progress(int start, int ms) { return quit ? 1 : fminf(1, (float)(game_ms - start) / ms); }
static float smooth(float t) { return t * t * (3 - 2 * t); }
static float between(float a, float b, float t) { return a + (b - a) * t; }

static void pause_for(int ms) {
  for (int start = game_ms; progress(start, ms) < 1;) frame();
}

static void deal(hand_t *h, int y, bool face_up) {
  lights = CHASE;
  float t = 0;
  for (int start = game_ms; t < 1; frame()) { // reach for the deck
    t = progress(start, 130);
    palm.x = between(REST_X, DECK_X + 14, smooth(t));
    palm.y = between(REST_Y, DECK_Y + 8, smooth(t));
  }
  card_t *c = &h->cards[h->count++];
  *c = (card_t){.card = deck[--deck_left], .x = DECK_X, .y = DECK_Y, .moving = true};
  float x = hand_x(h->count - 1, h->count);
  t = 0;
  for (int start = game_ms; t < 1; frame()) { // throw: the hand lets go after a third of the way
    t = progress(start, 380);
    float e = smooth(t), back = fmaxf(0, (t - 0.4f) / 0.6f);
    c->x = between(DECK_X, x, e);
    c->y = between(DECK_Y, y, e);
    c->lift = sinf(e * PI) * 14;
    c->turn = !face_up || t < 0.45f ? 0 : t < 1 ? (t - 0.45f) / 0.55f : 1;
    palm.x = t < 0.4f ? c->x + 14 : between(palm.x, REST_X, back);
    palm.y = t < 0.4f ? c->y - c->lift + 8 : between(palm.y, REST_Y, back);
  }
  c->moving = false;
}

static void reveal(void) {
  card_t *c = &dealer.cards[1];
  float t = 0;
  for (int start = game_ms; t < 1; frame()) {
    t = progress(start, 700);
    c->turn = smooth(t);
    c->lift = sinf(t * PI) * 8;
  }
}

static void slide(pile_t *pile, int x, int y, int ms) {
  float x0 = pile->x, y0 = pile->y, t = 0;
  for (int start = game_ms; t < 1; frame()) {
    t = progress(start, ms);
    pile->x = between(x0, x, smooth(t));
    pile->y = t < 1 ? between(y0, y, smooth(t)) - sinf(t * PI) * 16 : y;
  }
}

static void clear_table(void) {
  hand_t *hands[] = {&dealer, &player};
  float from[2][MAX_HAND], t = 0;
  banner = 0;
  for (int h = 0; h < 2; h++)
    for (int i = 0; i < hands[h]->count; i++) {
      from[h][i] = hands[h]->cards[i].x;
      hands[h]->cards[i].moving = true;
    }
  for (int start = game_ms; t < 1; frame()) {
    t = progress(start, 260);
    for (int h = 0; h < 2; h++)
      for (int i = 0; i < hands[h]->count; i++) hands[h]->cards[i].x = between(from[h][i], -CARD_W - 8, t * t);
  }
  dealer.count = player.count = 0;
}

static void new_deck(void) {
  for (int i = 0; i < 52; i++) deck[i] = i;
  for (int i = 51; i > 0; i--) {
    int j = rnd(i + 1), swap = deck[i];
    deck[i] = deck[j];
    deck[j] = swap;
  }
  deck_left = 52;
}

static void shuffle(void) {
  say(SAY_SHUFFLE);
  mood = CALM;
  deck_left = 0;
  dealer.count = 8; // packets of cards
  for (int i = 0; i < 8; i++) dealer.cards[i] = (card_t){.card = CARD_BACK, .x = HAND_X, .y = DEALER_Y, .moving = true};
  float t = 0;
  for (int start = game_ms; t < 1; frame()) { // three riffles: apart, then together
    t = progress(start, 1300);
    float apart = fabsf(sinf(t * 3 * PI)) * 52;
    for (int i = 0; i < 8; i++) {
      dealer.cards[i].x = HAND_X - CARD_W / 2 + (i % 2 ? apart : -apart);
      dealer.cards[i].y = DEALER_Y + 8 - i;
      dealer.cards[i].lift = fabsf(sinf(t * 6 * PI + i)) * 5;
    }
  }
  t = 0;
  for (int start = game_ms; t < 1; frame()) {
    t = progress(start, 250);
    for (int i = 0; i < 8; i++) {
      dealer.cards[i].x = between(HAND_X - CARD_W / 2, DECK_X, smooth(t));
      dealer.cards[i].lift = 0;
    }
  }
  dealer.count = 0;
  new_deck();
}

static void throw_confetti(void) {
  confetti_left = CONFETTI;
  for (int i = 0; i < CONFETTI; i++) {
    confetti[i].x = 160;
    confetti[i].y = 130;
    confetti[i].vx = rnd(300) - 150;
    confetti[i].vy = -60 - rnd(140);
    confetti[i].color = i % 3 ? hue(i * 41, 200, 255) : GOLD;
  }
}

// ---- One round ----

static void place_bet(void) {
  mood = CALM;
  lights = WARM;
  set_hints("BET +", "BET -", "ALL IN", "DEAL");
  bet = clamp(bet, MIN_BET, max_bet(chips));
  stack = (pile_t){.amount = bet, .x = 146, .y = 197};
  betting = true;
  busy = fast = false;
  int repeat_at = 0, idle_since = game_ms;
  while (!quit) {
    uint8_t pressed = frame(), held = badge_buttons() & (BTN_UP | BTN_DOWN);
    if (pressed) repeat_at = game_ms + 400;
    else if (held && game_ms >= repeat_at) { // holding keeps counting
      pressed = held;
      repeat_at = game_ms + 90;
    }
    int before = bet;
    if (pressed & BTN_UP) bet += MIN_BET;
    if (pressed & BTN_DOWN) bet -= MIN_BET;
    if (pressed & BTN_LEFT) bet = max_bet(chips);
    bet = clamp(bet, MIN_BET, max_bet(chips));
    stack.amount = bet;
    stack.drop = bet > before ? 15 : bet < before || stack.drop < 3 ? 0 : stack.drop - 3;
    if (pressed) idle_since = game_ms;
    else if (game_ms - idle_since > 7000) {
      say(SAY_BET);
      mood = rnd(2) ? SMUG : CALM;
      idle_since = game_ms;
    }
    if (pressed & BTN_RIGHT) break;
  }
  busy = true;
  betting = false;
  stack.drop = 0;
}

// The jester judges the table while the player thinks.
static void react(void) {
  int mine = hand_total(&player, true), his = hand_total(&dealer, false);
  mood_t before = mood;
  mood = mine >= 20 ? NERVOUS : his >= 10 && mine < 17 ? SMUG : CALM;
  if (mood != before && mood != CALM) say(mood == SMUG ? SAY_SMUG : SAY_NERVOUS);
}

// Takes chips and saves at once, so switching off cannot undo a lost bet.
static void pay_in(int amount) {
  chips_goal = chips -= amount;
  save_store(SAVE_CHIPS, chips);
}

static void player_turn(void) {
  while (!quit && hand_total(&player, true) < 21) {
    react();
    lights = WARM;
    bool can_double = player.count == 2 && chips >= bet;
    set_hints(can_double ? "DOUBLE" : 0, 0, "STAND", "HIT");
    busy = fast = false;
    uint8_t pressed = 0, wanted = BTN_LEFT | BTN_RIGHT | (can_double ? BTN_UP : 0);
    while (!quit && !(pressed & wanted)) pressed = frame();
    busy = true;
    set_hints(0, 0, 0, 0);
    if (quit || pressed & BTN_LEFT) return;
    if (pressed & BTN_RIGHT) {
      deal(&player, PLAYER_Y, true);
      continue;
    }
    say(SAY_DOUBLE);
    pay_in(bet);
    prize = (pile_t){.amount = bet, .x = TRAY_X, .y = TRAY_Y};
    slide(&prize, SPOT_X, SPOT_Y - 20, 350);
    prize.amount = 0;
    stack.amount = bet *= 2;
    deal(&player, PLAYER_Y, true);
    return;
  }
}

static void settle(void) {
  int back = payout(bet, &player, &dealer);
  chips += back;
  save_store(SAVE_CHIPS, chips); // before the animation, so leaving during it loses nothing
  if (chips > best) save_store(SAVE_CHIPS_BEST, best = chips);

  if (back > bet) {
    bool blackjack = is_blackjack(&player);
    mood = blackjack ? SHOCKED : SULK;
    lights = blackjack ? RAINBOW : WIN;
    say(blackjack ? SAY_BLACKJACK : SAY_WIN);
    show_banner(blackjack ? "BLACKJACK!" : hand_total(&dealer, true) > 21 ? "DEALER BUSTS!" : "YOU WIN!", blackjack ? GOLD : RGB(96, 232, 112));
    if (blackjack) throw_confetti();
    prize = (pile_t){.amount = back - bet, .x = 160, .y = 96};
    slide(&prize, SPOT_X, SPOT_Y - 24, 500);
  } else if (back == bet) {
    mood = CALM;
    lights = PUSH;
    say(SAY_PUSH);
    show_banner("TIE", RGB(200, 200, 216));
  } else {
    bool bust = hand_total(&player, true) > 21;
    mood = LAUGH;
    lights = LOSS;
    say(bust ? SAY_BUST : SAY_LOSE);
    if (bust) shake_at = game_ms;
    show_banner(bust ? "BUST!" : is_blackjack(&dealer) ? "DEALER BLACKJACK" : "DEALER WINS", mix(RED, WHITE, 6));
  }
  pause_for(back > bet ? 1300 : 1000);
  if (prize.amount) {
    prize.amount += bet;
    stack.amount = 0;
    slide(&prize, TRAY_X, TRAY_Y, 450);
  } else if (back) slide(&stack, TRAY_X, TRAY_Y, 450);
  else slide(&stack, 160, 96, 450);
  chips_goal = chips;
  stack.amount = prize.amount = 0;
  pause_for(500);
}

static void play_round(void) {
  int first_bet = bet;
  set_hints(0, 0, 0, 0);
  pay_in(bet);
  say(SAY_DEAL);
  slide(&stack, SPOT_X, SPOT_Y, 300);
  deal(&player, PLAYER_Y, true);
  deal(&dealer, DEALER_Y, true);
  deal(&player, PLAYER_Y, true);
  deal(&dealer, DEALER_Y, false);
  bool over = is_blackjack(&player) || is_blackjack(&dealer);
  if (!over) player_turn();
  if (quit) return; // the bet stays with the dealer
  if (hand_total(&player, true) <= 21) {
    pause_for(250);
    reveal();
    while (!over && !quit && hand_total(&dealer, true) < 17) { // he stands on every 17
      pause_for(300);
      deal(&dealer, DEALER_Y, true);
    }
    pause_for(350);
  }
  if (quit) return;
  settle();
  bet = first_bet; // undo a double
  clear_table();
}

static void broke(void) {
  mood = LAUGH;
  lights = LOSS;
  set_hints(0, 0, 0, 0);
  say(SAY_BROKE);
  show_banner("OUT OF CHIPS", mix(RED, WHITE, 6));
  pause_for(2400);
  banner = 0;
  mood = SMUG;
  lights = WARM;
  say(SAY_GIFT);
  chips = START_CHIPS;
  save_store(SAVE_CHIPS, chips);
  prize = (pile_t){.amount = chips, .x = 160, .y = 96};
  slide(&prize, TRAY_X, TRAY_Y, 600);
  prize.amount = 0;
  chips_goal = chips;
  pause_for(900);
}

static void sit_down(void) {
  quit = fast = betting = false;
  busy = true;
  game_ms = 10000; // so that nothing counts as having just happened
  deck_left = dealer.count = player.count = confetti_left = 0;
  chips = save_load(SAVE_CHIPS);
  if (!chips) chips = START_CHIPS; // 0 is also what a player who left broke gets
  chips_goal = chips_shown = chips;
  best = save_load(SAVE_CHIPS_BEST);
  if (best < chips) best = chips;
  if (best < START_CHIPS) best = START_CHIPS;
  bet = MIN_BET;
  stack.amount = prize.amount = 0;
  mood = CALM;
  palm.x = REST_X;
  palm.y = REST_Y;
  set_hints(0, 0, 0, 0);
  lights = WARM;
  banner = 0;
  shake_at = 0;
  draw_table();
  last_ms = badge_ms();
}

void blackjack_run(void) {
  rng = badge_ms() | 1; // Tilt Maze leaves a fixed seed behind
  sit_down();
  say(SAY_HELLO);
  pause_for(1300);
  while (!quit) {
    if (chips < MIN_BET) broke();
    else {
      if (deck_left < RESHUFFLE_BELOW) shuffle();
      place_bet();
      if (!quit) play_round();
    }
  }
}
