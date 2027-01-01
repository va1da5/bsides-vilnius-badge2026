// Patch Night: pinball on a glowing circuit board at night. PATCH_NIGHT.md explains the rules and the numbers.
// Physics: patch_physics.c, rules: patch_rules.c, numbers: patch_tuning.h, table: patch_table.h. This file has, from top to bottom:
// drawing tools, the table's picture, what moves on it, panels, LEDs, screens.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include "patch.h"
#include "patch_font.h"
#include "patch_table.h"
#include "patch_tuning.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEX(c) RGB((c) >> 16 & 255, (c) >> 8 & 255, (c) & 255)
#define MIDNIGHT HEX(0x060B16)
#define BOARD HEX(0x0C1A36)
#define PANEL HEX(0x081222)
#define SLATE HEX(0x1C2F4A)
#define STEEL HEX(0x6F8FB3)
#define LIGHT HEX(0xB4CBE8)
#define FACE HEX(0x2F4D7A)
#define CYAN HEX(0x2FE6D0)
#define MAGENTA HEX(0xFF3D7F)
#define AMBER_ HEX(0xFFB52E)
#define WHITE HEX(0xF2FBFF)
#define VIOLET HEX(0xA77BFF)
#define BLUE HEX(0x1F5FAE)
#define SKY HEX(0x8CC4FF)

#define TX 60  // the table's left edge on the screen
#define TW 200 // and its width
#define TRAIL 5
#define SPARKS 24
#define WORM_TRACK 48

// Parts of the table's picture that change. Each is redrawn in the picture when its look does.
enum { REGION_, CORE_ = REGION_ + 4, ARROW_, PATCH_ = ARROW_ + 5, HONEY_ = PATCH_ + 3, LETTER_ = HONEY_ + 2, RACK_ = LETTER_ + 3,
       SPIN_ = RACK_ + 3, TERM_, KICK_, SAVE_, RAMP_, PARTS = RAMP_ + 2 };

typedef struct { float x, y, vx, vy; int left; uint16_t colour; } spark_t;
typedef struct __attribute__((may_alias)) {
  uint16_t table[LCD_H][TW];   // the table without what moves
  uint8_t cover[LCD_H][TW / 8]; // bits: this pixel of it hides the ball
  game_t game;
  uint8_t look[PARTS];
  spark_t spark[SPARKS];
  struct { float x, y; } trail[3][TRAIL];
  struct { float x, y; } worm[WORM_TRACK]; // where its head was, 1 px apart
  int rack_ms[3];              // left of a server's flash
  int clock;                   // ms, for everything that blinks
  int shake;                   // frames
  int next_part;
} world_t;
_Static_assert(sizeof(world_t) <= sizeof bg, "the world must fit into bg");
// RAM is nearly full, so the world lives in the spare picture, which nothing else uses meanwhile.
#define world (*(world_t *)bg)

static struct { bool short_reach, no_lean, calm; int sensitivity, leds; } set = {.sensitivity = 1, .leds = 1};

// ---- Drawing tools: smooth shapes, either into the table's picture or onto the screen ----

static struct { uint16_t *at; int stride, left, x0, y0, x1, y1; bool cover; } ink;

static void ink_screen(int x0, int y0, int x1, int y1) {
  ink.at = &fb[0][0], ink.stride = LCD_W, ink.left = 0, ink.cover = false;
  ink.x0 = x0, ink.y0 = y0, ink.x1 = x1, ink.y1 = y1;
}

static void plot(int x, int y, uint16_t c, int cover) { // 0 to 32
  uint16_t *p = &ink.at[y * ink.stride + x - ink.left];
  *p = cover >= 32 ? c : mix(*p, c, cover);
  if (ink.cover && cover > 16) world.cover[y][(x - TX) / 8] |= 1 << (x - TX) % 8;
}

// The part of a shape's surroundings that may be drawn on; false if there is none.
static bool reach(float x0, float y0, float x1, float y1, int r[4]) {
  r[0] = fmaxf(ink.x0, floorf(x0)), r[1] = fmaxf(ink.y0, floorf(y0));
  r[2] = fminf(ink.x1, ceilf(x1) + 1), r[3] = fminf(ink.y1, ceilf(y1) + 1);
  return r[0] < r[2] && r[1] < r[3];
}

static void shade_at(int x, int y, float inside, uint16_t c, int alpha) { // inside: px from the edge
  if (inside <= -0.5f) return;
  plot(x, y, c, inside >= 0.5f ? alpha : (int)((inside + 0.5f) * alpha));
}

static void box(int x, int y, int w, int h, uint16_t c) {
  for (int j = y < ink.y0 ? ink.y0 : y; j < y + h && j < ink.y1; j++)
    for (int i = x < ink.x0 ? ink.x0 : x; i < x + w && i < ink.x1; i++)
      if (ink.cover) plot(i, j, c, 32);
      else ink.at[j * ink.stride + i - ink.left] = c;
}

static void frame(int x, int y, int w, int h, int t, uint16_t c) {
  box(x, y, w, t, c), box(x, y + h - t, w, t, c), box(x, y, t, h, c), box(x + w - t, y, t, h, c);
}

static void stroke(float x1, float y1, float x2, float y2, float r, uint16_t c, int alpha) {
  int a[4];
  if (!reach(fminf(x1, x2) - r - 1, fminf(y1, y2) - r - 1, fmaxf(x1, x2) + r + 1, fmaxf(y1, y2) + r + 1, a)) return;
  float dx = x2 - x1, dy = y2 - y1, over = dx * dx + dy * dy;
  over = over > 0 ? 1 / over : 0;
  for (int y = a[1]; y < a[3]; y++)
    for (int x = a[0]; x < a[2]; x++) {
      float px = x - x1, py = y - y1, t = (px * dx + py * dy) * over;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      px -= t * dx, py -= t * dy;
      float d2 = px * px + py * py;
      if (d2 < (r + 0.5f) * (r + 0.5f)) shade_at(x, y, r - sqrtf(d2), c, alpha);
    }
}

// Part of a circle: side -1 left, 1 right, 0 all; only above the middle unless 0; half: only its lower part.
static void ring(float cx, float cy, float r, float w, uint16_t c, int alpha, int side, bool half) {
  int a[4];
  if (!reach(side > 0 ? cx : cx - r - w - 1, cy - r - w - 1, side < 0 ? cx : cx + r + w + 1, side ? cy : cy + r + w + 1, a)) return;
  float in = r - w - 1 > 0 ? (r - w - 1) * (r - w - 1) : -1, out = (r + w + 1) * (r + w + 1);
  for (int y = a[1]; y < a[3]; y++)
    for (int x = a[0]; x < a[2]; x++) {
      float dx = x - cx, dy = y - cy, d2 = dx * dx + dy * dy;
      if (d2 < in || d2 > out || (half && -dy > fabsf(dx))) continue;
      shade_at(x, y, w - fabsf(sqrtf(d2) - r), c, alpha);
    }
}

static void oval(float cx, float cy, float rx, float ry, uint16_t c, int alpha) {
  int a[4];
  if (!reach(cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1, a)) return;
  float small = fminf(rx, ry);
  for (int y = a[1]; y < a[3]; y++)
    for (int x = a[0]; x < a[2]; x++) {
      float dx = (x - cx) / rx, dy = (y - cy) / ry;
      shade_at(x, y, (1 - sqrtf(dx * dx + dy * dy)) * small, c, alpha);
    }
}

// A convex shape, its corners clockwise on the screen.
static void shape(int n, const float (*p)[2], uint16_t c, int alpha) {
  float x0 = 999, y0 = 999, x1 = -999, y1 = -999, edge[8][3];
  for (int i = 0; i < n; i++) {
    const float *q = p[(i + 1) % n];
    float dx = q[0] - p[i][0], dy = q[1] - p[i][1], d = sqrtf(dx * dx + dy * dy);
    edge[i][0] = -dy / d, edge[i][1] = dx / d, edge[i][2] = (dy * p[i][0] - dx * p[i][1]) / d;
    x0 = fminf(x0, p[i][0]), x1 = fmaxf(x1, p[i][0]), y0 = fminf(y0, p[i][1]), y1 = fmaxf(y1, p[i][1]);
  }
  int a[4];
  if (!reach(x0 - 1, y0 - 1, x1 + 1, y1 + 1, a)) return;
  for (int y = a[1]; y < a[3]; y++)
    for (int x = a[0]; x < a[2]; x++) {
      float inside = 99;
      for (int i = 0; i < n; i++) inside = fminf(inside, edge[i][0] * x + edge[i][1] * y + edge[i][2]);
      shade_at(x, y, inside, c, alpha);
    }
}
#define SHAPE(c, ...) shape(sizeof((const float[][2]){__VA_ARGS__}) / 8, (const float[][2]){__VA_ARGS__}, c, 32)

static int text_width(const char *s, int scale) { return ((int)strlen(s) * 6 - 1) * scale; }

static void text(int x, int y, int scale, uint16_t c, const char *s) {
  for (; *s; s++, x += 6 * scale) {
    if (*s == '_') { box(x, y + 6 * scale, 5 * scale, scale, c); continue; }
    const uint8_t *columns = letters57[*s >= ' ' && *s <= 'Z' ? *s - ' ' : '?' - ' '];
    for (int i = 0; i < 5; i++)
      for (int j = 0; j < 7; j++) if (columns[i] >> j & 1) box(x + i * scale, y + j * scale, scale, scale, c);
  }
}

static void centred(int cx, int y, int scale, uint16_t c, const char *s) { text(cx - text_width(s, scale) / 2, y, scale, c, s); }

static void outlined(int cx, int y, int scale, uint16_t c, const char *s) {
  for (int i = 0; i < 9; i++) if (i != 4) centred(cx + (i % 3 - 1) * scale, y + (i / 3 - 1) * scale, scale, MIDNIGHT, s);
  centred(cx, y, scale, c, s);
}

// The same digits stretched to 6 x 10: nine of them fit into a panel.
static void digits(int cx, int y, uint16_t c, const char *s) {
  static const uint8_t rows[10] = {0, 1, 1, 2, 3, 3, 4, 5, 5, 6};
  int x = cx - text_width(s, 1) / 2;
  for (; *s; s++, x += 6)
    for (int i = 0; i < 5; i++)
      for (int j = 0; j < 10; j++) if (letters57[*s - ' '][i] >> rows[j] & 1) box(x + i, y + j, 1, 1, c);
}

// What a button does, in a box right above it: the badge's buttons have no names, so no text may use them.
static void key_box(int x, int y, int w, int h, uint16_t c, const char *s) {
  box(x, y, w, h, HEX(0x142A48)), frame(x, y, w, h, 1, HEX(0x46628C));
  if (s[1]) { centred(x + w / 2, y + (h - 7) / 2, 1, c, s); return; }
  for (int i = -5; i <= 5; i++) // one character is an arrow: ^ _ < >
    if (*s == '^' || *s == '_') box(x + w / 2 + i, y + h / 2 + (*s == '^' ? abs(i) - 3 : 2 - abs(i)), 2, 2, c);
    else box(x + w / 2 + (*s == '<' ? abs(i) - 3 : 2 - abs(i)), y + h / 2 + i, 2, 2, c);
}

static void keys(const char *menu, const char *up, const char *down, const char *left, const char *right) {
  const char *const labels[5] = {menu, up, down, left, right};
  ink_screen(0, 0, LCD_W, LCD_H);
  box(0, 219, LCD_W, 21, MIDNIGHT);
  for (int i = 0; i < 5; i++) if (labels[i]) key_box(7 + i * 62, 221, 58, 17, WHITE, labels[i]);
}

static const char *commas(char out[16], int n) {
  if (n >= 1000000) snprintf(out, 16, "%d,%03d,%03d", n / 1000000, n / 1000 % 1000, n % 1000);
  else if (n >= 1000) snprintf(out, 16, "%d,%03d", n / 1000, n % 1000);
  else snprintf(out, 16, "%d", n);
  return out;
}

// Halves the brightness once or twice, two pixels at a time; x0 and x1 are even.
static void dim(int x0, int y0, int x1, int y1, int times) {
  typedef uint32_t __attribute__((may_alias)) pair_t;
  const uint32_t keep = times > 1 ? 0x39E739E7 : 0x7BEF7BEF;
  for (int y = y0; y < y1; y++)
    for (pair_t *p = (pair_t *)&fb[y][x0], *end = (pair_t *)&fb[y][x1]; p < end; p++) *p = *p >> times & keep;
}

// ---- The table's picture ----

static const int16_t region_box[4][4] = {{92, 128, 42, 30}, {112, 48, 84, 54}, {120, 166, 68, 27}, {174, 128, 42, 30}}; // in the order of the incidents
static const int16_t trace[4][3][2] = { // from a region to the core
  {{134, 143}, {145, 143}, {145, 124}}, {{126, 102}, {126, 108}, {138, 108}}, {{154, 166}, {154, 145}, {154, 124}}, {{174, 143}, {163, 143}, {163, 124}},
};
static const int16_t arrow_at[SHOTS][2] = {{71, 113}, {108, 124}, {154, 135}, {200, 124}, {237, 104}};

static const struct { int16_t x, y, w, h; } part_box[PARTS] = {
  {90, 122, 60, 40}, {110, 46, 88, 64}, {118, 122, 72, 74}, {160, 122, 58, 40}, {134, 92, 40, 36},
  {64, 105, 15, 15}, {100, 116, 17, 16}, {146, 127, 17, 16}, {192, 116, 17, 16}, {228, 95, 19, 19},
  {62, 112, 16, 22}, {62, 121, 16, 22}, {62, 130, 16, 22}, {82, 90, 18, 18}, {208, 90, 18, 18},
  {128, 30, 16, 16}, {146, 30, 16, 16}, {164, 30, 16, 16}, {121, 44, 26, 38}, {161, 46, 26, 36}, {141, 70, 26, 34},
  {62, 78, 18, 26}, {222, 110, 24, 38}, {63, 190, 12, 34}, {146, 197, 16, 12}, {94, 46, 30, 72}, {184, 46, 30, 72},
};

static void rail(float x1, float y1, float x2, float y2) {
  stroke(x1 + 2, y1 + 2, x2 + 2, y2 + 2, 1.6f, MIDNIGHT, 14);
  for (int h = 0; h < 5; h += 2) stroke(x1, y1 - h, x2, y2 - h, 1.5f, FACE, 32);
  stroke(x1, y1 - 5, x2, y2 - 5, 1.4f, LIGHT, 32);
}

static void dashed(int x1, int y1, int x2, int y2, uint16_t c, bool solid) { // level or upright
  int length = abs(x2 - x1) + abs(y2 - y1), sx = (x2 > x1) - (x2 < x1), sy = (y2 > y1) - (y2 < y1);
  for (int i = 0; i <= length; i++) if (solid || i % 6 < 4) box(x1 + sx * i, y1 + sy * i, 1, 1, c);
}

static void envelope(float x, float y, float w, float h, uint16_t c) {
  stroke(x - w, y - h, x + w, y - h, 0.6f, c, 32), stroke(x - w, y + h, x + w, y + h, 0.6f, c, 32);
  stroke(x - w, y - h, x - w, y + h, 0.6f, c, 32), stroke(x + w, y - h, x + w, y + h, 0.6f, c, 32);
  stroke(x - w, y - h, x, y + h * 0.3f, 0.6f, c, 32), stroke(x + w, y - h, x, y + h * 0.3f, 0.6f, c, 32);
}

static void draw_region(int i, bool closed) {
  const int16_t *r = region_box[i];
  uint16_t c = closed ? CYAN : mix(BOARD, MAGENTA, 20), line = closed ? CYAN : MAGENTA;
  box(r[0], r[1], r[2], r[3], mix(BOARD, c, 5));
  dashed(r[0], r[1], r[0] + r[2], r[1], c, closed), dashed(r[0], r[1] + r[3], r[0] + r[2], r[1] + r[3], c, closed);
  dashed(r[0], r[1], r[0], r[1] + r[3], c, closed), dashed(r[0] + r[2], r[1], r[0] + r[2], r[1] + r[3], c, closed);
  for (int mirror = 0; mirror <= (i == BOTNET); mirror++)
    for (int k = 0; k < 2; k++) {
      const int16_t *a = trace[i][k], *b = trace[i][k + 1];
      dashed(mirror ? TWIN(a[0]) : a[0], a[1], mirror ? TWIN(b[0]) : b[0], b[1], c, closed);
    }
  float x = r[0] + r[2] / 2, y = r[1] + r[3] / 2;
  if (i == PHISHING) envelope(x, y, 9, 6, line);
  if (i == EXFILTRATION) {
    for (int k = 0; k < 3; k++) stroke(x - 6, y - 5 + k * 5, x, y - 3 + k * 5, 0.5f, line, 32), stroke(x, y - 3 + k * 5, x + 6, y - 5 + k * 5, 0.5f, line, 32);
    stroke(x - 6, y - 5, x - 6, y + 5, 0.6f, line, 32), stroke(x + 6, y - 5, x + 6, y + 5, 0.6f, line, 32);
    stroke(x - 4, y - 7, x + 4, y - 7, 0.6f, line, 32), stroke(x - 4, y + 7, x + 4, y + 7, 0.6f, line, 32);
  }
  if (i == WORM)
    for (int k = -1; k <= 1; k++) {
      frame(x + k * 13 - 4, y - 3, 9, 6, 1, line);
      box(x + k * 13 - 2, y + 5, 5, 1, line);
      if (k < 1) box(x + k * 13 + 5, y, 4, 1, line);
    }
}

static void draw_rack(int i, bool hit) {
  float x = bumpers[i][0], y = bumpers[i][1] + (hit ? 2 : 0), low = hit ? 2 : 0;
  uint16_t body = hit ? WHITE : HEX(0x3A4F72), top = hit ? WHITE : STEEL, edge = hit ? WHITE : HEX(0x8FAACC);
  oval(x + 3, bumpers[i][1] + 3, 11, 10, MIDNIGHT, 14);
  ring(x, bumpers[i][1], BUMPER_R, 1, world.look[REGION_ + BOTNET] ? CYAN : MAGENTA, 28, 0, false);
  if (i == 1) { // database disks
    for (int k = 0; k < 3; k++) {
      float d = y + 4 - k * 6 + low;
      oval(x, d, 9, 4.5f, edge, 32), oval(x, d - 1, 8, 4, body, 32);
      box(x - 9, d - 4, 1, 4, edge), box(x + 9, d - 4, 1, 4, edge);
      box(x - 8, d - 4, 17, 4, body);
      oval(x, d - 4, 9, 4, edge, 32), oval(x, d - 4, 8, 3.2f, top, 32);
      if (k) box(x + 1, d + 1, 2, 1, AMBER_), box(x + 4, d, 2, 1, CYAN);
    }
    return;
  }
  SHAPE(edge, {x - 6, y - 14 + low}, {x + 6, y - 14 + low}, {x + 9, y - 7}, {x + 9, y + 7}, {x - 9, y + 7}, {x - 9, y - 7});
  SHAPE(top, {x - 5, y - 13 + low}, {x + 5, y - 13 + low}, {x + 7, y - 8}, {x - 7, y - 8});
  box(x - 8, y - 6, 17, 13, body);
  for (int k = 0; k < 3; k++) {
    box(x - 7, y - 5 + k * 4, 15, 3, hit ? LIGHT : MIDNIGHT);
    box(x + 2, y - 4 + k * 4, 2, 1, k == 1 ? AMBER_ : CYAN), box(x + 5, y - 4 + k * 4, 2, 1, CYAN);
  }
  if (i == 0) { // globe
    oval(x, y - 16 + low, 5, 5, SKY, 32), oval(x, y - 16 + low, 4, 4, BLUE, 32);
    box(x - 4, y - 16 + low, 9, 1, SKY), ring(x, y - 16 + low, 2, 0.4f, SKY, 32, 0, false);
  } else box(x - 4, y - 14 + low, 9, 6, MIDNIGHT), envelope(x, y - 11 + low, 3, 2, WHITE);
}

static void draw_padlock(float x, float y, float s, int cracks, uint16_t c) {
  ring(x, y - 5 * s, 4.2f * s, 1.2f * s, mix(c, WHITE, 16), 32, -1, false), ring(x, y - 5 * s, 4.2f * s, 1.2f * s, mix(c, WHITE, 16), 32, 1, false);
  for (int k = -1; k <= 1; k += 2) stroke(x + k * 4.2f * s, y - 5 * s, x + k * 4.2f * s, y - s, 1.1f * s, mix(c, WHITE, 16), 32);
  box(x - 8 * s, y - 3 * s, 17 * s, 11 * s, mix(c, WHITE, 12));
  box(x - 7 * s, y - 2 * s, 15 * s, 9 * s, c);
  oval(x, y + s, 1.6f * s, 1.6f * s, MIDNIGHT, 32), box(x - 0.5f * s, y + s, 2 * s, 4 * s, MIDNIGHT);
  static const int8_t crack[4][4] = {{-7, -2, -3, 1}, {-3, 1, -5, 5}, {7, -1, 3, 2}, {3, 2, 4, 6}};
  for (int k = 0; k < cracks && k < 4; k++) stroke(x + crack[k][0] * s, y + crack[k][1] * s, x + crack[k][2] * s, y + crack[k][3] * s, 0.7f * s, MIDNIGHT, 32);
}

static void draw_core(int state) { // 0 to 4: cracks, 5: open, 6: open and bright
  SHAPE(MIDNIGHT, {140, 112}, {173, 112}, {173, 127}, {140, 127});
  uint16_t line = state >= 5 ? CYAN : MAGENTA;
  SHAPE(line, {154, 94}, {171, 101}, {171, 125}, {137, 125}, {137, 101});
  SHAPE(HEX(0x46628C), {154, 95.5f}, {169.5f, 102}, {169.5f, 112}, {138.5f, 112}, {138.5f, 102});
  box(139, 112, 31, 12, FACE);
  box(139, 112, 31, 1, line);
  for (int k = 0; k < 4; k++) box(k % 2 ? 166 : 141, 114 + k / 2 * 6, 2, 2, LIGHT);
  if (state < 5) { draw_padlock(154, 112, 1, state, MAGENTA); return; }
  SHAPE(LIGHT, {146, 112}, {149, 114}, {149, 123}, {144, 124}), SHAPE(LIGHT, {162, 112}, {164, 124}, {159, 123}, {159, 114});
  box(149, 113, 11, 11, state == 6 ? WHITE : mix(CYAN, WHITE, 16));
}

static void draw_arrow(int i, int lit) {
  float x = arrow_at[i][0], y = arrow_at[i][1];
  if (lit) oval(x, y, 7, 7, AMBER_, 9);
  SHAPE(lit ? mix(AMBER_, WHITE, 12) : STEEL, {x, y - 5}, {x + 5.5f, y + 4}, {x - 5.5f, y + 4});
  SHAPE(lit ? AMBER_ : SLATE, {x, y - 3}, {x + 3.7f, y + 3}, {x - 3.7f, y + 3});
}

static void draw_patch(int i, int state) { // 0 down, 1 up, 2 flashing
  int y = 123 + i * 9;
  if (!state) { box(64, y, 3, 7, SLATE); return; }
  uint16_t c = state == 2 ? AMBER_ : mix(MAGENTA, WHITE, 14);
  SHAPE(mix(c, MIDNIGHT, 16), {71, y - 2}, {74, y - 1}, {74, y + 6}, {71, y + 7});
  SHAPE(c, {65, y - 1}, {71, y - 3}, {71, y + 5}, {65, y + 7});
  box(67, y + 1, 3, 1, MIDNIGHT), box(68, y, 1, 3, MIDNIGHT);
}

static void draw_honey(int side, bool lit) {
  float x = side ? TWIN(91) : 91;
  uint16_t c = lit ? HEX(0xE8941E) : HEX(0x8A5A22), light = lit ? HEX(0xFFD36B) : HEX(0xB98A4A);
  oval(x + 2, 105, 8, 3, MIDNIGHT, 16);
  oval(x, 100, 7, 5, c, 32), oval(x, 102, 5, 4, c, 32);
  oval(x, 96, 5.5f, 2, light, 32);
  box(x - 3, 96, 1, 4, light), box(x + 1, 96, 1, 3, light);
}

static void draw_ramp(int side, bool lit) {
#define X(v) (side ? TWIN(v) : (v))
  ink.cover = true;
  for (int i = 2; i < RAMP_POINTS; i++) // the return rail
    stroke(X(ramp_path[i - 1][0]), ramp_path[i - 1][1] - 6, X(ramp_path[i][0]), ramp_path[i][1] - 6, 4, LIGHT, 32);
  for (int i = 2; i < RAMP_POINTS; i++)
    stroke(X(ramp_path[i - 1][0]), ramp_path[i - 1][1] - 6, X(ramp_path[i][0]), ramp_path[i][1] - 6, 2.8f, HEX(0x14264A), 32);
  for (int y = 58; y < 164; y += 7) box(X(83) - 2, y, 5, 1, FACE);
  // The ramp narrows as it rises.
  const float l = RAMP_L - RAMP_HALF, r = RAMP_L + RAMP_HALF;
  if (side) {
    SHAPE(SKY, {TWIN(110), 50}, {TWIN(100), 50}, {TWIN(l), 114}, {TWIN(r), 114});
    SHAPE(BLUE, {TWIN(108.5f), 52}, {TWIN(101.5f), 52}, {TWIN(l + 2), 110}, {TWIN(r - 2), 110});
  } else {
    SHAPE(SKY, {100, 50}, {110, 50}, {r, 114}, {l, 114});
    SHAPE(BLUE, {101.5f, 52}, {108.5f, 52}, {r - 2, 110}, {l + 2, 110});
  }
  box(X(RAMP_L) - RAMP_HALF + 1, 111, 2 * RAMP_HALF - 1, 2, HEX(0x123E78));
  for (int k = 0; k < 5; k++) {
    float y = 104 - k * 11, w = 6 - k * 0.8f, x = X(107.4f - k * 0.6f);
    stroke(x - w, y + 3, x, y - 1, 0.9f, lit ? AMBER_ : SKY, 32), stroke(x + w, y + 3, x, y - 1, 0.9f, lit ? AMBER_ : SKY, 32);
  }
  ink.cover = false;
#undef X
}

static void draw_sling(int side) {
#define X(v) (side ? TWIN(v) : (v))
  for (int h = 0; h <= 7; h++) {
    uint16_t c = h < 7 ? HEX(0x7A2A1C) : HEX(0xC8552F);
    if (side) SHAPE(c, {TWIN(92), 164 - h}, {TWIN(92), 179 - h}, {TWIN(109), 186 - h});
    else SHAPE(c, {92, 164 - h}, {109, 186 - h}, {92, 179 - h});
  }
  for (int k = 0; k < 3; k++) stroke(X(92), 162 + k * 4, X(95 + k * 4), 163 + k * 5, 0.4f, HEX(0x7A2A1C), 32);
  stroke(X(93), 157, X(109), 178, 1.3f, AMBER_, 32);
#undef X
}

static void draw_terminal(int lit) {
  oval(239, 140, 7.5f, 7, lit ? AMBER_ : STEEL, 32), oval(239, 140, 5.5f, 5, 0, 32);
  box(224, 127, 20, 4, STEEL);
  box(224, 112, 20, 16, LIGHT), box(226, 114, 16, 12, lit ? HEX(0x4A3208) : HEX(0x06281C));
  uint16_t c = lit ? AMBER_ : HEX(0x4CE08A);
  stroke(229, 117, 232, 120, 0.7f, c, 32), stroke(232, 120, 229, 123, 0.7f, c, 32), box(235, 122, 4, 1, c);
}

static void arch(float x, float y, uint16_t c) {
  ring(x, y, 6.5f, 1.4f, c, 32, -1, false), ring(x, y, 6.5f, 1.4f, c, 32, 1, false);
  stroke(x - 6.5f, y, x - 6.5f, y + 8, 1.4f, c, 32), stroke(x + 6.5f, y, x + 6.5f, y + 8, 1.4f, c, 32);
}

// Draws the part of the table inside the rectangle, back to front, with world.look.
static void table_draw(int x0, int y0, int x1, int y1) {
  const uint8_t *look = world.look;
  ink.at = &world.table[0][0], ink.stride = TW, ink.left = TX, ink.cover = false;
  ink.x0 = x0 < TX ? TX : x0, ink.y0 = y0 < 0 ? 0 : y0, ink.x1 = x1 > TX + TW ? TX + TW : x1, ink.y1 = y1 > LCD_H ? LCD_H : y1;
  for (int y = ink.y0; y < ink.y1; y++)
    for (int x = ink.x0; x < ink.x1; x++) {
      float dx = x < 124 ? 124 - x : x > 199 ? x - 199 : 0, dy = 64 - y;
      bool out = x < LEFT_X || x > RIGHT_X || y < 4 || (dy > 0 && dx * dx + dy * dy > 3600);
      plot(x, y, out ? MIDNIGHT : x % 14 == 6 && y % 14 == 6 ? HEX(0x22406A) : BOARD, 32);
      world.cover[y][(x - TX) / 8] &= ~(1 << (x - TX) % 8);
    }
  for (int i = 0; i < INCIDENTS; i++) draw_region(i, look[REGION_ + i]);
  for (int s = 0; s < 2; s++) { // below the inlanes, and the outlanes' arrows
    float l = s ? 193 : 76;
    SHAPE(HEX(0x12264A), {l, s ? 201 : 187}, {l + 39, s ? 187 : 201}, {l + 39, 240}, {l, 240});
    text(s ? 198 : 81, 212, 1, CYAN, s ? "NIGHT" : "PATCH");
    key_box(s ? 199 : 78, 225, s ? 33 : 36, 13, WHITE, "FLIP");
    for (int k = 0; k < 3; k++) {
      float x = s ? TWIN(69.5f) : 69.5f, y = 198 + k * 9, up = !s && look[KICK_] ? -3 : 3;
      uint16_t c = !s && look[KICK_] ? CYAN : mix(BOARD, MAGENTA, 14 + 6 * k);
      stroke(x - 3, y, x, y + up, 0.8f, c, 32), stroke(x + 3, y, x, y + up, 0.8f, c, 32);
    }
  }
  oval(154, 203, 6, 3.5f, look[SAVE_] ? CYAN : SLATE, look[SAVE_] ? 28 : 20); // Rollback lamp
  for (int k = 0; k < 4; k++) box(247, 222 + k * 5, 10, 2, k ? STEEL : LIGHT);
  for (int i = 0; i < SHOTS; i++) draw_arrow(i, look[ARROW_ + i]);

  ring(124, 64, 53, 6, HEX(0x2A6EA8), 12, -1, true), ring(124, 64, 55, 0.6f, SKY, 20, -1, true); // glass tunnel
  for (int k = 0; k < 3; k++) { // fibres
    uint16_t c = k == 0 ? HEX(0x29B5A6) : k == 1 ? VIOLET : HEX(0xC98E28);
    ring(184, 64, 49 + k * 3.5f, 0.6f, c, 26, 1, true), stroke(233 + k * 3.5f, 64, 233 + k * 3.5f, 96, 0.6f, c, 26);
  }
  for (int h = 0; h < 6; h += h < 4 ? 2 : 1) { // curved walls
    uint16_t c = h < 5 ? FACE : LIGHT;
    for (int s = -1; s <= 1; s += 2) ring(s < 0 ? 124 : 199, 64 - h, 60, 1.5f, c, 32, s, false), ring(s < 0 ? 124 : 184, 64 - h, 46, 1.5f, c, 32, s, true);
  }
  rail(124, 5, 199, 5);
  rail(64, 64, 64, 245), rail(259, 64, 259, 245), rail(78, 64, 78, 98), rail(230, 64, 230, 98);
  for (int i = 0; i < 3; i++) {
    float x = LANE_FIRST + 9 + i * LANE_W;
    oval(x, 38, 6, 6, STEEL, 26), oval(x, 38, 5, 5, look[LETTER_ + i] == 2 ? AMBER_ : look[LETTER_ + i] ? CYAN : SLATE, 32);
    text(x - 2, 35, 1, look[LETTER_ + i] ? MIDNIGHT : LIGHT, (const char[3][2]){"C", "I", "A"}[i]);
  }
  for (int i = 0; i < 4; i++) rail(LANE_FIRST + i * LANE_W, 29, LANE_FIRST + i * LANE_W, 41);
  rail(91.5f, 31.5f, 110, 55), rail(TWIN(91.5f), 31.5f, TWIN(110), 55);
  for (int i = 0; i < 3; i++) draw_rack(i, look[RACK_ + i]);
  draw_core(look[CORE_]);
  draw_ramp(0, look[RAMP_]), draw_ramp(1, look[RAMP_ + 1]);
  draw_honey(0, look[HONEY_]), draw_honey(1, look[HONEY_ + 1]);
  ink.cover = true;
  float flat = (const float[]){3, 2, 0.8f, 2}[look[SPIN_] % 4];
  SHAPE(WHITE, {65, 95 - flat}, {77, 95 - flat}, {77, 95 + flat}, {65, 95 + flat});
  box(70, 95 - flat, 2, 2 * flat, MAGENTA);
  arch(71, 88, HEX(0x3A8EE0)), arch(237.5f, 88, VIOLET);
  ink.cover = false;
  rail(245, 64, 245, 245);
  stroke(246, 58, 258, 50, 0.8f, STEEL, 32); // the one-way gate
  for (int i = 0; i < 3; i++) draw_patch(i, look[PATCH_ + i]);
  draw_terminal(look[TERM_]);
  for (int s = 0; s < 2; s++) {
    rail(s ? 245 : 64, 148, s ? 239 : 70, 156), rail(s ? 239 : 70, 156, s ? 245 : 64, 164);
    draw_sling(s);
#define X(v) (s ? TWIN(v) : (v))
    rail(X(DIV_X), DIV_Y, X(DIV_X), 186), rail(X(DIV_X), 186, X(117), 200.6f);
    stroke(X(DIV_X), 190, X(DIV_X), 240, 0.6f, FACE, 32), stroke(X(115), 204, X(115), 240, 0.6f, FACE, 32);
#undef X
  }
}

// What every part should look like now.
static void look_now(const game_t *g, uint8_t look[PARTS]) {
  const int t = world.clock;
  const bool blink = t / 160 % 2;
  uint8_t lit = shots_lit(g);
  memset(look, 0, PARTS);
  for (int i = 0; i < INCIDENTS; i++) look[REGION_ + i] = g->closed >> i & 1;
  look[CORE_] = g->sim.core_open || g->storm || g->zero ? 5 + (blink && lit >> CORE_SHOT & 1) : g->lock_hits;
  for (int i = 0; i < SHOTS; i++) look[ARROW_ + i] = lit >> i & 1 && blink;
  look[RAMP_] = lit >> UPLINK & 1, look[RAMP_ + 1] = lit >> DOWNLINK & 1;
  bool want = !g->terminal && g->incident < 0 && !g->storm && !g->zero && !g->zero_lit && g->played;
  for (int i = 0; i < 3; i++) look[PATCH_ + i] = g->sim.patches >> i & 1 ? 0 : want && blink ? 2 : 1;
  look[HONEY_ + g->honey] = 1;
  for (int i = 0; i < 3; i++) look[LETTER_ + i] = i == g->skill ? blink ? 2 : 0 : g->letters >> i & 1;
  for (int i = 0; i < 3; i++) look[RACK_ + i] = world.rack_ms[i] > 0;
  look[SPIN_] = (int)(g->sim.spin * 4) % 4;
  look[TERM_] = blink && !g->zero && ((!g->storm && (g->zero_lit || (g->terminal && g->incident < 0))) || g->extra_lit);
  look[KICK_] = g->kickback;
  look[SAVE_] = g->zero || (g->save_ms > 0 && (g->save_ms > 3000 || blink));
}

// Many parts can change at once, which would take several frames' time. So only some are drawn per frame, in turns.
#define PART_PIXELS 1500
static void table_update(const game_t *g, bool all) {
  uint8_t now[PARTS];
  look_now(g, now);
  if (all) {
    memcpy(world.look, now, PARTS);
    table_draw(TX, 0, TX + TW, LCD_H);
    return;
  }
  for (int n = 0, drawn = 0; n < PARTS && drawn < PART_PIXELS; n++) {
    int i = world.next_part = (world.next_part + 1) % PARTS;
    if (world.look[i] == now[i]) continue;
    world.look[i] = now[i];
    table_draw(part_box[i].x, part_box[i].y, part_box[i].x + part_box[i].w, part_box[i].y + part_box[i].h);
    drawn += part_box[i].w * part_box[i].h;
  }
}

// ---- What moves ----

static void sparks_at(float x, float y, int n, uint16_t c) {
  for (int i = 0; i < SPARKS && n; i++) {
    spark_t *s = &world.spark[i];
    if (s->left > 0) continue;
    float a = rnd(628) / 100.0f, v = 40 + rnd(70);
    *s = (spark_t){x, y, v * cosf(a), v * sinf(a), 250 + rnd(200), c};
    n--;
  }
}

static void draw_sparks(int ms, int dx) {
  for (int i = 0; i < SPARKS; i++) {
    spark_t *s = &world.spark[i];
    if (s->left <= 0) continue;
    s->left -= ms;
    s->x += s->vx * ms / 1000, s->y += s->vy * ms / 1000;
    box(s->x + dx, s->y, 2, 2, s->colour);
  }
}

static void draw_flippers(const sim_t *s, int dx, int dy) {
  for (int f = 0; f < 2; f++) {
    float side = f ? -1 : 1, x = (f ? PIVOT_R : PIVOT_L) + dx, y = PIVOT_Y + dy;
    float tx = x + side * FLIP_LENGTH * cosf(s->angle[f]), ty = y - FLIP_LENGTH * sinf(s->angle[f]);
    uint16_t c = s->up[f] ? WHITE : CYAN;
    stroke(x + 2, y + 2, tx + 2, ty + 2, FLIP_R, MIDNIGHT, 14);
    for (int h = 0; h < 4; h += 2) stroke(x, y - h, tx, ty - h, FLIP_R, HEX(0x136B66), 32);
    stroke(x, y - 4, tx, ty - 4, FLIP_R, c, 32);
    oval(x, y - 4, 1.6f, 1.6f, MIDNIGHT, 32);
  }
}

static const uint16_t trail_colours[3] = {CYAN, AMBER_, VIOLET};

static void draw_ball(float x, float y, float r, uint16_t rim) {
  oval(x, y, r + 0.4f, r + 0.4f, rim, 32), oval(x, y, r - 0.6f, r - 0.6f, HEX(0xC9D6E4), 32);
  oval(x - 0.5f, y - 0.5f, r - 1.4f, r - 1.4f, WHITE, 32);
}

static void draw_balls(const game_t *g, const sim_t *s, int dx, int dy) {
  bool many = sim_balls(s) > 1;
  for (int i = 0; i < 3; i++) {
    const ball_t *b = &s->ball[i];
    uint16_t c = trail_colours[many ? i : 0];
    bool on_rail = b->state == RAIL_L || b->state == RAIL_R;
    float x = b->x, y = b->y, height = 0;
    if (on_rail) sim_rail(b, &x, &y, &height);
    if (b->state == OFF || b->state == IN_SCOOP || b->state == IN_CORE) { world.trail[i][0].x = 0; continue; }
    y -= height + 3;
    x += dx, y += dy;
    if (!world.trail[i][0].x) for (int k = 0; k < TRAIL; k++) world.trail[i][k].x = x, world.trail[i][k].y = y;
    for (int k = TRAIL - 1; k > 0; k--) {
      world.trail[i][k] = world.trail[i][k - 1];
      if (b->state != WAITING) oval(world.trail[i][k].x, world.trail[i][k].y, 3.4f - k * 0.5f, 3.4f - k * 0.5f, c, 20 - k * 4);
    }
    world.trail[i][0].x = x, world.trail[i][0].y = y;
    oval(x + 2, y + 5 + height, 4, 3, MIDNIGHT, 14);
    draw_ball(x, y, on_rail ? BALL_R + 1 : BALL_R, c);
    if (on_rail || s->room) continue;
    for (int py = fmaxf(0, y - 6); py < y + 7 && py < LCD_H; py++) // what stands in front of it
      for (int px = x - 6; px < x + 7; px++)
        if (px >= TX && px < TX + TW && world.cover[py][(px - TX) / 8] >> (px - TX) % 8 & 1) fb[py][px] = world.table[py][px - TX];
  }
  (void)g;
}

static void draw_worm(int mark, int ms) {
  float x = world.worm[0].x, y = world.worm[0].y, tx = arrow_at[mark][0], ty = arrow_at[mark][1] - 2;
  for (int step = ms / 8 + 1; step; step--) { // along the traces: across first, on a free row, then up or down
    float row = fabsf(x - tx) > 1 ? 126 : ty;
    if (fabsf(y - row) > 1) y += y < row ? 1 : -1;
    else if (fabsf(x - tx) > 1) x += x < tx ? 1 : -1;
    else break;
    memmove(&world.worm[1], &world.worm[0], sizeof world.worm - sizeof world.worm[0]);
    world.worm[0].x = x, world.worm[0].y = y;
  }
  for (int i = 5; i >= 0; i--) {
    float sx = world.worm[i * 6].x, sy = world.worm[i * 6].y + sinf(world.clock / 120.0f + i) * 0.8f - 2, r = i ? 3.6f : 5;
    oval(sx, sy, r + 0.8f, r + 0.8f, HEX(0x8E1746), 32), oval(sx, sy, r, r, i ? mix(MAGENTA, WHITE, i % 2 * 6) : MAGENTA, 32);
  }
  for (int k = -1; k <= 1; k += 2) {
    oval(x + k * 2, y - 3, 1.5f, 1.5f, WHITE, 32), box(x + k * 2, y - 3, 1, 1, 0);
    stroke(x + k * 2, y - 7, x + k * 4, y - 10, 0.5f, MAGENTA, 32);
  }
}

static void draw_incident(const game_t *g, int ms) {
  const bool blink = world.clock / 200 % 2;
  if (g->incident == WORM) draw_worm(g->mark, ms);
  if (g->incident == PHISHING)
    for (int i = 0; i < SHOTS; i++) {
      float x = arrow_at[i][0], y = arrow_at[i][1] - 3 + sinf(world.clock / 300.0f + i);
      bool fake = i == g->mark;
      box(x - 6, y - 4, 13, 9, fake ? blink ? AMBER_ : MAGENTA : SLATE);
      envelope(x, y, 6, 4, fake ? WHITE : STEEL);
      if (fake) outlined(x + 1, y - 13, 1, AMBER_, "!");
    }
  if (g->incident == BOTNET && blink)
    for (int i = 0; i < 3; i++) ring(bumpers[i][0], bumpers[i][1], 12, 1, AMBER_, 28, 0, false);
  if (g->incident == EXFILTRATION || g->zero) // stolen data leaves over the top
    for (int i = 0; i < 10; i++) {
      float a = fmodf(world.clock / 900.0f + i * 0.314f, 3.14159f);
      bool left = a < 1.57f;
      box((left ? 124 : 199) - 53 * cosf(a), 64 - 53 * sinf(a), 2, 2, MAGENTA);
    }
  if (g->zero)
    for (int i = 0; i < 12; i++) { // the swarm
      uint32_t h = (i + 1) * 2654435761u + world.clock / 350 * 40503u * (i + 3);
      box(95 + (h >> 8) % 118, 60 + (h >> 18) % 130, 3, 3, MAGENTA);
    }
}

static void draw_traffic(const game_t *g) { // data dots on secured traces, and the wave when one is secured
  for (int i = 0; i < INCIDENTS; i++) {
    if (!(g->closed >> i & 1)) continue;
    int at = world.clock / 30 % 40;
    for (int k = 0; k < 2; k++) {
      const int16_t *a = trace[i][k], *b = trace[i][k + 1];
      int length = abs(b[0] - a[0]) + abs(b[1] - a[1]);
      if (at < length) { box(a[0] + (b[0] - a[0]) * at / length, a[1] + (b[1] - a[1]) * at / length, 2, 2, WHITE); break; }
      at -= length;
    }
  }
  if (g->since_closed < 1000) {
    const int16_t *r = region_box[g->last_closed];
    for (int k = 0; k < 2; k++)
      ring(r[0] + r[2] / 2, r[1] + r[3] / 2, g->since_closed * 0.09f + k * 12, 0.8f, CYAN, 26 - g->since_closed / 40, 0, false);
  }
  if (g->since_pulse < 400)
    for (int k = 0; k < 3; k++) ring(154, 250 - g->since_pulse / 4 + k * 8, 30, 0.9f, CYAN, 28 - k * 8, 0, false);
}

// ---- Panels ----

static void label(int cx, int y, const char *s) { centred(cx, y, 1, STEEL, s); }

static void draw_network(const game_t *g, int cx, int cy) {
  static const int8_t at[INCIDENTS][2] = {{-16, -2}, {0, -17}, {-10, 17}, {16, -2}};
  bool core = g->storm_done || g->storm;
  for (int i = 0; i < INCIDENTS; i++) {
    bool closed = g->closed >> i & 1;
    for (int k = 0; k < 20; k++) if (closed || k % 5 < 3) box(cx + at[i][0] * k / 20, cy + at[i][1] * k / 20, 1, 1, closed ? CYAN : MAGENTA);
  }
  for (int i = 0; i <= INCIDENTS; i++) {
    bool good = i < INCIDENTS ? g->closed >> i & 1 : core;
    float x = cx + (i < INCIDENTS ? at[i][0] : 0), y = cy + (i < INCIDENTS ? at[i][1] : 0);
    oval(x, y, 4, 4, good ? CYAN : MAGENTA, 32);
    if (!good) oval(x, y, 2.4f, 2.4f, PANEL, 32);
  }
}

static void draw_panels(const game_t *g) {
  char s[32];
  lcd_fill(0, 0, TX, LCD_H, PANEL), lcd_fill(TX + TW, 0, TX, LCD_H, PANEL);
  ink_screen(0, 0, LCD_W, LCD_H);
  label(30, 12, "SCORE");
  if (g->score < 10000000) commas(s, g->score); // no room for them later
  else snprintf(s, sizeof s, "%d", g->score);
  digits(30, 23, WHITE, s);
  label(30, 52, "BALL");
  snprintf(s, sizeof s, g->extra ? "%d OF %d +%d" : "%d OF %d", g->number, BALLS, g->extra);
  centred(30, 64, 1, WHITE, s);
  label(30, 92, "UPTIME");
  snprintf(s, sizeof s, "X%d", g->uptime);
  centred(30, 104, 1, WHITE, s);
  label(30, 132, "COMBO");
  snprintf(s, sizeof s, "%dX", (const int[]){0, 1, 2, 3, 5}[g->combo]);
  centred(30, 144, 1, g->combo > 1 ? CYAN : WHITE, g->combo ? s : "-");
  if (g->combo) box(10, 155, 40 * g->combo_ms / COMBO_TIME, 2, CYAN);
  if (g->tilt > 60) centred(30, 180, 1, AMBER_, "SHAKING");

  label(290, 12, "INCIDENT");
  const char *name = "NONE";
  int done = 0, goal = 0, left = -1;
  if (g->incident >= 0) name = incident_names[g->incident], done = g->progress[g->incident], goal = incident_goal(g->incident), left = g->left_ms;
  if (g->storm) name = g->super_lit ? "SUPER" : "STORM", done = SHOTS - __builtin_popcount(g->lit), goal = SHOTS;
  if (g->zero) {
    name = "ZERO DAY", done = 0, goal = 2 * SHOTS, left = g->zero_ms;
    for (int i = 0; i < SHOTS; i++) done += g->zero_hits[i];
  }
  centred(290, 24, 1, goal ? AMBER_ : WHITE, name);
  snprintf(s, sizeof s, "%d OF %d", done, goal);
  if (goal) centred(290, 35, 1, AMBER_, s);
  label(290, 56, "TIME");
  snprintf(s, sizeof s, "%d", (left + 999) / 1000);
  if (left >= 0) centred(290, 68, 2, left < 10000 ? AMBER_ : WHITE, s);
  else centred(290, 71, 1, WHITE, "--");
  label(290, 100, "NETWORK");
  draw_network(g, 290, 136);
  label(290, 176, "PULSE");
  frame(270, 187, 41, 8, 1, g->pulse ? CYAN : STEEL);
  if (g->pulse) box(271, 188, 39, 6, CYAN);
  key_box(17, 225, 38, 13, WHITE, "PAUSE");
  if (!set.short_reach) key_box(265, 225, 38, 13, WHITE, "FLIP");
  if (g->played) return;
  centred(290, 200, 1, AMBER_, "POWER");
  frame(270, 210, 41, 10, 1, AMBER_);
  box(272, 212, 37 * g->meter, 6, AMBER_);
}

static void callout(const game_t *g) {
  static const uint16_t colours[] = {WHITE, CYAN, AMBER_, MAGENTA, VIOLET};
  if (g->say_ms > 0) {
    outlined(160, 148, strlen(g->say) > 16 ? 1 : 2, colours[g->say_colour], g->say);
    if (g->say_more[0]) outlined(160, 167, 1, WHITE, g->say_more);
  } else if (!g->played && g->mode == PLAYING && !g->charging && world.clock / 500 % 3) {
    outlined(160, 148, 2, AMBER_, "HOLD LAUNCH");
    outlined(160, 167, 1, WHITE, "THEN LET GO");
  }
}

// ---- The Sandbox ----

static void draw_sandbox(const game_t *g, int ms) {
  const sim_t *s = &g->sandbox;
  char t[24];
  lcd_fill(0, 0, LCD_W, 28, PANEL), lcd_fill(0, 28, LCD_W, LCD_H - 28, BOARD);
  for (int i = 0; i < 12; i++) lcd_fill(0, 28 + i * i * 2, LCD_W, 1, HEX(0x1D3562));
  for (int i = -14; i <= 14; i++)
    for (int y = 28; y < LCD_H; y++) lcd_pixel(160 + i * (y + 130) / 11, y, HEX(0x1D3562));
  ink_screen(0, 0, LCD_W, LCD_H);
  text(10, 10, 1, CYAN, "SANDBOX");
  snprintf(t, sizeof t, "%d", (g->mode_ms + 999) / 1000);
  centred(160, 7, 2, WHITE, t);
  snprintf(t, sizeof t, "%d OF %d", SAMPLES - __builtin_popcount(s->samples), SAMPLES);
  text(310 - text_width(t, 1), 10, 1, AMBER_, t);
  for (int i = 0; i < SAMPLES; i++) {
    if (!(s->samples >> i & 1)) continue;
    float x, y;
    sample_at(s, i, &x, &y);
    x += ROOM_X, y -= 3;
    oval(x + 2, y + 13, 9, 3, MIDNIGHT, 18);
    uint16_t c = (const uint16_t[]){MAGENTA, VIOLET, AMBER_}[i / 4];
    if (i / 4 == 0) {
      for (int k = -1; k <= 1; k++) stroke(x - 12, y + k * 6, x + 12, y - k * 6, 0.8f, c, 32);
      oval(x, y, 8, 8, c, 32);
    } else if (i / 4 == 1) SHAPE(c, {x, y - 10}, {x + 10, y}, {x, y + 10}, {x - 10, y});
    else oval(x, y, 9.5f, 9.5f, c, 32);
    for (int k = -1; k <= 1; k += 2) box(x + k * 3 - 1, y - 2, 2, 3, MIDNIGHT), stroke(x + k * 5, y - 5, x + k * 2, y - 3, 0.5f, MIDNIGHT, 32);
    box(x - 3, y + 4, 7, 1, MIDNIGHT);
  }
  for (int x = 0; x < 125; x++) // rail() would take as long as everything else together
    for (int side = 0, y = 158 + x * 43 / 124; side < 2; side++) {
      box(side ? LCD_W - 1 - x : x, y - 4, 1, 6, FACE);
      box(side ? LCD_W - 1 - x : x, y - 7, 1, 3, LIGHT);
    }
  key_box(17, 225, 38, 13, WHITE, "PAUSE"), key_box(79, 225, 38, 13, WHITE, "FLIP"), key_box(203, 225, 38, 13, WHITE, "FLIP");
  if (!set.short_reach) key_box(265, 225, 38, 13, WHITE, "FLIP");
  draw_flippers(s, ROOM_X, 0);
  draw_balls(g, s, ROOM_X, 0);
  for (int i = 0; i < s->events; i++)
    if (s->event[i].what == SAMPLE) sparks_at(s->event[i].x, s->event[i].y, 8, VIOLET);
  draw_sparks(ms, ROOM_X);
}

// ---- The whole picture of a game ----

static void draw_choice(const game_t *g) {
  char s[16];
  dim(TX, 0, TX + TW, LCD_H, 2);
  box(TX, 44, TW, 140, MIDNIGHT);
  centred(160, 54, 1, CYAN, "TERMINAL: PICK ONE");
  for (int i = 0; i < 2; i++) {
    int x = 64 + i * 99, k = g->offer[i];
    box(x, 74, 93, 92, HEX(0x142A48));
    frame(x, 74, 93, 92, 2, AMBER_);
    centred(x + 46, 86, 1, WHITE, incident_names[k]);
    float cx = x + 46, cy = 122;
    if (k == PHISHING) envelope(cx, cy, 15, 10, MAGENTA);
    if (k == BOTNET) for (int j = 0; j < 3; j++) frame(cx - 12, cy - 14 + j * 10, 25, 8, 2, MAGENTA), box(cx + 5, cy - 11 + j * 10, 3, 2, CYAN);
    if (k == WORM) for (int j = 0; j < 6; j++) oval(cx - 18 + j * 7, cy + (j % 2 ? 3 : -1), 5, 5, mix(MAGENTA, WHITE, j % 2 * 6), 32);
    if (k == EXFILTRATION) for (int j = 0; j < 3; j++) oval(cx, cy + 9 - j * 9, 14, 5, MIDNIGHT, 32), ring(cx, cy + 9 - j * 9, 9, 1, MAGENTA, 32, 0, false);
    centred(x + 46, 150, 1, STEEL, (const char *const[]){"SAVES MAIL", "SAVES WEB", "SAVES THE LAN", "SAVES DATA"}[k]);
  }
  snprintf(s, sizeof s, "%d SEC", (g->mode_ms + 999) / 1000);
  centred(160, 172, 1, WHITE, s);
  const char *second = incident_names[g->offer[1]];
  keys("PAUSE", incident_names[g->offer[0]], 0, second, second);
}

static void draw_lock_breaking(int t) {
  dim(TX, 0, TX + TW, LCD_H, 2);
  ink_screen(TX, 0, TX + TW, LCD_H);
  float d = t < 250 ? 0 : (t - 250) * 0.03f;
  uint16_t back = HEX(0x8E1746);
  for (int s = -1; s <= 1; s += 2) {
    float x = 160 + s * d, y = 100 + fabsf(d) * 0.4f;
    ring(x, y - 28, 24, 5, WHITE, 32, s, false), stroke(x + s * 24, y - 28, x + s * 24, y - 10, 5, WHITE, 32);
    for (int k = 1; k >= 0; k--) {
      uint16_t c = k ? back : MAGENTA;
      float o = y + k * 6;
      if (s < 0) SHAPE(c, {x - 42, o - 14}, {x + 3, o - 14}, {x - 6, o + 42}, {x - 42, o + 42});
      else SHAPE(c, {x + 3, o - 14}, {x + 42, o - 14}, {x + 42, o + 42}, {x - 6, o + 42});
    }
    text(x + (s < 0 ? -32 : 12), y + 8, 2, back, (const char[4][3]){"#?", "!Z", "%&", "$7"}[(t / 120 + (s > 0)) % 4]);
  }
}

static void draw_bonus(const game_t *g) {
  char s[24];
  int shown = g->mode_ms > BONUS_TIME - 1200 ? (int)((float)g->bonus * (BONUS_TIME - g->mode_ms) / 1200) : g->bonus;
  dim(TX, 0, TX + TW, LCD_H, 1);
  box(80, 78, 160, 84, MIDNIGHT), frame(80, 78, 160, 84, 1, CYAN);
  centred(160, 88, 1, CYAN, "BALL BONUS");
  snprintf(s, sizeof s, "%d SHOTS X %d", g->majors, g->uptime);
  centred(160, 104, 1, STEEL, s);
  centred(160, 120, 2, WHITE, commas(s, shown));
  keys("PAUSE", "SKIP", 0, "SKIP", "SKIP");
}

static void draw_panic(const game_t *g) {
  static const char *const lines[] = {"KERNEL PANIC - NOT SYNCING: TILT", "", "CPU 0: TOO MUCH SHAKING", "CALL TRACE:", "NUDGE_TABLE+0X3", "NUDGE_TABLE+0X3",
    "NUDGE_TABLE+0X3", "PLAYER_IS_ANGRY+0X1", "", "FLIPPERS: OFFLINE", "BONUS: LOST", "", "RESTARTING..."};
  lcd_fill(0, 0, LCD_W, LCD_H, HEX(0x38081E));
  ink_screen(0, 0, LCD_W, LCD_H);
  for (int i = 0; i < 13 && i < g->mode_ms / 90; i++) text(20, 28 + i * 14, 1, i == 0 ? HEX(0xFF9DBE) : i == 12 ? AMBER_ : WHITE, lines[i]);
  key_box(17, 225, 38, 13, WHITE, "PAUSE");
  for (int i = 0; i < 3; i++) if (g->sim.ball[i].state >= LIVE) oval(g->sim.ball[i].x, g->sim.ball[i].y, 4, 4, STEEL, 32);
}

__attribute__((optimize("no-tree-loop-distribute-patterns")))
static void table_show(void) {
  for (int y = 0; y < LCD_H; y++)
    for (int x = 0; x < TW; x += 8) memcpy(&fb[y][TX + x], &world.table[y][x], 16);
}

static void effects(const game_t *g, int ms) {
  world.clock += ms;
  for (int i = 0; i < 3; i++) if (world.rack_ms[i] > 0) world.rack_ms[i] -= ms;
  for (int i = 0; i < g->sim.events; i++) {
    const event_t *e = &g->sim.event[i];
    if (e->what == BUMPER) world.rack_ms[e->which] = 60, sparks_at(e->x, e->y - 6, 6, AMBER_);
    if (e->what == SLING) sparks_at(e->x, e->y, 3, AMBER_);
    if (e->what == PATCH) sparks_at(e->x + 4, e->y, 6, CYAN);
    if (e->what == CORE) sparks_at(e->x, e->y - 4, 6, MAGENTA);
  }
  if (g->since_jackpot < ms) sparks_at(160, 120, SPARKS, VIOLET);
  if (g->nudge_x != 0 || g->nudge_y != 0) world.shake = 2;
}

static void draw_game(const game_t *g, int ms) {
  effects(g, ms);
  if (g->mode == PANIC) { draw_panic(g); return; }
  if (g->mode == SANDBOX) { draw_sandbox(g, ms); callout(g); return; }
  table_update(g, false);
  table_show();
  draw_panels(g);
  ink_screen(TX, 0, TX + TW, LCD_H);
  int dx = world.shake ? lroundf(g->nudge_x * 2) : 0, dy = world.shake ? lroundf(g->nudge_y * 2) : 0;
  if (world.shake) world.shake--;
  if (!g->played) key_box(139, 227, 42, 13, AMBER_, "LAUNCH");
  else if (g->pulse) key_box(139, 227, 42, 13, CYAN, "PULSE");
  draw_traffic(g);
  draw_incident(g, ms);
  draw_flippers(&g->sim, dx, dy);
  draw_balls(g, &g->sim, dx, dy);
  draw_sparks(ms, 0);
  bool held = false;
  for (int i = 0; i < 3; i++) held |= g->sim.ball[i].state == IN_CORE;
  if (g->mode == CHOOSING) draw_choice(g);
  else if (g->mode == BONUS) draw_bonus(g);
  else if (g->since_crack < 1000) draw_lock_breaking(g->since_crack);
  else if (held) dim(TX, 0, TX + TW, LCD_H, 1);
  if (g->since_jackpot < 120) { // one flash per jackpot, far below three per second
    if (set.calm) frame(TX, 0, TW, LCD_H, 4, VIOLET);
    else for (int y = 0; y < LCD_H; y++) for (int x = TX; x < TX + TW; x++) fb[y][x] = (fb[y][x] >> 1 & 0x7BEF) + (VIOLET >> 1 & 0x7BEF);
  }
  if (g->mode == PLAYING) callout(g);
}

// ---- LEDs: row 0 is at the top, 6 at the bottom ----

static void leds_show(uint16_t left[7], uint16_t right[7]) {
  static const uint8_t share[3] = {10, 28, 70};
  led_rgb_t leds[LED_COUNT];
  for (int i = 0; i < 7; i++) {
    uint16_t c[2] = {left[i], right[i]};
    for (int s = 0; s < 2; s++) {
      int k = share[set.leds];
      leds[s ? 13 - i : i] = (led_rgb_t){(c[s] >> 11) * k / 31, (c[s] >> 5 & 63) * k / 63, (c[s] & 31) * k / 31};
    }
  }
  badge_leds(leds);
}

static void leds_plain(uint16_t c) {
  uint16_t l[7];
  for (int i = 0; i < 7; i++) l[i] = c;
  leds_show(l, l);
}

static void leds_circle(void) { // down the left, up the right
  uint16_t l[7] = {0}, r[7] = {0};
  int at = world.clock / 90 % 14;
  if (at < 7) l[at] = CYAN;
  else r[13 - at] = CYAN;
  leds_show(l, r);
}

static void leds_game(const game_t *g) {
  uint16_t l[7] = {0}, r[7] = {0};
  if (g->mode == PANIC) {
    for (int i = 0; i < 7 - (g->mode_ms - 800) / 250; i++) if (i < 7) l[i] = r[i] = MAGENTA;
  } else if (g->since_alert < 800) {
    for (int i = 0; i < 7; i++) l[i] = r[i] = g->since_alert / 200 % 2 ? 0 : AMBER_;
  } else if (g->since_leak < 560) {
    (g->leak_side ? r : l)[g->since_leak / 80] = MAGENTA;
  } else if (g->since_jackpot < 600 || g->since_crack < 1000) {
    static const uint16_t colours[] = {WHITE, VIOLET, MAGENTA, CYAN, AMBER_};
    for (int i = 0; i < 7; i++) l[i] = colours[(i + world.clock / (set.calm ? 400 : 80)) % 5], r[i] = colours[(i * 3 + world.clock / (set.calm ? 400 : 80)) % 5];
  } else if (g->since_orbit < 700) {
    int at = g->since_orbit / 50; // up one side, down the other
    uint16_t *first = g->orbit_side ? r : l, *second = g->orbit_side ? l : r;
    if (at < 7) first[6 - at] = CYAN;
    else second[at - 7] = CYAN;
  } else if (g->mode == SANDBOX) {
    int left = (g->mode_ms * 7 + SANDBOX_TIME - 1) / SANDBOX_TIME;
    for (int i = 7 - left; i < 7; i++) if (i >= 0) l[i] = r[i] = VIOLET;
  } else if (!g->played) {
    for (int i = 6; i > 6 - (int)(g->meter * 7.99f) && i >= 0; i--) l[i] = r[i] = CYAN;
  } else if (g->since_closed < 1000) {
    for (int i = 0; i < 7; i++) l[i] = r[i] = CYAN;
  } else {
    if (g->zero || g->incident >= 0) {
      int whole = g->zero ? ZERO_TIME : incident_time(g), left = ((g->zero ? g->zero_ms : g->left_ms) * 7 + whole - 1) / whole;
      for (int i = 7 - left; i < 7; i++) if (i >= 0) r[i] = g->zero ? MAGENTA : AMBER_;
    }
    for (int i = 0; i < (const int[]){0, 1, 3, 5, 7}[g->combo]; i++) l[6 - i] = CYAN;
    if (g->save_ms > 0 && !g->zero) {
      int beat = world.clock / (g->save_ms < 3000 ? 12 : 30) % 64, glow = beat < 32 ? beat : 63 - beat;
      l[6] = mix(0, CYAN, glow);
      if (g->incident < 0) r[6] = l[6];
    }
  }
  leds_show(l, r);
}

// ---- Input ----

static input_t in;
static uint32_t seen_ms; // buttons up to here are used

// Shows the picture, then collects every ms of buttons since the last call. Returns how many ms that was.
static int next_frame(uint8_t *pressed) {
  *pressed = badge_frame();
  uint32_t now = badge_ms();
  int ms = now - seen_ms;
  if (ms > MAX_MS) ms = MAX_MS; // a slow frame slows the game down
  for (int i = 0; i < ms; i++) in.held[i] = badge_held_at(now - ms + 1 + i);
  seen_ms = now;
  in.has_tilt = badge_tilt(&in.right, &in.down);
  in.lean = !set.no_lean;
  in.short_reach = set.short_reach;
  in.sensitivity = set.sensitivity;
  return ms;
}

// ---- Screens ----

typedef struct { int score, handle; } best_t; // handle: three letters, five bits each

static void best_load(best_t best[5]) {
  for (int i = 0; i < 5; i++) best[i] = (best_t){save_load(SAVE_PATCH_TOP + 2 * i), save_load(SAVE_PATCH_TOP + 2 * i + 1)};
}

static const char *handle_text(char out[4], int handle) {
  for (int i = 0; i < 3; i++) out[i] = 'A' + (handle >> (5 * i) & 31) % 26;
  out[3] = 0;
  return out;
}

static void best_add(int score, int handle) {
  best_t best[5];
  best_load(best);
  int at = 5;
  while (at && score > best[at - 1].score) at--;
  for (int i = 4; i > at; i--) best[i] = best[i - 1];
  if (at < 5) best[at] = (best_t){score, handle};
  for (int i = at; i < 5; i++) save_store(SAVE_PATCH_TOP + 2 * i, best[i].score), save_store(SAVE_PATCH_TOP + 2 * i + 1, best[i].handle);
}

static void settings_load(void) {
  int v = save_load(SAVE_PATCH_SETTINGS) ^ 0x50; // so that nothing saved means normal sensitivity and brightness
  set.short_reach = v & 1, set.no_lean = v >> 1 & 1, set.calm = v >> 2 & 1;
  set.sensitivity = (v >> 4 & 3) % 3, set.leds = (v >> 6 & 3) % 3;
}

static void settings_save(void) {
  save_store(SAVE_PATCH_SETTINGS, (set.short_reach | set.no_lean << 1 | set.calm << 2 | set.sensitivity << 4 | set.leds << 6) ^ 0x50);
}

static void boot(void) {
  static const char *const lines[6][2] = {{"PATCH NIGHT OS 1.0", ""}, {"MAIL .........", "OK"}, {"WEB ..........", "OK"}, {"OFFICE LAN ...", "OK"}, {"DATABASE .....", "NO REPLY"}, {"CORE .........", "LOCKED"}};
  uint8_t pressed = 0;
  for (int t = 0; t < 2300 && !pressed; t += next_frame(&pressed)) {
    lcd_fill(0, 0, LCD_W, LCD_H, MIDNIGHT);
    ink_screen(0, 0, LCD_W, LCD_H);
    for (int i = 0; i < 6 && i * 220 <= t; i++) {
      text(20, 24 + i * 14 + (i ? 6 : 0), 1, STEEL, lines[i][0]);
      if (t > i * 220 + 100) text(20 + 15 * 6, 24 + i * 14 + 6, 1, i < 4 ? CYAN : MAGENTA, lines[i][1]);
    }
    bool alarm = t > 1500;
    if (alarm) {
      for (int k = 0; k < 2; k++) dashed(18, 128 + k * 60, 302, 128 + k * 60, MAGENTA, false), dashed(18 + k * 284, 128, 18 + k * 284, 188, MAGENTA, false);
      centred(160, 142, 2, MAGENTA, "INTRUSION DETECTED");
      centred(160, 166, 2, WHITE, "02:00");
    }
    if (t / 250 % 2) box(20, 206, 6, 9, CYAN);
    leds_plain(alarm && t < 1900 ? MAGENTA : 0);
  }
}

static void row(int y, bool at, const char *name, const char *value) {
  if (at) box(30, y - 4, 260, 15, HEX(0x142A48));
  text(38, y, 1, at ? WHITE : STEEL, name);
  text(282 - text_width(value, 1), y, 1, at ? AMBER_ : LIGHT, value);
}

static float *const sliders[4] = {&tune.gravity, &tune.bounce, &tune.flip_ms, &tune.fan_out};
static const float slider_step[4] = {10, 0.05f, 5, 0.05f};

static bool tuned(void) { return memcmp(&tune, &tune_default, sizeof tune); }

static void workbench(void) {
  static const char *const names[5] = {"GRAVITY", "WALL BOUNCE", "FLIPPER UP TIME", "FAN-OUT", "FACTORY SETTINGS"};
  static const float low[4] = {150, 0, 25, 1}, high[4] = {450, 0.8f, 100, 1.8f};
  uint8_t pressed = 0;
  for (int at = 0;; next_frame(&pressed)) {
    char s[24];
    if (pressed & BTN_MENU) return;
    if (pressed & BTN_UP) at = (at + 4) % 5;
    if (pressed & BTN_DOWN) at = (at + 1) % 5;
    if (at == 4 && pressed & BTN_RIGHT) tune = tune_default;
    if (at < 4 && pressed & (BTN_LEFT | BTN_RIGHT)) {
      float v = *sliders[at] + (pressed & BTN_RIGHT ? slider_step[at] : -slider_step[at]);
      *sliders[at] = fmaxf(low[at], fminf(high[at], v));
    }
    lcd_fill(0, 0, LCD_W, LCD_H, MIDNIGHT);
    ink_screen(0, 0, LCD_W, LCD_H);
    centred(160, 18, 2, CYAN, "WORKBENCH");
    for (int i = 0; i < 5; i++) {
      int v = i < 4 ? lroundf(*sliders[i] * (i % 2 ? 100 : 1)) : 0; // no %f in the firmware
      if (i == 1 || i == 3) snprintf(s, sizeof s, "%d.%02d", v / 100, v % 100);
      else snprintf(s, sizeof s, i == 0 ? "%d" : "%d MS", v);
      row(56 + i * 20, at == i, names[i], i < 4 ? s : "");
    }
    centred(160, 190, 1, STEEL, "UNTIL THE BADGE IS SWITCHED OFF.");
    centred(160, 202, 1, STEEL, "CHANGED TABLES SET NO HIGH SCORES.");
    keys("BACK", "^", "_", at < 4 ? "<" : 0, at < 4 ? ">" : "RESET");
  }
}

static void settings(void) {
  static const char *const names[6] = {"RIGHT FLIPPER", "NUDGE SENSITIVITY", "LEAN", "LED BRIGHTNESS", "REDUCED FLASHING", "WORKBENCH"};
  static const char *const levels[3] = {"LOW", "NORMAL", "HIGH"};
  uint8_t pressed = 0;
  for (int at = 0;; next_frame(&pressed)) {
    int by = pressed & BTN_RIGHT ? 1 : pressed & BTN_LEFT ? 2 : 0; // 2 is one back, of three
    if (pressed & BTN_MENU) break;
    if (pressed & BTN_UP) at = (at + 5) % 6, by = 0;
    if (pressed & BTN_DOWN) at = (at + 1) % 6, by = 0;
    if (by && at == 0) set.short_reach = !set.short_reach;
    if (by && at == 1) set.sensitivity = (set.sensitivity + by) % 3;
    if (by && at == 2) set.no_lean = !set.no_lean;
    if (by && at == 3) set.leds = (set.leds + by) % 3;
    if (by && at == 4) set.calm = !set.calm;
    if (at == 5 && pressed & BTN_RIGHT) { workbench(); pressed = 0; }
    lcd_fill(0, 0, LCD_W, LCD_H, MIDNIGHT);
    ink_screen(0, 0, LCD_W, LCD_H);
    centred(160, 18, 2, CYAN, "SETTINGS");
    const char *values[6] = {set.short_reach ? "FOURTH BUTTON" : "FOURTH AND FIFTH BUTTON", levels[set.sensitivity], set.no_lean ? "OFF" : "ON", levels[set.leds], set.calm ? "ON" : "OFF", tuned() ? "CHANGED" : ""};
    for (int i = 0; i < 6; i++) row(50 + i * 20, at == i, names[i], values[i]);
    keys("BACK", "^", "_", at < 5 ? "<" : 0, at < 5 ? ">" : "OPEN");
    leds_plain(CYAN);
  }
  settings_save();
}

// Returns true if the player quits.
static bool pause_screen(const game_t *g) {
  uint8_t pressed = 0;
  char s[32];
  bool quit = false;
  for (bool first = true;; first = false) {
    if (pressed & BTN_MENU || (pressed & BTN_RIGHT && !quit)) break;
    if (pressed & BTN_RIGHT) return true;
    if (pressed & (BTN_UP | BTN_DOWN)) quit = !quit;
    if (first) dim(0, 0, LCD_W, LCD_H, 2);
    ink_screen(0, 0, LCD_W, LCD_H);
    box(50, 30, 220, 176, MIDNIGHT), frame(50, 30, 220, 176, 1, CYAN);
    centred(160, 40, 2, CYAN, "PAUSED");
    for (int i = 0; i < INCIDENTS; i++) {
      bool closed = g->closed >> i & 1;
      text(64, 66 + i * 12, 1, closed ? CYAN : STEEL, incident_names[i]);
      snprintf(s, sizeof s, i == g->incident ? "RUNNING %d OF %d" : "%d OF %d", g->progress[i], incident_goal(i));
      const char *state = closed ? "SECURED" : s;
      text(256 - text_width(state, 1), 66 + i * 12, 1, closed ? CYAN : i == g->incident ? AMBER_ : MAGENTA, state);
    }
    text(64, 114, 1, STEEL, "CORE LOCK");
    snprintf(s, sizeof s, "%d OF %d", g->lock_hits, g->lock_need);
    const char *lock = g->storm ? "STORM" : g->sim.core_open ? "OPEN" : s;
    text(256 - text_width(lock, 1), 114, 1, MAGENTA, lock);
    const char *goal = g->zero ? "HIT EVERY SHOT TWICE" : g->storm ? "HIT THE LIT SHOTS" : g->zero_lit ? "TERMINAL: ZERO DAY" : g->sim.core_open ? "SHOOT THE OPEN CORE" :
                       g->incident >= 0 ? "HIT WHAT FLASHES" : g->terminal ? "SHOOT THE TERMINAL" : "DROP THE PATCH TARGETS";
    centred(160, 134, 1, WHITE, goal);
    for (int i = 0; i < 2; i++) {
      box(100, 150 + i * 22, 120, 17, quit == i ? HEX(0x142A48) : PANEL), frame(100, 150 + i * 22, 120, 17, 1, quit == i ? AMBER_ : SLATE);
      centred(160, 155 + i * 22, 1, quit == i ? WHITE : STEEL, i ? "QUIT" : "RESUME");
    }
    keys("RESUME", "^", "_", 0, "SELECT");
    leds_plain(0);
    next_frame(&pressed);
  }
  for (int t = 2999, ms = 20; t > 0; t -= ms) {
    draw_game(g, 0);
    ink_screen(0, 0, LCD_W, LCD_H);
    snprintf(s, sizeof s, "%d", t / 1000 + 1);
    outlined(160, 96, 5, AMBER_, s);
    ms = next_frame(&pressed);
  }
  return false;
}

static void frame_report(const char *title) {
  lcd_fill(0, 0, LCD_W, LCD_H, MIDNIGHT);
  ink_screen(0, 0, LCD_W, LCD_H);
  box(40, 12, 240, 200, PANEL), frame(40, 12, 240, 200, 2, CYAN);
  centred(160, 22, 2, CYAN, title);
}

static void draw_best(const best_t best[5], int y) {
  char s[24], h[4];
  for (int i = 0; i < 5; i++) {
    snprintf(s, sizeof s, "%d  %s", i + 1, best[i].score ? handle_text(h, best[i].handle) : "---");
    text(72, y + i * 16, 1, i ? LIGHT : AMBER_, s);
    commas(s, best[i].score);
    text(248 - text_width(s, 1), y + i * 16, 1, i ? WHITE : AMBER_, s);
  }
}

typedef enum { AGAIN, TITLE, LEAVE } next_t;

static next_t report(const game_t *g) {
  best_t best[5];
  char s[32], h[4];
  best_load(best);
  bool enter = g->score > best[4].score && !tuned();
  int letter[3] = {0}, at = 0;
  uint8_t pressed = 0;
  for (;; next_frame(&pressed)) {
    if (enter) {
      if (pressed & BTN_UP) letter[at] = (letter[at] + 1) % 26;
      if (pressed & BTN_DOWN) letter[at] = (letter[at] + 25) % 26;
      if (pressed & BTN_LEFT && at) at--;
      if (pressed & BTN_RIGHT && ++at == 3) {
        best_add(g->score, letter[0] | letter[1] << 5 | letter[2] << 10);
        best_load(best);
        enter = false;
        pressed = 0;
      }
    }
    if (!enter && pressed & BTN_RIGHT) return AGAIN;
    if (pressed & BTN_MENU) return TITLE;
    frame_report("INCIDENT REPORT");
    const char *names[4] = {"SCORE", "INCIDENTS CLOSED", "BEST COMBO", "ZERO DAY"};
    for (int i = 0; i < 4; i++) {
      if (i == 0) commas(s, g->score);
      if (i == 1) snprintf(s, sizeof s, "%d", g->closed_total);
      const char *v = i < 2 ? s : i == 2 ? combo_names[g->best_combo] : g->zero_won ? "CONTAINED" : "NOT REACHED";
      text(54, 46 + i * 14, 1, STEEL, names[i]), text(266 - text_width(v, 1), 46 + i * 14, 1, WHITE, v);
    }
    if (enter) {
      centred(160, 110, 1, STEEL, "RANK");
      centred(160, 122, 2, AMBER_, rank_names[rank_of(g->score)]);
      centred(160, 148, 1, STEEL, "ENTER HANDLE");
      handle_text(h, letter[0] | letter[1] << 5 | letter[2] << 10);
      for (int i = 0; i < 3; i++) {
        frame(125 + i * 24, 160, 21, 24, 1, i == at ? AMBER_ : STEEL);
        char one[2] = {h[i]};
        centred(136 + i * 24, 165, 2, i <= at ? WHITE : SLATE, one);
      }
    } else {
      centred(160, 103, 1, AMBER_, rank_names[rank_of(g->score)]);
      draw_best(best, 120);
    }
    if (enter) keys("TITLE", "^", "_", at ? "<" : 0, at < 2 ? ">" : "DONE");
    else keys("TITLE", 0, 0, 0, "AGAIN");
    leds_plain(CYAN);
  }
}

static next_t title(void) {
  game_t *g = &world.game;
  best_t best[5];
  best_load(best);
  game_start(g);
  uint8_t pressed = 0;
  table_update(g, true);
  for (int ms = 0;; ms = next_frame(&pressed)) {
    if (pressed & BTN_RIGHT) return AGAIN;
    if (pressed & BTN_LEFT) return LEAVE;
    if (pressed & BTN_MENU) {
      settings();
      pressed = 0;
      continue;
    }
    input_t pilot = {0}; // the table plays itself
    uint8_t held = g->mode == SANDBOX ? sim_pilot(&g->sandbox) : sim_pilot(&g->sim);
    if (!g->played && g->sim.ball[2].state == WAITING && g->meter < 0.5f) held |= BTN_DOWN;
    memset(pilot.held, held, sizeof pilot.held);
    if (ms) game_tick(g, &pilot, ms);
    if (g->mode == OVER) game_start(g);
    g->say_ms = 0;
    draw_game(g, ms);
    lcd_fill(0, 0, TX, LCD_H, MIDNIGHT), lcd_fill(TX + TW, 0, TX, LCD_H, MIDNIGHT);
    dim(0, 0, LCD_W, LCD_H, 1);
    ink_screen(0, 0, LCD_W, LCD_H);
    if (world.clock / 7000 % 2) {
      frame_report("TOP OF THE SHIFT");
      draw_best(best, 66);
    } else {
      dim(0, 64, LCD_W, 128, 2);
      centred(160, 74, 4, CYAN, "PATCH NIGHT");
      centred(160, 112, 1, WHITE, "THE NETWORK IS DOWN. YOU ARE ON CALL.");
    }
    keys("SETTINGS", 0, 0, "EXIT", "START");
    leds_circle();
  }
}

static next_t shift(void) { // one game
  game_t *g = &world.game;
  uint8_t pressed;
  int menu_ms = 0;
  game_start(g);
  memset(world.spark, 0, sizeof world.spark);
  table_update(g, true);
  for (int ms = 0; g->mode != OVER; ms = next_frame(&pressed)) {
    if (ms) {
      for (int i = 0; i < ms; i++) menu_ms = in.held[i] & BTN_MENU ? menu_ms + 1 : 0;
      if (menu_ms >= 300) { // a tap is ignored: MENU is next to the left flipper
        menu_ms = 0;
        if (pause_screen(g)) return TITLE;
        g->before = badge_buttons();
        continue;
      }
      game_tick(g, &in, ms);
    }
    draw_game(g, ms);
    leds_game(g);
  }
  return report(g);
}

void patch_run(void) {
  memset(bg, 0, sizeof bg);
  rng = badge_ms() | 1; // 0 until some game sets it, and then rnd() gives only zeros
  for (int i = 0; i < WORM_TRACK; i++) world.worm[i].x = CORE_X, world.worm[i].y = 126;
  settings_load();
  seen_ms = badge_ms();
  boot();
  for (next_t next = TITLE; next != LEAVE;) next = next == TITLE ? title() : shift();
  leds_all(0, 0, 0);
}
