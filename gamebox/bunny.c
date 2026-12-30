// Bunny Run: hop over endless roads, railways, rivers and other dangers, seen in perspective from behind.
// World units are cells: x to the right (0 = middle), z forward (row r spans r - 0.5 to r + 0.5), h up.
// test/test_bunny.c proves that random worlds can be crossed.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// Feel of the game: tune these on the badge.
#define HOP 0.16f         // seconds per hop
#define CAR_SPEED 1.3f    // cells/s at the start...
#define CAR_SPEED_UP 2.2f // ...plus at most this much later on
#define LOG_SPEED 0.6f
#define LOG_SPEED_UP 0.8f
#define TRAIN_SPEED 20.0f
#define TRAIN_SPEED_UP 6.0f
#define TRAIN_WARNING 1.0f // seconds of warning before a train or police car comes into view
#define POLICE_SPEED 6.0f  // at least; otherwise twice the usual
#define PAD_TIME 1.0f     // seconds until a lily pad sinks under the bunny
#define FOX_WALK 1.2f     // cells/s on patrol
#define FOX_RUN 4.0f
#define FOX_RUN_UP 2.0f
#define FOX_NOTICE 0.5f   // seconds before it starts running
#define SWAMP_SLOW 2      // times longer hops
#define WIND_EVERY 14.0f  // seconds between gusts, from row WIND_FROM on
#define WIND_WARNING 1.5f
#define WIND_FROM (START + 30)
#define NIGHT_EVERY 100   // rows
#define NIGHT_ROWS 40
#define CARROT 5          // points
#define PATIENCE 5.0f     // the eagle comes after this many seconds in the open, plus up to 2 at random...
#define PATIENCE_CUT 2.5f // ...minus up to this much later on
#define DIVE 1.5f         // seconds from the eagle appearing to the catch

// Camera: a ground point `d` cells away is drawn at y = HORIZON + GROUND / d.
#define NEAR 7.67f // distance to the bunny
#define HORIZON -94
#define GROUND 2200.0f
#define WIDE 280.0f
#define TALL 220.0f

#define EDGE 4      // columns -EDGE to EDGE can be hopped on
#define LOOP 30.0f  // lane length; wider than the farthest visible row, so nothing pops up
#define TRACK 110.0f // the same for railways: one train every 4 to 6 seconds
#define BEAT 60.0f   // and for police cars
#define ALL ((1 << (2 * EDGE + 1)) - 1)
#define ROWS_KEPT 32
#define START 8
#define BACK 6      // how far the bunny may retreat
#define MAX_THINGS 10

#define WHITE RGB(255, 255, 255)
#define SKY RGB(150, 205, 235)

typedef enum { GRASS, ROAD, RIVER, TRENCH, RAIL, POND, ICE, SWAMP, GEYSER, BRIDGE } ground_t;
typedef enum { ALIVE, HIT, DROWNED, SWEPT, CAUGHT, EATEN, BITTEN, BLASTED } fate_t;

typedef enum { CARS, TRACTOR, POLICE } traffic_t;

typedef struct {
  ground_t kind;
  traffic_t traffic; // on a road
  bool fence;     // along the edge nearest to the player
  bool fox;       // patrols this row, x[0] = where on its round it starts
  uint8_t carrot; // column + EDGE + 1, 0 = none
  uint16_t holes; // columns with a hole in the fence, or with a geyser
  uint16_t open;  // columns to stand on: planks, lily pads, the bridge, no rock, no hay bale
  float speed;    // of the cars, logs or train, cells/s
  int count;
  float x[MAX_THINGS]; // geysers and bridges: x[0] shifts their rhythm
  float len[MAX_THINGS];
  uint8_t tint[MAX_THINGS];
} row_t;

static row_t rows[ROWS_KEPT];
static int made; // rows generated so far
static float now, cam;

static struct {
  float x, z, from_x, to_x, hop, hop_time; // hop runs from 0 to 1, 1 = sitting
  bool slide;
  int row, from_row, best, face_x, face_z;
  float patience, eagle; // eagle: 0 = away, 1 = has the bunny
  float sink;            // 0 to 1, how far the lily pad under the bunny has sunk
  int fox_row;           // the last fox met; all others just patrol
  float fox_x, alert;    // alert: seconds since that fox saw the bunny
  int bonus;
  float treat;           // seconds left to show the bonus
  fate_t fate;
} b;

static row_t *row_at(int r) { return &rows[r & (ROWS_KEPT - 1)]; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float hardness(int r) { return r <= START ? 0 : (r - START) / (r - START + 80.0f); } // 0 to 1

// --- World ---

static row_t *add_row(ground_t kind) {
  row_t *l = row_at(made++);
  memset(l, 0, sizeof *l);
  l->kind = kind;
  l->open = ALL;
  return l;
}

static uint16_t random_columns(int n) {
  uint16_t mask = 0;
  while (n--) mask |= 1 << rnd(2 * EDGE + 1);
  return mask;
}

// Fences the row just added.
static void add_fence(row_t *l) {
  uint16_t ways = l->open & row_at(made - 2)->open; // columns free of hay on both sides; roads have 2+ lanes, so no hay has two fences
  l->fence = true;
  l->holes = random_columns(hardness(made) < 0.4f ? 4 : 3);
  if (!(l->holes & ways)) l->holes |= ways & -ways; // one more hole, where hay cannot block it
}

static void fill_lane(row_t *l, float speed, bool left) {
  float hard = hardness(made);
  l->speed = speed * (60 + rnd(91)) / 100 * (left ? -1 : 1); // every lane has its own multiplier
  for (float at = 0; l->count < MAX_THINGS; l->count++) {
    float len, gap;
    if (l->kind == ROAD) {
      len = rnd(4) ? 1.6f : 2.8f; // car or truck
      gap = 4.5f - 1.5f * hard + rnd(40) / 10.0f;
    } else {
      len = 2.4f - 0.6f * hard + rnd(18) / 10.0f;
      gap = 1.4f + 0.6f * hard + rnd(15) / 10.0f;
    }
    if (at + len + gap > LOOP) break;
    l->x[l->count] = at + len / 2;
    l->len[l->count] = len;
    l->tint[l->count] = made > START + 25 ? rnd(256) : 128 + rnd(128); // see is_croc()
    at += len + gap;
  }
}

// A lane with a single vehicle: a slow tractor dropping hay bales, or a police car.
static void special_lane(row_t *l, traffic_t traffic) {
  int dir = rnd(2) ? 1 : -1;
  l->traffic = traffic;
  l->count = 1;
  if (traffic == TRACTOR) {
    l->len[0] = 2.4f;
    l->speed = dir * (0.9f + rnd(5) / 10.0f);
    l->x[0] = dir * (rnd(6) - 14) - l->speed * now; // starts off screen
    l->open = random_columns(6);
  } else {
    l->len[0] = 1.6f;
    l->speed = dir * fmaxf(POLICE_SPEED, 2 * (CAR_SPEED + CAR_SPEED_UP * hardness(made)));
    l->x[0] = rnd((int)BEAT);
  }
}

// One obstacle and the grass behind it.
static void add_section(void) {
  int pick = made < START + 4 ? 0 : rnd(made < START + 20 ? 15 : 19), first = made;
  float hard = hardness(made);
  bool left = rnd(2);
  if (pick < 6) {
    for (int i = 0, lanes = 2 + rnd(2 + (int)(3 * hard)); i < lanes; i++) {
      row_t *l = add_row(ROAD);
      int special = made > START + 15 ? rnd(12) : 2;
      if (special == 1 && row_at(made - 2)->traffic == TRACTOR) special = 2; // the hay of two in a row could leave no way
      if (special < 2) special_lane(l, special ? TRACTOR : POLICE);
      else fill_lane(l, CAR_SPEED + CAR_SPEED_UP * hard, rnd(2));
      if (i == 0 && !row_at(made - 2)->fox && !rnd(4)) add_fence(l);
    }
  } else if (pick < 9) { // neighbours drift in opposite directions, so their logs always meet
    for (int i = 0, lanes = 1 + rnd(2 + (int)(2 * hard)); i < lanes; i++)
      fill_lane(add_row(RIVER), LOG_SPEED + LOG_SPEED_UP * hard, left ^ (i & 1));
  } else if (pick < 11) add_row(TRENCH)->open = random_columns(hard < 0.4f ? 4 : 3);
  else if (pick < 13) {
    int path = rnd(2 * EDGE + 1);
    for (int i = 0, n = 1 + rnd(3); i < n; i++) { // each row shares a pad column with the next, so there is a way
      row_t *l = add_row(POND);
      l->open = random_columns(2) | 1 << path;
      path = clampi(path + rnd(3) - 1, 0, 2 * EDGE);
      l->open |= 1 << path;
    }
  } else if (pick == 15) {
    int path = rnd(2 * EDGE + 1); // free of rocks all the way
    for (int n = 2 + rnd(2); n; n--) add_row(ICE)->open = random_columns(6) | 1 << path;
  } else if (pick == 16) {
    for (int n = 2 + rnd(3); n; n--) add_row(SWAMP);
  } else if (pick == 17) {
    for (int n = 1 + rnd(2); n; n--) {
      row_t *l = add_row(GEYSER);
      l->holes = random_columns(12);
      l->x[0] = rnd(30) / 10.0f;
    }
  } else if (pick == 18) {
    int left_side = rnd(2 * EDGE), phase = rnd(70);
    for (int n = 2 + rnd(2); n; n--) {
      row_t *l = add_row(BRIDGE);
      l->open = 3 << left_side;
      l->x[0] = phase / 10.0f;
    }
  } else
    for (int tracks = 1 + rnd(1 + (int)(3 * hard)); tracks; tracks--) {
      row_t *l = add_row(RAIL);
      l->speed = (TRAIN_SPEED + TRAIN_SPEED_UP * hard) * (rnd(2) ? 1 : -1);
      l->count = 1;
      l->x[0] = rnd((int)TRACK);
      l->len[0] = 14 + rnd(8);
      l->tint[0] = rnd(256);
    }
  // Carrots lie among the dangers. Only the first row of ponds and ice can surely be reached everywhere.
  row_t *risky = row_at(row_at(first)->kind == POND || row_at(first)->kind == ICE ? first : first + rnd(made - first));
  if (risky->kind != RIVER && rnd(2)) {
    int column;
    do column = rnd(2 * EDGE + 1); while (!(risky->open >> column & 1));
    risky->carrot = column + 1;
  }
  bool fox = made < START + 15 || rnd(2); // no fox in this section
  for (int i = 0, n = 1 + rnd(3); i < n; i++) {
    const row_t *before = row_at(made - 1);
    row_t *l = add_row(GRASS);
    // Never right behind water, nor where the player would search for the hole in front of a fox.
    if ((before->kind == GRASS || before->kind == ROAD) && !before->fox && !rnd(3)) add_fence(l);
    else if (!fox && i < n - 1) { // always with free grass behind it
      l->fox = fox = true;
      l->x[0] = rnd(140) / 10.0f;
    }
  }
}

static float thing_x(const row_t *l, int i) {
  float v = l->x[i] + l->speed * now, loop = l->kind == RAIL ? TRACK : l->traffic == POLICE ? BEAT : LOOP;
  return v - loop * floorf(v / loop + 0.5f);
}

// A train or police car. True from TRAIN_WARNING before it comes into view until it has left the columns the bunny can use.
static bool rushing(const row_t *l) {
  if (l->kind != RAIL && l->traffic != POLICE) return false;
  float along = l->speed < 0 ? -thing_x(l, 0) : thing_x(l, 0), half = l->len[0] / 2;
  return along + half > -12 - TRAIN_WARNING * fabsf(l->speed) && along - half < EDGE + 1;
}

static bool touches(const row_t *l, float x, float margin) {
  for (int i = 0; i < l->count; i++)
    if (fabsf(thing_x(l, i) - x) < l->len[i] / 2 + margin) return true;
  return false;
}

static bool in_mask(uint16_t mask, float x) { return mask >> (clampi(lroundf(x), -EDGE, EDGE) + EDGE) & 1; }
static bool is_open(const row_t *l, float x) { return in_mask(l->open, x); }

// The tractor drops its bales the first time it passes; they stay.
static bool has_bale(const row_t *l, float x) {
  int dir = l->speed < 0 ? -1 : 1;
  return l->traffic == TRACTOR && !is_open(l, x) && dir * roundf(x) < dir * (l->x[0] + l->speed * now);
}

// Some river logs are crocodiles: safe to ride, except for the jaws at the leading end.
static bool is_croc(const row_t *l, int i) { return l->kind == RIVER && l->tint[i] < 60 && l->len[i] > 2.4f; }

static bool in_jaws(const row_t *l, float x) {
  for (int i = 0; i < l->count; i++) {
    float ahead = (x - thing_x(l, i)) * (l->speed < 0 ? -1 : 1), half = l->len[i] / 2;
    if (is_croc(l, i) && ahead > half - 0.9f && ahead < half + 0.2f) return true;
  }
  return false;
}

// 0 = quiet, 1 = bubbling, 2 = erupting
static int geyser(const row_t *l) {
  float t = fmodf(now + l->x[0], 3);
  return t < 1.4f ? 0 : t < 2 ? 1 : 2;
}

// How far the drawbridge is raised, 0 to 1. Its lights blink for a second before it moves.
static float bridge_time(const row_t *l) { return fmodf(now + l->x[0], 7); }
static float bridge_lift(const row_t *l) {
  float t = bridge_time(l);
  return fmaxf(0, fminf(1, fminf(t - 5, 7 - t) / 0.3f));
}

// The bunny cannot hop there, but is not harmed either.
static bool blocked(const row_t *l, float x) {
  return (l->kind == ICE && !is_open(l, x)) || has_bale(l, x) || (l->kind == BRIDGE && is_open(l, x) && bridge_lift(l) > 0);
}

// Direction of the gust that is about to come, 0 = none.
static int wind(void) {
  if (b.best < WIND_FROM || fmodf(now, WIND_EVERY) < WIND_EVERY - WIND_WARNING) return 0;
  return (int)(now / WIND_EVERY) * 5 % 3 ? 1 : -1;
}

static bool in_open(const row_t *l) { return l->kind != ROAD && l->kind != RIVER && l->kind != RAIL; }
static int score(void) { return b.best - START + b.bonus; }

// Where a fox is that has not seen the bunny: walking between -3.5 and 3.5.
static float fox_patrol(const row_t *l) { return fabsf(fmodf(l->x[0] + FOX_WALK * now, 14) - 7) - 3.5f; }

static float patience(int r) { return PATIENCE - PATIENCE_CUT * hardness(r) + rnd(200) / 100.0f; }

static void new_game(void) {
  made = 0;
  now = 0;
  while (made < START + 2) add_row(GRASS);
  while (made < START + 14) add_section();
  memset(&b, 0, sizeof b);
  b.z = cam = b.row = b.from_row = b.best = START;
  b.hop = 1;
  b.hop_time = HOP;
  b.face_z = 1;
  b.patience = patience(START) + 3;
}

static void jump(int dx, int dz) {
  int to = b.row + dz;
  float x = b.x + dx;
  b.face_x = dx;
  b.face_z = dz;
  if (dz < 0 && to < b.best - BACK) return;
  const row_t *edge = row_at(dz > 0 ? to : b.row); // the row whose near edge is crossed
  if (dz && edge->fence && !in_mask(edge->holes, b.x)) return;
  if (row_at(to)->kind == RIVER) {
    if (dx) x += row_at(to)->speed * HOP; // hop along with the log
  } else x = roundf(x);
  if (dx && fabsf(x) > EDGE + 0.5f) return;
  if (row_at(to)->kind != RIVER) x = clampi(x, -EDGE, EDGE);
  if (blocked(row_at(to), x)) return;
  b.hop_time = HOP * (row_at(b.row)->kind == SWAMP ? SWAMP_SLOW : 1);
  b.slide = false;
  if (dx && row_at(to)->kind == ICE)
    while (fabsf(x + dx) <= EDGE && !blocked(row_at(to), x + dx)) {
      x += dx;
      b.slide = true;
      b.hop_time += HOP / 2;
    }
  b.from_x = b.x;
  b.to_x = x;
  b.from_row = b.row;
  b.row = to;
  b.hop = 0;
  b.sink = 0;
}

static void land(void) {
  row_t *l = row_at(b.row);
  if (((l->kind == TRENCH || l->kind == POND || l->kind == BRIDGE) && !is_open(l, b.x)) || (l->kind == RIVER && !touches(l, b.x, 0.2f))) b.fate = DROWNED;
  else if (l->kind == RIVER && in_jaws(l, b.x)) b.fate = BITTEN;
  if ((b.row > b.best && l->kind != SWAMP) || !in_open(l)) b.patience = patience(b.row); // progress or cover shakes the eagle off
  if (b.row > b.best) b.best = b.row;
  if (!b.fate && l->carrot && lroundf(b.x) == l->carrot - EDGE - 1) {
    l->carrot = 0;
    b.bonus += CARROT;
    b.treat = 0.8f;
  }
  while (made < b.best + 14) add_section();
}

static void move_fox(float dt) {
  if (row_at(b.row)->fox && b.fox_row != b.row) {
    b.fox_row = b.row;
    b.fox_x = fox_patrol(row_at(b.row));
    b.alert = 0;
  }
  if (!b.fox_row) return;
  bool same = b.row == b.fox_row;
  b.alert = same ? b.alert + dt : 0;
  float to = !same ? fox_patrol(row_at(b.fox_row)) : b.alert > FOX_NOTICE ? b.x : b.fox_x;
  float reach = (FOX_RUN + FOX_RUN_UP * hardness(b.fox_row)) * dt;
  b.fox_x += fmaxf(-reach, fminf(reach, to - b.fox_x));
  if (lroundf(b.z) == b.fox_row && fabsf(b.fox_x - b.x) < 0.5f) b.fate = EATEN;
}

static void step(float dt) {
  int gust = wind();
  now += dt;
  if (b.fate) return;
  if (gust && !wind() && b.hop >= 1) jump(gust, 0);
  b.treat -= dt;
  const row_t *l = row_at(b.row);
  if (b.hop < 1) {
    b.hop = fminf(1, b.hop + dt / b.hop_time);
    b.x = b.from_x + (b.to_x - b.from_x) * b.hop;
    b.z = b.from_row + (b.row - b.from_row) * b.hop;
    if (b.hop >= 1) land();
  } else if (l->kind == RIVER) {
    b.x += l->speed * dt;
    if (fabsf(b.x) > EDGE + 0.6f) b.fate = SWEPT;
  } else if (l->kind == BRIDGE && bridge_lift(l) > 0) b.fate = DROWNED;
  else if (l->kind == POND) {
    b.sink += dt / PAD_TIME;
    if (b.sink >= 1) b.fate = DROWNED;
  }
  if (!b.fate) move_fox(dt);
  if (b.fate) return;
  l = row_at(lroundf(b.z));
  if ((l->kind == ROAD || l->kind == RAIL) && touches(l, b.x, 0.2f)) { b.fate = HIT; return; }
  if (l->kind == GEYSER && geyser(l) == 2 && in_mask(l->holes, b.x)) { b.fate = BLASTED; return; }
  if (in_open(l)) b.patience -= dt;
  b.eagle = fmaxf(0, b.eagle + (b.patience < 0 ? dt / DIVE : -2 * dt));
  if (b.eagle >= 1) b.fate = CAUGHT;
}

// --- Drawing ---

static int haze;  // 0 to 32, how far the current row has faded into the sky
static int night; // 0 to 32, how dark it is
static bool lit;  // draws a light, which the night does not dim

static uint16_t shade(uint16_t color) {
  color = mix(color, SKY, haze);
  return lit ? color : mix(color, RGB(8, 10, 40), night);
}

static int sx(float x, float z) { return LCD_W / 2 + (int)floorf(x * WIDE / (z - cam + NEAR)); }
static int sy(float z, float h) { return HORIZON + (int)((GROUND - h * TALL) / (z - cam + NEAR)); }

// A horizontal rectangle at height h.
static void flat(float x0, float x1, float z0, float z1, float h, uint16_t color) {
  int top = sy(z1, h), bottom = sy(z0, h), l = sx(x0, z1), r = sx(x1, z1), dl = sx(x0, z0) - l, dr = sx(x1, z0) - r;
  color = shade(color);
  for (int y = top < 0 ? 0 : top; y < bottom && y < LCD_H; y++) {
    int left = l + dl * (y - top) / (bottom - top);
    lcd_fill(left, y, r + dr * (y - top) / (bottom - top) - left, 1, color);
  }
}

// The upright rectangle facing the player.
static void front(float x0, float x1, float z, float h0, float h1, uint16_t color) {
  int x = sx(x0, z), y = sy(z, h1);
  lcd_fill(x, y, sx(x1, z) - x, sy(z, h0) - y, shade(color));
}

static void light(float x0, float x1, float z, float h0, float h1, uint16_t color) {
  lit = true;
  front(x0, x1, z, h0, h1, color);
  lit = false;
}

// Headlights on the road at night, widening away from x in direction dir.
static void beam(float x, int dir, float z, float reach) {
  int from = sx(x, z), len = (int)(reach * WIDE / (z - cam + NEAR)), cy = sy(z, 0);
  for (int i = 0; night && i < len; i++) {
    int px = from + dir * i, h = 2 + i / 6;
    if (px < 0 || px >= LCD_W) continue;
    for (int y = cy - h; y <= cy + h; y++)
      if (y >= 0 && y < LCD_H) fb[y][px] = mix(fb[y][px], RGB(255, 240, 170), 14 * (len - i) / len);
  }
}

static void box(float x0, float x1, float z0, float z1, float h0, float h1, uint16_t color) {
  // Only the side turned to the middle of the screen can be seen.
  if (x0 > 0 || x1 < 0) {
    float x = x0 > 0 ? x0 : x1;
    int near = sx(x, z0), far = sx(x, z1), top = sy(z0, h1), low = sy(z0, h0), far_top = sy(z1, h1), far_low = sy(z1, h0);
    int n = near > far ? near - far : far - near;
    uint16_t dark = shade(mix(color, 0, 12));
    for (int i = 0; i < n; i++) {
      int y = far_top + (top - far_top) * i / n;
      lcd_fill(near > far ? far + i : far - 1 - i, y, 1, far_low + (low - far_low) * i / n - y, dark);
    }
  }
  flat(x0, x1, z0, z1, h1, mix(color, WHITE, 10));
  front(x0, x1, z0, h0, h1, color);
}

static void shadow(float x, float z, float r) {
  int cx = sx(x, z), cy = sy(z, 0), w = r * WIDE / (z - cam + NEAR), h = w / 2;
  for (int j = -h; j <= h; j++)
    for (int i = -w; i <= w; i++)
      if (i * i + 4 * j * j <= w * w && cx + i >= 0 && cx + i < LCD_W && cy + j >= 0 && cy + j < LCD_H)
        fb[cy + j][cx + i] = mix(fb[cy + j][cx + i], 0, 14);
}

static uint32_t scatter(int r, int k) { return ((uint32_t)r * 73856093u ^ (uint32_t)k * 19349663u) * 2654435761u >> 16; }

static void draw_ground(int r) {
  const row_t *l = row_at(r);
  float z0 = r - 0.5f, z1 = r + 0.5f;
  if (l->kind == GRASS) {
    flat(-16, 16, z0, z1, 0, r & 1 ? RGB(80, 160, 60) : RGB(70, 148, 54)); // out of bounds
    flat(-EDGE - 0.5f, EDGE + 0.5f, z0, z1, 0, r & 1 ? RGB(136, 214, 84) : RGB(122, 200, 76));
    for (int k = 0; k < 4; k++) {
      uint32_t s = scatter(r, k);
      float x = (int)(s % 90) / 10.0f - 4.5f, z = r - 0.3f + (s >> 8) % 6 / 10.0f;
      front(x, x + 0.08f, z, 0, 0.14f, k ? RGB(60, 140, 50) : hue(s, 150, 255)); // tufts and a flower
    }
  } else if (l->kind == ROAD) {
    flat(-16, 16, z0, z1, 0, RGB(72, 74, 90));
    if (row_at(r - 1)->kind == ROAD)
      for (int x = -14; x < 14; x += 2) flat(x, x + 0.9f, z0 - 0.04f, z0 + 0.05f, 0, RGB(225, 225, 210));
    else flat(-16, 16, z0, z0 + 0.1f, 0, RGB(170, 170, 170)); // kerb
  } else if (l->kind == ICE) {
    flat(-16, 16, z0, z1, 0, RGB(226, 238, 248));
    flat(-EDGE - 0.5f, EDGE + 0.5f, z0, z1, 0, r & 1 ? RGB(168, 220, 244) : RGB(156, 210, 238));
    for (int k = 0; k < 4; k++) {
      float x = scatter(r, k) % 80 / 10.0f - 4, z = r - 0.3f + k * 0.18f;
      flat(x, x + 0.7f, z, z + 0.05f, 0, WHITE);
    }
  } else if (l->kind == SWAMP) {
    flat(-16, 16, z0, z1, 0, r & 1 ? RGB(92, 100, 52) : RGB(84, 92, 48));
    for (int k = 0; k < 7; k++) {
      float x = scatter(r, k) % 200 / 10.0f - 10, z = r - 0.35f + k % 3 * 0.22f;
      flat(x, x + 0.8f, z, z + 0.16f, 0, RGB(62, 72, 44));
      front(x + 0.9f, x + 0.95f, z, 0, 0.45f, RGB(130, 150, 60)); // reeds
      front(x + 0.88f, x + 0.97f, z, 0.45f, 0.62f, RGB(110, 66, 36));
    }
  } else if (l->kind == GEYSER) {
    flat(-16, 16, z0, z1, 0, r & 1 ? RGB(186, 158, 124) : RGB(176, 148, 116));
    for (int c = -EDGE; c <= EDGE; c++) {
      if (!in_mask(l->holes, c)) continue;
      flat(c - 0.34f, c + 0.34f, r - 0.28f, r + 0.28f, 0, RGB(130, 100, 80));
      flat(c - 0.22f, c + 0.22f, r - 0.18f, r + 0.18f, 0, geyser(l) ? RGB(120, 210, 230) : RGB(50, 60, 80));
    }
  } else if (l->kind == RAIL) {
    flat(-16, 16, z0, z1, 0, RGB(150, 140, 130));
    for (int x = -13; x <= 13; x++) flat(x - 0.15f, x + 0.15f, r - 0.38f, r + 0.38f, 0, RGB(104, 72, 50));
    for (int i = -1; i <= 1; i += 2) flat(-16, 16, r + i * 0.22f - 0.04f, r + i * 0.22f + 0.04f, 0.04f, RGB(215, 220, 230));
  } else {
    bool trench = l->kind == TRENCH;
    flat(-16, 16, z0, z1, 0, trench ? RGB(96, 62, 36) : l->kind == POND ? RGB(36, 140, 150) : RGB(40, 120, 220));
    if (trench) flat(-16, 16, r - 0.42f, r + 0.28f, 0, RGB(36, 96, 130));
    for (int k = 0; k < 7; k++) {
      float x = k * 4.3f + r * 1.7f + l->speed * now, z = r - 0.3f + k % 3 * 0.25f;
      x -= LOOP * floorf(x / LOOP + 0.5f);
      flat(x, x + 0.6f, z, z + 0.07f, 0, trench ? RGB(80, 140, 160) : l->kind == POND ? RGB(90, 185, 185) : RGB(130, 195, 250));
    }
  }
}

static void draw_car(float x, float z, float len, uint16_t paint, bool left) {
  float x0 = x - len / 2, x1 = x + len / 2, nose = left ? x0 : x1, dir = left ? 1 : -1; // dir points to the tail
  uint16_t glass = RGB(40, 60, 90);
  beam(nose, left ? -1 : 1, z, 1.8f);
  bool truck = len > 2;
  if (truck) {
    float a = nose + dir * 0.75f, c = nose + dir * len;
    box(fminf(a, c), fmaxf(a, c), z - 0.32f, z + 0.32f, 0.15f, 1.0f, RGB(225, 225, 230));
    front(fminf(a, c), fmaxf(a, c), z - 0.32f, 0.5f, 0.7f, paint);
    c = nose + dir * 0.7f;
    box(fminf(nose, c), fmaxf(nose, c), z - 0.32f, z + 0.32f, 0.15f, 0.9f, paint);
    a = nose + dir * 0.1f, c = nose + dir * 0.45f;
    front(fminf(a, c), fmaxf(a, c), z - 0.32f, 0.5f, 0.8f, glass);
  } else {
    box(x0, x1, z - 0.32f, z + 0.32f, 0.12f, 0.48f, paint);
    float mid = x + dir * 0.12f;
    box(mid - 0.45f, mid + 0.45f, z - 0.26f, z + 0.26f, 0.48f, 0.8f, mix(paint, WHITE, 8));
    front(mid - 0.38f, mid - 0.04f, z - 0.26f, 0.5f, 0.73f, glass);
    front(mid + 0.04f, mid + 0.38f, z - 0.26f, 0.5f, 0.73f, glass);
  }
  float lamp = nose + dir * 0.12f, tail = nose + dir * (len - 0.1f);
  light(fminf(nose, lamp), fmaxf(nose, lamp), z - 0.32f, 0.28f, 0.4f, RGB(255, 245, 150));
  light(tail - 0.06f, tail + 0.06f, z - 0.32f, 0.28f, 0.4f, RGB(230, 30, 30));
  for (int i = 0; i < 2; i++) {
    float wheel = i ? x1 - 0.35f : x0 + 0.35f;
    front(wheel - 0.15f, wheel + 0.15f, z - 0.33f, 0, 0.26f, RGB(20, 20, 26));
    front(wheel - 0.05f, wheel + 0.05f, z - 0.33f, 0.09f, 0.18f, RGB(170, 170, 180));
  }
}

static void draw_tractor(const row_t *l, float r) {
  float x = thing_x(l, 0);
  int dir = l->speed < 0 ? -1 : 1;
  #define PART(a, b, h0, h1, c) box(fminf(x + dir * (a), x + dir * (b)), fmaxf(x + dir * (a), x + dir * (b)), r - 0.42f, r + 0.42f, h0, h1, c)
  #define SIDE(a, b, h0, h1, c) front(fminf(x + dir * (a), x + dir * (b)), fmaxf(x + dir * (a), x + dir * (b)), r - 0.43f, h0, h1, c)
  beam(x + dir * 1.2f, dir, r, 1.5f);
  PART(-1.2f, -0.35f, 0.2f, 0.75f, RGB(200, 50, 40)); // baler
  PART(0.35f, 1.2f, 0.25f, 0.65f, RGB(50, 150, 60));
  PART(-0.25f, 0.4f, 0.25f, 1.15f, RGB(50, 150, 60));
  SIDE(-0.15f, 0.3f, 0.7f, 1.05f, RGB(40, 60, 90));
  SIDE(-0.35f, 0.25f, 0, 0.55f, RGB(24, 24, 30)); // big wheel
  SIDE(-0.15f, 0.05f, 0.18f, 0.37f, RGB(240, 200, 50));
  SIDE(0.75f, 1.1f, 0, 0.32f, RGB(24, 24, 30));
  SIDE(-0.95f, -0.6f, 0, 0.32f, RGB(24, 24, 30));
  #undef PART
  #undef SIDE
}

static void draw_croc(float x, float r, float half, int dir) {
  uint16_t skin = RGB(70, 140, 60);
  float neck = half - 0.9f, snap = 0.12f + 0.1f * sinf(now * 5);
  #define PART(a, b, wide, h0, h1, c) \
    box(fminf(x + dir * (a), x + dir * (b)), fmaxf(x + dir * (a), x + dir * (b)), r - (wide), r + (wide), h0, h1, c)
  PART(-half, -half + 0.7f, 0.14f, 0, 0.14f, skin); // tail
  PART(-half + 0.7f, neck, 0.32f, 0, 0.2f, skin);
  for (float at = -half + 0.8f; at < neck - 0.2f; at += 0.35f) PART(at, at + 0.14f, 0.05f, 0.2f, 0.28f, RGB(50, 105, 48));
  PART(neck, half, 0.24f, 0, 0.1f, RGB(200, 60, 70)); // open mouth
  PART(neck, half, 0.24f, 0.2f + snap, 0.32f + snap, skin);
  for (float at = neck + 0.15f; at < half; at += 0.2f) PART(at, at + 0.07f, 0.24f, 0.12f + snap, 0.2f + snap, WHITE);
  PART(neck - 0.05f, neck + 0.17f, 0.2f, 0.32f + snap, 0.46f + snap, skin);
  #undef PART
  float eye = x + dir * (neck + 0.06f);
  light(eye - 0.05f, eye + 0.05f, r - 0.21f, 0.35f + snap, 0.44f + snap, RGB(255, 230, 60));
}

static void draw_lamps(float x, float z, bool on, bool blink) {
  front(x - 0.04f, x + 0.04f, z, 0, 0.8f, RGB(235, 235, 235));
  front(x - 0.26f, x + 0.26f, z, 0.76f, 1.02f, RGB(30, 30, 40));
  for (int i = 0; i < 2; i++) {
    float left = x + (i ? 0.04f : -0.2f);
    bool bright = on && blink == !i;
    if (bright) light(left, left + 0.16f, z, 0.81f, 0.97f, RGB(255, 40, 30));
    else front(left, left + 0.16f, z, 0.81f, 0.97f, RGB(90, 30, 40));
  }
}

static void draw_bridge(const row_t *l, int r) {
  float x0 = -EDGE - 0.45f, lift = bridge_lift(l);
  while (!is_open(l, x0 + 0.45f)) x0++;
  float x1 = x0 + 1.9f;
  uint16_t wood = RGB(190, 130, 70);
  if (lift <= 0) {
    box(x0, x1, r - 0.5f, r + 0.5f, 0, 0.12f, wood);
    for (int i = 0; i < 4; i++) flat(x0, x1, r - 0.4f + i * 0.25f, r - 0.36f + i * 0.25f, 0.12f, mix(wood, 0, 10));
    return;
  }
  // The two halves stand up at the banks.
  if (row_at(r - 1)->kind != BRIDGE) box(x0, x1, r - 0.5f, r - 0.42f, 0, 1.2f * lift, wood);
  if (row_at(r + 1)->kind != BRIDGE) box(x0, x1, r + 0.42f, r + 0.5f, 0, 1.2f * lift, wood);
}

static void draw_train(const row_t *l, int r) {
  float x = thing_x(l, 0), x0 = x - l->len[0] / 2, x1 = x + l->len[0] / 2, z = r - 0.32f;
  if (x1 < -13 || x0 > 13) return;
  uint16_t paint = hue(l->tint[0], 210, 220);
  box(x0, x1, z, r + 0.32f, 0.15f, 1.05f, paint);
  front(x0, x1, z, 0.28f, 0.38f, WHITE);
  front(x0, x1, z, 0.05f, 0.15f, RGB(30, 30, 40));
  for (float at = x0 + 0.3f; at < x1 - 0.6f; at += 0.8f) light(at, at + 0.5f, z, 0.55f, 0.85f, RGB(255, 240, 170));
  for (float at = x0 + 4; at < x1 - 2; at += 4) front(at - 0.05f, at + 0.05f, z, 0.05f, 1.05f, RGB(30, 30, 40)); // between wagons
  float nose = l->speed < 0 ? x0 : x1 - 0.2f;
  light(nose, nose + 0.2f, z, 0.2f, 0.4f, RGB(255, 245, 150));
}

// Warning lights stand on the near edge, between the columns the bunny uses.
static void draw_signals(int r) {
  const row_t *l = row_at(r);
  bool blink = (int)(now * 6) & 1;
  if (l->kind == RAIL)
    for (int i = -1; i <= 1; i += 2) draw_lamps(i * 2.5f, r - 0.5f, rushing(l), blink);
  if (l->kind == BRIDGE && row_at(r - 1)->kind != BRIDGE)
    for (int c = -EDGE; c <= EDGE; c++)
      if (is_open(l, c)) { // the left one of its two columns
        draw_lamps(c - 0.6f, r - 0.5f, bridge_time(l) > 4, blink);
        draw_lamps(c + 1.6f, r - 0.5f, bridge_time(l) > 4, blink);
        break;
      }
}

static void draw_pads(const row_t *l, int r) {
  for (int c = -EDGE; c <= EDGE; c++) {
    if (!is_open(l, c)) continue;
    bool under = b.row == r && lroundf(b.x) == c;
    uint16_t leaf = mix(RGB(70, 180, 70), RGB(36, 140, 150), under ? (int)(b.sink * 26) : 0), vein = mix(leaf, 0, 8);
    flat(c - 0.28f, c + 0.28f, r - 0.4f, r - 0.24f, 0.03f, leaf);
    flat(c - 0.43f, c + 0.43f, r - 0.24f, r + 0.22f, 0.03f, leaf);
    flat(c - 0.28f, c + 0.28f, r + 0.22f, r + 0.38f, 0.03f, leaf);
    flat(c - 0.03f, c + 0.03f, r - 0.4f, r + 0.2f, 0.03f, vein);
    flat(c - 0.3f, c + 0.3f, r - 0.03f, r + 0.03f, 0.03f, vein);
    if (scatter(r, c + 40) % 3 == 0 && !under) box(c + 0.14f, c + 0.32f, r + 0.02f, r + 0.18f, 0.03f, 0.16f, RGB(250, 150, 200));
  }
}

static void draw_carrot(const row_t *l, int r) {
  if (!l->carrot) return;
  float x = l->carrot - EDGE - 1, h = 0.18f + 0.06f * sinf(now * 5);
  box(x - 0.1f, x + 0.1f, r - 0.1f, r + 0.1f, h + 0.2f, h + 0.42f, RGB(255, 130, 20));
  front(x - 0.06f, x + 0.06f, r - 0.1f, h, h + 0.2f, RGB(255, 130, 20));
  for (int i = -1; i <= 1; i++) front(x + i * 0.09f - 0.03f, x + i * 0.09f + 0.03f, r, h + 0.44f, h + (i ? 0.58f : 0.68f), RGB(40, 170, 50));
}

static void draw_fox(const row_t *l, int r) {
  if (!l->fox) return;
  bool met = r == b.fox_row, hunting = met && b.alert > 0;
  float x = met ? b.fox_x : fox_patrol(l);
  bool right = hunting ? b.x > x : fmodf(l->x[0] + FOX_WALK * now, 14) > 7;
  uint16_t coat = RGB(235, 110, 30), dark = RGB(60, 34, 30);
  float run = hunting && b.alert > FOX_NOTICE ? 0.07f * sinf(now * 30) : 0;
  #define PART(x0, x1, z0, z1, h0, h1, c) \
    box(right ? x + (x0) : x - (x1), right ? x + (x1) : x - (x0), r + (z0), r + (z1), h0, h1, c)
  PART(-0.24f + run, -0.14f + run, -0.14f, -0.06f, 0, 0.18f, dark);
  PART(0.12f - run, 0.22f - run, -0.14f, -0.06f, 0, 0.18f, dark);
  PART(-0.62f, -0.5f, -0.08f, 0.08f, 0.3f, 0.46f, WHITE); // tail
  PART(-0.5f, -0.28f, -0.1f, 0.1f, 0.26f, 0.46f, coat);
  PART(-0.28f, 0.26f, -0.16f, 0.16f, 0.16f, 0.46f, coat);
  PART(0.44f, 0.58f, -0.1f, 0.1f, 0.36f, 0.48f, WHITE); // snout
  PART(0.18f, 0.44f, -0.18f, 0.16f, 0.34f, 0.66f, coat);
  PART(0.2f, 0.28f, -0.12f, -0.04f, 0.66f, 0.82f, dark);
  PART(0.32f, 0.4f, 0.04f, 0.1f, 0.66f, 0.82f, dark);
  #undef PART
  float eye = right ? x + 0.36f : x - 0.36f;
  front(eye - 0.03f, eye + 0.03f, r - 0.18f, 0.5f, 0.59f, 0);
  if (hunting && !b.fate) {
    front(x - 0.05f, x + 0.05f, r, 1.15f, 1.5f, RGB(230, 20, 20));
    front(x - 0.05f, x + 0.05f, r, 1.0f, 1.09f, RGB(230, 20, 20));
  }
}

static void draw_things(int r) {
  const row_t *l = row_at(r);
  if (l->kind == POND) draw_pads(l, r);
  if (l->kind == BRIDGE) draw_bridge(l, r);
  for (int c = -EDGE; c <= EDGE; c++) {
    if (l->kind == ICE && !is_open(l, c)) {
      box(c - 0.38f, c + 0.38f, r - 0.3f, r + 0.3f, 0, 0.4f, RGB(130, 140, 165));
      box(c - 0.24f, c + 0.24f, r - 0.2f, r + 0.2f, 0.4f, 0.6f, RGB(225, 235, 245));
    }
    if (has_bale(l, c)) {
      box(c - 0.36f, c + 0.36f, r - 0.3f, r + 0.3f, 0, 0.5f, RGB(226, 186, 80));
      front(c - 0.16f, c - 0.1f, r - 0.3f, 0, 0.5f, RGB(150, 110, 40));
      front(c + 0.1f, c + 0.16f, r - 0.3f, 0, 0.5f, RGB(150, 110, 40));
    }
    if (l->kind == GEYSER && geyser(l) && in_mask(l->holes, c)) {
      float wobble = 0.08f * sinf(now * 25 + c);
      if (geyser(l) == 2) {
        box(c - 0.15f, c + 0.15f, r - 0.12f, r + 0.12f, 0, 1.3f + wobble, RGB(150, 220, 245));
        box(c - 0.3f, c + 0.3f, r - 0.2f, r + 0.2f, 1.3f + wobble, 1.55f + wobble, RGB(225, 245, 255));
      } else front(c - 0.1f, c + 0.1f, r, 0, 0.15f + wobble, RGB(225, 245, 255));
    }
  }
  if (l->kind == GRASS)
    for (int k = 0; k < 6; k++) {
      if (scatter(r, k + 9) & 1) continue;
      float x = (k < 3 ? -1 : 1) * (10 - k % 3 * 2), h = 1.1f + scatter(r, k) % 5 * 0.15f; // outside first
      box(x - 0.12f, x + 0.12f, r - 0.1f, r + 0.1f, 0, 0.4f, RGB(110, 70, 40));
      box(x - 0.45f, x + 0.45f, r - 0.35f, r + 0.35f, 0.4f, h, RGB(40, 130, 60));
    }
  if (l->kind == RAIL) { draw_train(l, r); return; }
  if (l->kind == TRENCH)
    for (int c = -EDGE; c <= EDGE; c++) {
      if (!is_open(l, c)) continue;
      static const uint16_t junk[] = {RGB(176, 120, 62), RGB(150, 160, 170), RGB(200, 90, 60)}; // planks, tin, a door
      uint16_t color = junk[scatter(r, c + 20) % 3];
      box(c - 0.44f, c + 0.44f, r - 0.4f, r + 0.34f, 0, 0.12f, color);
      for (int i = -1; i <= 1; i++) flat(c + i * 0.22f - 0.02f, c + i * 0.22f + 0.02f, r - 0.4f, r + 0.34f, 0.12f, mix(color, 0, 10));
    }
  for (int i = 0; i < l->count; i++) {
    float x = thing_x(l, i), half = l->len[i] / 2;
    if (l->traffic == TRACTOR) { draw_tractor(l, r); continue; }
    if (l->traffic == POLICE) {
      draw_car(x, r, l->len[i], RGB(235, 240, 250), l->speed < 0);
      front(x - half, x + half, r - 0.33f, 0.26f, 0.34f, RGB(30, 60, 200));
      bool red = (int)(now * 8) & 1;
      light(x - 0.25f, x, r - 0.1f, 0.8f, 0.95f, red ? RGB(255, 30, 30) : RGB(60, 0, 0));
      light(x, x + 0.25f, r - 0.1f, 0.8f, 0.95f, red ? RGB(0, 0, 60) : RGB(50, 90, 255));
      continue;
    }
    if (l->kind == ROAD) { draw_car(x, r, l->len[i], hue(l->tint[i], 200, 240), l->speed < 0); continue; }
    if (is_croc(l, i)) { draw_croc(x, r, half, l->speed < 0 ? -1 : 1); continue; }
    box(x - half, x + half, r - 0.32f, r + 0.32f, 0, 0.2f, RGB(140, 88, 48));
    front(x - half, x - half + 0.12f, r - 0.32f, 0, 0.2f, RGB(222, 180, 120));
    front(x + half - 0.12f, x + half, r - 0.32f, 0, 0.2f, RGB(222, 180, 120));
  }
}

static void draw_fence(int r) {
  const row_t *l = row_at(r);
  if (!l->fence) return;
  float z = r - 0.5f;
  uint16_t wood = RGB(214, 164, 100);
  for (int c = -12; c <= 12; c++) {
    if (c >= -EDGE && c <= EDGE && in_mask(l->holes, c)) continue;
    front(c - 0.5f, c + 0.5f, z, 0.18f, 0.3f, wood);
    front(c - 0.5f, c + 0.5f, z, 0.42f, 0.54f, wood);
    box(c - 0.4f, c - 0.26f, z - 0.04f, z + 0.04f, 0, 0.68f, mix(wood, WHITE, 8));
    box(c + 0.26f, c + 0.4f, z - 0.04f, z + 0.04f, 0, 0.68f, mix(wood, WHITE, 8));
  }
}

static float floor_h(int r) {
  ground_t kind = row_at(r)->kind;
  return kind == RIVER ? 0.2f : kind == TRENCH || kind == BRIDGE ? 0.12f : 0;
}

// after: seconds since the bunny met its fate
static void draw_bunny(float after) {
  float x = b.x, z = b.z, h = floor_h(b.from_row) + (floor_h(b.row) - floor_h(b.from_row)) * b.hop;
  uint16_t fur = RGB(226, 222, 236), pink = RGB(255, 140, 170), black = RGB(20, 20, 40);
  if (b.fate == EATEN || b.fate == BITTEN) return;
  if (b.fate == HIT) {
    box(x - 0.42f, x + 0.42f, z - 0.35f, z + 0.3f, 0, 0.08f, fur);
    front(x - 0.2f, x - 0.1f, z - 0.35f, 0, 0.08f, pink);
    return;
  }
  if (b.fate == DROWNED || b.fate == SWEPT) {
    for (int k = 0; k < 9 && after < 0.7f; k++) { // splash
      float px = x + after * 1.6f * cosf(k * 0.7f), pz = z + after * sinf(k * 0.7f), up = fmaxf(0, 3 * after - 5 * after * after);
      front(px - 0.06f, px + 0.06f, pz, up, up + 0.14f, RGB(210, 235, 255));
    }
    h -= after * 2.5f;
    if (h < -0.9f) return;
  }
  if (b.fate == CAUGHT || b.fate == BLASTED) h += after * 4;
  else if (!b.fate) shadow(x, z, 0.3f + 0.7f * b.eagle); // grows as the eagle comes down
  h += (b.slide ? 0 : 2.0f * b.hop * (1 - b.hop)) - (b.fate ? 0 : 0.3f * b.sink); // hopping, or sinking with a lily pad
  float side = b.face_x * 0.14f;
  float water = b.fate == DROWNED || b.fate == SWEPT || b.sink > 0 ? 0 : h; // hides what is under water
  #define PART(x0, x1, z0, z1, h0, h1, c) \
    do { if (h + (h1) > water) box(x + (x0), x + (x1), z + (z0), z + (z1), fmaxf(water, h + (h0)), h + (h1), c); } while (0)
  PART(-0.23f, 0.23f, -0.25f, 0.22f, 0, 0.4f, fur);
  if (b.face_z > 0) PART(-0.08f, 0.08f, -0.33f, -0.25f, 0.1f, 0.25f, WHITE); // tail
  float hz = b.face_z < 0 ? -0.3f : -0.05f;
  PART(side - 0.19f, side + 0.19f, hz, hz + 0.3f, 0.34f, 0.68f, fur);
  for (int i = -1; i <= 1; i += 2) {
    float ear = side + i * 0.11f;
    PART(ear - 0.06f, ear + 0.06f, hz + 0.1f, hz + 0.18f, 0.68f, 1.08f, fur);
    if (b.face_z <= 0 && h + 0.72f > water) front(x + ear - 0.025f, x + ear + 0.025f, z + hz + 0.1f, h + 0.72f, h + 1.02f, pink);
    if ((b.face_z < 0 || i == b.face_x) && h + 0.5f > water) front(x + ear - 0.03f, x + ear + 0.04f, z + hz, h + 0.5f, h + 0.6f, black);
  }
  #undef PART
}

static void draw_eagle(float after) {
  if (b.eagle <= 0) return;
  float away = fmaxf(0, 1 - b.eagle), x = b.x + away * 4, z = b.z + away * 2, h = 1.0f + away * 5 + after * 4;
  float flap = 0.25f * sinf(now * 16);
  uint16_t brown = RGB(110, 70, 40);
  for (int i = -1; i <= 1; i += 2) {
    float a = x + i * 0.2f, m = x + i * 0.75f, e = x + i * 1.25f;
    box(fminf(m, e), fmaxf(m, e), z - 0.12f, z + 0.25f, h + 0.2f + 2 * flap, h + 0.28f + 2 * flap, mix(brown, 0, 10));
    box(fminf(a, m), fmaxf(a, m), z - 0.2f, z + 0.3f, h + 0.2f + flap, h + 0.3f + flap, brown);
  }
  box(x - 0.2f, x + 0.2f, z - 0.3f, z + 0.4f, h, h + 0.35f, brown);
  box(x - 0.14f, x + 0.14f, z - 0.45f, z - 0.2f, h + 0.2f, h + 0.5f, WHITE);
  front(x - 0.05f, x + 0.05f, z - 0.46f, h + 0.18f, h + 0.3f, RGB(255, 190, 30));
  front(x - 0.11f, x - 0.05f, z - 0.46f, h + 0.34f, h + 0.41f, 0);
  front(x + 0.05f, x + 0.11f, z - 0.46f, h + 0.34f, h + 0.41f, 0);
}

static void draw_world(int best, float after) {
  int into = (int)(cam - START) % NIGHT_EVERY; // rows since nightfall
  night = cam < START + NIGHT_EVERY || into >= NIGHT_ROWS ? 0 : clampi(3 * (into < NIGHT_ROWS / 2 ? into + 1 : NIGHT_ROWS - into), 0, 20);
  int first = (int)floorf(cam) - 2, last = first + 15, bunny_row = lroundf(b.z);
  for (int r = last; r >= first; r--) {
    haze = clampi((r - cam - 5) * 3, 0, 20);
    draw_ground(r);
  }
  for (int r = last; r >= first; r--) {
    haze = clampi((r - cam - 5) * 3, 0, 20);
    draw_things(r);
    draw_carrot(row_at(r), r);
    draw_fox(row_at(r), r);
    if (r == bunny_row) { // easier to see at night than the rest
      int dark = night;
      night /= 3;
      draw_bunny(after);
      night = dark;
    }
    draw_fence(r);
    draw_signals(r);
  }
  haze = 0;
  draw_eagle(after);

  char s[24];
  int gust = b.fate ? 0 : wind();
  for (int k = 0; gust && k < 10; k++) {
    int x = ((int)(fmodf(now, WIND_EVERY) * 500) + k * 97) % (LCD_W + 60) - 50;
    lcd_fill(gust > 0 ? x : LCD_W - x - 40, 28 + k * 21, 40, 1 + k % 2, WHITE);
  }
  lcd_fill(0, 0, LCD_W, 16, RGB(20, 24, 60));
  snprintf(s, sizeof s, "SCORE %d", score());
  lcd_text_big(8, 0, 1, WHITE, s);
  if (b.treat > 0) {
    snprintf(s, sizeof s, "+%d", CARROT);
    lcd_text_big(sx(b.x, b.z) - 18, sy(b.z, 1.2f) - 30 - (int)(20 * (0.8f - b.treat)), 2, RGB(255, 130, 20), s);
  }
  if (b.eagle > 0 && !b.fate) lcd_text_big(133, 0, 1, RGB(255, 90, 70), "EAGLE!");
  else if (gust) lcd_text_big(133, 0, 1, WHITE, gust > 0 ? "WIND>>" : "<<WIND");
  snprintf(s, sizeof s, "BEST %d", best);
  lcd_text_big(LCD_W - 8 - 9 * (int)strlen(s), 0, 1, RGB(255, 220, 90), s);
}

// --- Game ---

// Returns false if the player wants to leave.
static bool game_over(int best, bool record, bool saved) {
  static const char *const why[] = {[HIT] = "Flattened by a car", [DROWNED] = "Fell into the water",
                                    [SWEPT] = "Carried off by the river", [CAUGHT] = "Caught by the eagle", [EATEN] = "Caught by the fox",
                                    [BITTEN] = "Eaten by a crocodile", [BLASTED] = "Blown up by a geyser"};
  static const char *const hints[5] = {"MENU", 0, 0, 0, "AGAIN"};
  char s[32];
  const row_t *l = row_at(lroundf(b.z));
  const char *text = b.fate != HIT ? why[b.fate] : l->kind == RAIL ? "Flattened by a train" :
                     l->traffic == TRACTOR ? "Flattened by a tractor" : l->traffic == POLICE ? "Flattened by the police" : why[HIT];
  lcd_fill(36, 62, 248, 112, WHITE);
  lcd_fill(39, 65, 242, 106, RGB(40, 20, 90));
  lcd_text_big(160 - 9 * (int)strlen(text) / 2, 74, 1, WHITE, text);
  snprintf(s, sizeof s, "SCORE %d", score());
  lcd_text_big(160 - 9 * (int)strlen(s), 98, 2, RGB(255, 220, 90), s);
  snprintf(s, sizeof s, !record ? "Best %d" : saved ? "NEW BEST!" : "NEW BEST! (not saved)", best);
  lcd_text_big(160 - 9 * (int)strlen(s) / 2, 142, 1, record ? RGB(120, 255, 140) : WHITE, s);
  lcd_fill(0, 220, LCD_W, 20, RGB(40, 20, 90));
  button_hints(hints, WHITE);
  while (1) {
    if (record) leds_rainbow(badge_ms() % 1000000 / 2);
    else leds_all(12, 0, 0);
    uint8_t pressed = badge_frame();
    if (pressed & BTN_MENU) return false;
    if (pressed & BTN_RIGHT) return true;
  }
}

static bool play(void) {
  static int best = -1;
  if (best < 0) best = save_load(SAVE_BUNNY);
  static const char *const hints[5] = {"MENU", "FWD", "BACK", "LEFT", "RIGHT"};
  uint8_t queued = 0;
  float after = 0;
  rng = badge_ms() | 1;
  new_game();
  uint32_t last = play_ms();
  while (after < 1.3f) {
    uint32_t t = play_ms();
    float dt = fminf((t - last) / 1000.0f, 0.1f);
    last = t;
    if (b.fate) after += dt;
    for (int n = 1 + (int)(dt / 0.02f), i = 0; i < n; i++) { // small steps, however slow the screen is
      if (queued && b.hop >= 1 && !b.fate) {
        if (queued & BTN_UP) jump(0, 1);
        else if (queued & BTN_DOWN) jump(0, -1);
        else if (queued & BTN_LEFT) jump(-1, 0);
        else jump(1, 0);
        queued = 0;
      }
      step(dt / n);
    }
    // Scrolling redraws the whole screen, so finish it quickly instead of easing out.
    float gap = b.z - cam, move = (3 + 6 * fabsf(gap)) * dt;
    cam = fabsf(gap) <= move ? b.z : cam + copysignf(move, gap);

    draw_world(best, after);
    if (b.row == START && b.best == START) {
      lcd_fill(0, 220, LCD_W, 20, RGB(20, 24, 60));
      button_hints(hints, WHITE);
    }
    bool blink = t / 120 % 2;
    const row_t *danger = rushing(row_at(b.row)) ? row_at(b.row) : rushing(row_at(b.row + 1)) ? row_at(b.row + 1) : 0;
    if (b.fate) leds_all(blink ? 40 : 0, 0, 0);
    else if (b.eagle > 0 || (b.row == b.fox_row && b.alert > 0)) leds_all(blink ? 40 : 6, 0, 0);
    else if (b.treat > 0) leds_all(0, 40, 10);
    else if (danger && danger->kind == RAIL) leds_all(blink ? 40 : 0, blink ? 14 : 0, 0);
    else if (danger) leds_all(blink ? 40 : 0, 0, blink ? 0 : 40); // police
    else if (night) leds_all(0, 1, 6);
    else leds_all(0, 8, 2);
    uint8_t pressed = play_frame();
    if (pressed & BTN_EXIT) return false;
    if (pressed & ~BTN_MENU) queued = pressed;
  }
  bool record = score() > best;
  if (record) best = score();
  return game_over(best, record, record && save_store(SAVE_BUNNY, best));
}

void bunny_run(void) {
  while (play()) {}
}
