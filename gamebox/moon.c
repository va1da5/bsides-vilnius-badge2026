// Moon Cave: a lander with two thrusters collects artifacts in an endless cave. A port of the TypeScript game in
// bsides2026-badge-games-sandbox, whose DESIGN.md explains the rules, the cave and the numbers.
// Units: pixels, seconds, radians. y grows downwards, a positive angle leans right.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI 3.14159265f

// ---- Feel ----
#define STEP_MS 10
#define STEP (STEP_MS / 1000.0f) // physics step
#define GRAVITY 60
#define THRUST 102 // force of one thruster; both together lift 2.4 times the empty ship
#define NOZZLE_X 9 // from the centre of mass, one nozzle on each side
#define NOZZLE_Y 6
#define INERTIA 42 // smaller = turns faster
#define GYRO 10.5f // pulls the ship upright; without it nobody can fly this
#define SPIN_DRAG 4.5f
#define DRAG 0.25f
#define CARGO_MASS 0.04f // per artifact, the empty ship is 1
#define HOLD 20          // a full ship (mass 1.8) can still climb; without a limit it gets stuck on the ground
#define BURN 3.5f        // fuel per second and thruster, the tank holds 100
#define CRASH_SPEED 75   // faster into rock costs hull
#define SAFE_TIME 1.5f   // no second hit during this
#define SHIP_R 9
#define MAX_HULL 3
#define MISSILE_SPEED 50 // about as fast as people fly in the sentinel's room
#define MISSILE_TURN 1.1f // rad/s; speed / turn is its smallest circle, which must stay wider than the eye
#define MISSILE_LIFE 12

// ---- Cave ----
#define CHUNK 160
#define SEGMENT 24    // chunks from boss to boss
#define BOSS_CHUNK 16 // within a segment; the pad before it is chunk 15
#define ROWS 1024     // ring buffer; what scrolled out of it is solid
#define EYE_ROOM 40   // chamber: rows 40..240 of the boss chunk
#define EYE_ROOM_H 200
#define WALL 12
#define EYE_R 18
#define WORM_BEHIND 170
#define LASER_OPEN 1.6f // then a warning flicker, then deadly
#define LASER_WARN 0.5f
#define LASER_ON 1
#define MAX_THINGS 80
#define MAX_BITS 90
#define MAX_PADS 8 // the ring buffer spans three at most
#define MAX_POPS 8

// ---- Screen ----
#define HUD_H 18
#define SHIP_Y 95    // the ship's usual height on the screen: most of the view is below it
#define CHASED_Y 145 // lower while the worm hunts, to see it coming
#define ZONE 1920    // px of cave per colour, half the way from boss to boss
#define WHITE RGB(255, 255, 255)
#define INK RGB(8, 6, 16)
#define GOLD RGB(255, 208, 72)
#define RED RGB(232, 48, 56)
#define GREEN RGB(72, 216, 112)
#define CYAN RGB(96, 224, 240)
#define ORANGE RGB(255, 144, 32)
#define GREY RGB(150, 150, 170)

typedef enum { SHARD, IDOL, RELIC, FUEL, STALACTITE, ROCK, JELLY, SPITTER, SHOT, MISSILE, LASER } kind_t;
typedef enum { SMOKE, FIRE, SPARK, DUST } look_t;
typedef enum { NO_EYE, ASLEEP, FIGHT, DEAD } eye_state_t;
typedef enum { OPEN, WARN, BURNING } laser_t;
typedef struct { kind_t kind; float x, y, vx, vy, t; bool on; } thing_t;
typedef struct { float x, y, vx, vy, life; look_t look; } bit_t;
typedef struct { int x, y, w; bool used; } pad_t;
typedef struct { float x, y, t; char text[20]; } pop_t;
typedef struct { int l, r, a, b; } row_t;   // the open span l..r and a rock island a..b inside it
typedef struct { float x, y, d; } toward_t; // direction and distance
typedef struct { float x, y, dx, dy; } nozzle_t;

static const uint8_t radius[] = {
  [SHARD] = 6, [IDOL] = 8, [RELIC] = 9, [FUEL] = 8, [STALACTITE] = 5, [ROCK] = 10, [JELLY] = 8, [SPITTER] = 8, [SHOT] = 3, [MISSILE] = 4, [LASER] = 0,
};
static const uint8_t value[] = {[SHARD] = 25, [IDOL] = 100, [RELIC] = 250};

static struct {
  float x, y, vx, vy, angle, spin;
  bool left, right; // thrusters burning now
  float fuel, safe;
  int hull, cargo, score, deepest, bosses;
  float landed, stranded; // seconds
  bool on_pad, dead;
  float dead_for, time;
  const char *cause;
  thing_t things[MAX_THINGS];
  bit_t bits[MAX_BITS];
  pad_t pads[MAX_PADS];
  pop_t pops[MAX_POPS];
  int thing_count, bit_count, pad_count, pop_count;
  struct { int y, hp; float x, ey, t, hit; eye_state_t state; } eye;
  struct { bool here; float y, speed, gone; int end; } worm;
  char message[32];
  float message_at;
} g;

static int between(int a, int b) { return a + rnd(b - a + 1); }
static float clamp(float v, float a, float b) { return fmaxf(a, fminf(b, v)); }
static float length(float x, float y) { return sqrtf(x * x + y * y); }
static int below(float v) { return floorf(v); } // the pixel that contains v

// ---- Generator ----

static int16_t L[ROWS], R[ROWS], A[ROWS], B[ROWS];
static int made; // rows generated so far
static struct { int c, h; } knot, next_knot;
static int jag[2], next_jag[2]; // roughness of the left and right wall
static int shelf_side;

// Solid outside the ring buffer.
static row_t row(int y) {
  if (y < 0) return (row_t){40, 280, 0, 0};
  if (y >= made || y < made - ROWS) return (row_t){0};
  int i = y & (ROWS - 1);
  return (row_t){L[i], R[i], A[i], B[i]};
}

static bool solid(float fx, float fy) {
  int x = below(fx), y = below(fy);
  row_t s = row(y);
  if (x < s.l || x >= s.r || (x >= s.a && x < s.b)) return true;
  if (g.eye.state == NO_EYE || x < 120 || x >= 200) return false;
  // The gates of the boss room: the upper one shuts behind the ship, the lower one opens for a dead boss.
  if (y >= g.eye.y - WALL && y < g.eye.y) return g.eye.state == FIGHT;
  return y >= g.eye.y + EYE_ROOM_H && y < g.eye.y + EYE_ROOM_H + WALL && g.eye.state != DEAD;
}

#define C1 0.92387953f
#define C2 0.70710678f
#define C3 0.38268343f
static const float rim[16][2] = { // 16 directions
  {1, 0}, {C1, C3}, {C2, C2}, {C3, C1}, {0, 1}, {-C3, C1}, {-C2, C2}, {-C1, C3},
  {-1, 0}, {-C1, -C3}, {-C2, -C2}, {-C3, -C1}, {0, -1}, {C3, -C1}, {C2, -C2}, {C1, -C3},
};

static bool clear(float x, float y, float r) {
  for (int i = 0; i < 16; i++)
    if (solid(x + r * rim[i][0], y + r * rim[i][1])) return false;
  return !solid(x, y);
}

static void add(kind_t kind, float x, float y, float vx, float vy) {
  if (g.thing_count < MAX_THINGS) g.things[g.thing_count++] = (thing_t){.kind = kind, .x = x, .y = y, .vx = vx, .vy = vy};
}

static void add_if_clear(kind_t kind, float x, float y) {
  if (clear(x, y, radius[kind] + 5)) add(kind, x, y, 0, 0);
}

static float middle(int y) {
  row_t s = row(y);
  return (s.l + s.r) / 2.0f;
}

// A ledge from one wall that leaves a gap at the other. The sides alternate, so the ship must fly across.
static void shelf(int y, int gap, bool pad) {
  shelf_side = -shelf_side;
  int end = shelf_side < 0 ? LCD_W : 0;
  for (int j = 0; j < 30; j++) {
    row_t s = row(y + j);
    if (shelf_side < 0) { if (s.r - gap < end) end = s.r - gap; }
    else if (s.l + gap > end) end = s.l + gap;
  }
  for (int j = 0; j < 30; j++) {
    int i = (y + j) & (ROWS - 1), taper = j > 9 ? (j - 9) * 4 : 0;
    if (shelf_side < 0) { if (end - taper > L[i]) L[i] = end - taper; }
    else if (end + taper < R[i]) R[i] = end + taper;
  }
  if (pad && g.pad_count < MAX_PADS) g.pads[g.pad_count++] = (pad_t){.x = shelf_side < 0 ? end - 52 : end + 6, .y = y, .w = 46};
}

static void island(int y) {
  row_t s = row(y);
  float c = (s.l + s.r) / 2.0f, half = fminf(38, (s.r - s.l) / 2.0f - 62);
  for (int j = -24; j <= 24; j++) { // both ways round stay at least 50 wide
    row_t at = row(y + j);
    half = fminf(half, fminf(c - at.l - 50, at.r - c - 50));
  }
  if (half < 12) return;
  for (int j = -24; j <= 24; j++) {
    int i = (y + j) & (ROWS - 1);
    float w = half * sqrtf(1 - j * j / 625.0f) + jag[j & 1] * j / 48.0f;
    A[i] = c - w;
    B[i] = c + w;
  }
}

static void make_chunk(void) {
  int n = made / CHUNK, top = made, phase = n % SEGMENT, segment = n / SEGMENT;
  float depth = fminf(1, n / 80.0f); // difficulty
  bool eye_zone = segment % 2 == 0 && (phase == BOSS_CHUNK || phase == BOSS_CHUNK + 1);
  bool worm_zone = segment % 2 == 1 && phase >= BOSS_CHUNK && phase < SEGMENT - 1;
  bool pad = n % 4 == 3 && !worm_zone;

  for (int j = 0; j < CHUNK; j++) {
    if (j % 80 == 0) {
      knot = next_knot;
      next_knot.h = eye_zone ? 75 : between(75, 130 - (int)(30 * depth));
      next_knot.c = eye_zone ? 160 : clamp(knot.c + between(-60, 60), next_knot.h + 10, LCD_W - 10 - next_knot.h);
    }
    if (j % 10 == 0)
      for (int k = 0; k < 2; k++) {
        jag[k] = next_jag[k];
        next_jag[k] = between(-7, 7);
      }
    float t = j % 80 / 80.0f, s = t * t * (3 - 2 * t), u = j % 10 / 10.0f;
    float c = knot.c + (next_knot.c - knot.c) * s, h = knot.h + (next_knot.h - knot.h) * s;
    int i = (top + j) & (ROWS - 1);
    L[i] = fmaxf(6, c - h + jag[0] + (next_jag[0] - jag[0]) * u);
    R[i] = fminf(LCD_W - 6, c + h + jag[1] + (next_jag[1] - jag[1]) * u);
    A[i] = B[i] = 0;
  }
  made += CHUNK;

  if (eye_zone) {
    for (int j = 0; j < CHUNK; j++) {
      int r = (phase - BOSS_CHUNK) * CHUNK + j - EYE_ROOM, i = (top + j) & (ROWS - 1);
      if (r >= 0 && r < EYE_ROOM_H) { L[i] = WALL; R[i] = LCD_W - WALL; }
      else if (r >= -WALL && r < EYE_ROOM_H + WALL) { L[i] = 120; R[i] = 200; }
    }
    if (phase == BOSS_CHUNK) {
      g.eye.state = ASLEEP;
      g.eye.y = top + EYE_ROOM;
      g.eye.x = 160;
      g.eye.ey = g.eye.y + 125;
      g.eye.t = g.eye.hit = 0;
      g.eye.hp = segment < 4 ? 3 + segment / 2 : 5;
    }
    return;
  }
  if (n == 0) { // a quiet start on a launch pad
    shelf(top + 90, 90, true);
    return;
  }

  int shelf_y = 0;
  if (pad || (!worm_zone && rnd(100) < 60)) shelf(shelf_y = top + 70, 92 - (int)(28 * depth), pad);
  else if (rnd(100) < 60) island(top + 80);

  // Loot
  int swing = between(-50, 50), shards = between(2, 4);
  for (int i = 0; i < shards; i++) add_if_clear(SHARD, middle(top + 12 + i * 14) + (float)(swing * i) / shards, top + 12 + i * 14);
  if (shelf_y) {
    row_t s = row(shelf_y);
    int inner = shelf_side < 0 ? s.l - 18 : s.r + 18;
    if (!pad && rnd(2)) add_if_clear(IDOL, inner, shelf_y - 16);
    if (n > 5 && rnd(3) == 0) add_if_clear(RELIC, inner + shelf_side * 20, shelf_y + 52); // under the roof, costs a detour
  }
  if (n % 4 == 1 || (worm_zone && n % 2)) add_if_clear(FUEL, middle(top + 140), top + 140);

  // Trouble. Nothing on pad chunks: they are for breathing.
  if (pad) return;
  if (shelf_y && n >= 3 && rnd(100) < 75) {
    row_t s = row(shelf_y);
    int x = shelf_side < 0 ? s.l - between(14, 40) : s.r + between(14, 40), y = shelf_y;
    while (solid(x, y) && y < shelf_y + 40) y++;
    if (!solid(x, y)) add(STALACTITE, x, y, 0, 0);
  }
  if (n >= 13 && !worm_zone && rnd(100) < 40 && g.thing_count < MAX_THINGS) { // above the ledge or island, so there is room to wait for it
    add(LASER, 160, top + 40, 0, 0);
    g.things[g.thing_count - 1].t = rnd(300) / 100.0f;
  }
  kind_t picks[4];
  int pick_count = 0;
  if (n >= 6) picks[pick_count++] = ROCK;
  if (n >= 9 && !worm_zone) picks[pick_count++] = JELLY, picks[pick_count++] = JELLY;
  if (n > BOSS_CHUNK) picks[pick_count++] = SPITTER;
  if (!pick_count) return;
  int count = rnd(100) < 70 * depth ? 2 : 1;
  for (int i = 0; i < count; i++) {
    kind_t kind = picks[rnd(pick_count)];
    int y = top + 115 + i * 25;
    row_t s = row(y);
    if (kind == SPITTER) add(kind, rnd(2) ? s.l + 4 : s.r - 4, y, 0, 0);
    else if (clear(middle(y), y, 14)) add(kind, middle(y), y, kind == ROCK ? (rnd(2) ? 1 : -1) * (30 + 35 * depth) : 0, 0);
  }
}

// ---- Things that happen ----

static void say(const char *text) {
  snprintf(g.message, sizeof g.message, "%s", text);
  g.message_at = g.time;
}

static void add_bit(look_t look, float x, float y, float vx, float vy, float life) {
  if (g.bit_count < MAX_BITS) g.bits[g.bit_count++] = (bit_t){x, y, vx, vy, life, look};
}

static void burst(float x, float y, look_t look, int count, float speed) {
  for (int i = 0; i < count; i++) {
    float a = rnd(628) / 100.0f, v = speed * between(30, 100) / 100;
    add_bit(look, x, y, cosf(a) * v, sinf(a) * v, between(30, 90) / 100.0f);
  }
}

static void pop(float x, float y, const char *format, int points) {
  if (g.pop_count == MAX_POPS) return;
  pop_t *p = &g.pops[g.pop_count++];
  *p = (pop_t){.x = x, .y = y};
  snprintf(p->text, sizeof p->text, format, points);
}

static void gain(int points, float x, float y, const char *format) {
  g.score += points;
  pop(x, y, format, points);
}

static void die(const char *cause) {
  g.dead = true;
  g.cause = cause;
  g.left = g.right = false;
  burst(g.x, g.y, FIRE, 40, 120);
}

static void hurt(const char *cause) {
  if (g.safe > 0 || g.dead) return;
  g.hull--;
  g.safe = SAFE_TIME;
  burst(g.x, g.y, SPARK, 12, 90);
  if (g.hull <= 0) die(cause);
}

static void new_game(uint32_t seed) {
  rng = seed | 1;
  for (int i = 0; i < 8; i++) rnd(2); // small seeds start out alike
  made = 0;
  shelf_side = 1;
  next_knot.c = 160;
  next_knot.h = 120;
  next_jag[0] = next_jag[1] = 0;
  memset(&g, 0, sizeof g);
  g.fuel = 100;
  g.hull = MAX_HULL;
  g.message_at = -9;
  while (made < 640) make_chunk();
  g.pads[0].used = true;
  g.x = g.pads[0].x + g.pads[0].w / 2;
  g.y = g.pads[0].y - SHIP_R - 1;
}

// World position of a nozzle (side -1 = left) and the direction its flame points in. c and s belong to the ship's angle.
static nozzle_t nozzle(int side, float c, float s) {
  float px = side * NOZZLE_X, dx = side * C2;
  return (nozzle_t){g.x + px * c - NOZZLE_Y * s, g.y + px * s + NOZZLE_Y * c, dx * c - C2 * s, dx * s + C2 * c};
}

static void fly(bool left, bool right) {
  float mass = 1 + CARGO_MASS * g.cargo, ax = 0, ay = GRAVITY, turn = 0, c = cosf(g.angle), s = sinf(g.angle);
  g.left = left && g.fuel > 0;
  g.right = right && g.fuel > 0;
  for (int side = -1; side <= 1; side += 2) {
    if (!(side < 0 ? g.left : g.right)) continue;
    nozzle_t n = nozzle(side, c, s);
    float fx = -n.dx * THRUST, fy = -n.dy * THRUST; // the ship goes where the flame does not
    ax += fx / mass;
    ay += fy / mass;
    turn += ((n.x - g.x) * fy - (n.y - g.y) * fx) / (INERTIA * mass); // torque = lever x force
    g.fuel = fmaxf(0, g.fuel - BURN * STEP);
    if (rnd(100) < 12) add_bit(SMOKE, n.x + n.dx * 14, n.y + n.dy * 14, n.dx * 60 + g.vx, n.dy * 60 + g.vy, 0.35f);
    for (thing_t *t = g.things; t < g.things + g.thing_count; t++) { // the flame is no weapon, but it pushes light things away
      if (t->kind != JELLY && t->kind != SHOT && t->kind != MISSILE) continue;
      float x = t->x - n.x, y = t->y - n.y, d = length(x, y);
      if (d < 55 && x * n.dx + y * n.dy > 0.8f * d) {
        t->vx += n.dx * 350 * STEP;
        t->vy += n.dy * 350 * STEP;
      }
    }
  }
  g.spin += (turn - GYRO * s - SPIN_DRAG * g.spin) * STEP;
  g.angle += g.spin * STEP;
  g.vx += (ax - DRAG * g.vx) * STEP;
  g.vy += (ay - DRAG * g.vy) * STEP;
  g.x += g.vx * STEP;
  g.y += g.vy * STEP;

  // Rock: the ship is a disc here; the solid points of its rim tell where the surface is.
  bool standing = false;
  for (int tries = 0; tries < 12; tries++) {
    float nx = 0, ny = 0;
    for (int i = 0; i < 16; i++)
      if (solid(g.x + rim[i][0] * SHIP_R, g.y + rim[i][1] * SHIP_R)) {
        nx -= rim[i][0];
        ny -= rim[i][1];
      }
    float d = length(nx, ny);
    if (d < 0.01f) break;
    nx /= d;
    ny /= d;
    g.x += nx * 0.5f;
    g.y += ny * 0.5f;
    float into = -(g.vx * nx + g.vy * ny);
    if (into > 0) {
      if (into > CRASH_SPEED) hurt("HIT THE ROCK");
      float along = g.vy * nx - g.vx * ny;
      if (into > 25) {
        burst(g.x - nx * SHIP_R, g.y - ny * SHIP_R, DUST, 4, 40);
        g.spin += along * 0.02f;
      }
      float back = into > 25 ? 1.35f : 1; // slow contact does not bounce, so the ship can stand
      g.vx += nx * into * back;
      g.vy += ny * into * back;
    }
    if (ny < -0.8f) standing = true;
  }
  // A resting ship is not in contact in every step, so look just below it as well.
  if (fabsf(g.vy) < 10 && solid(g.x, g.y + SHIP_R + 1.5f)) standing = true;
  if (standing) g.vx *= 0.94f; // legs on the ground
  g.landed = standing ? g.landed + STEP : 0;
}

static void stand_on_pad(void) {
  pad_t *pad = 0;
  if (g.landed > 0.15f)
    for (pad_t *p = g.pads; p < g.pads + g.pad_count; p++)
      if (fabsf(g.y + SHIP_R - p->y) < 4 && g.x > p->x - 4 && g.x < p->x + p->w + 4) pad = p;
  g.on_pad = pad;
  if (!pad) return;
  g.fuel = fminf(100, g.fuel + 45 * STEP);
  if (!pad->used) {
    pad->used = true;
    if (g.hull < MAX_HULL) {
      g.hull++;
      say("HULL REPAIRED");
    }
  }
  if (g.cargo) {
    char text[sizeof g.message];
    snprintf(text, sizeof text, "%d ARTIFACTS SENT HOME", g.cargo);
    say(text);
    gain(5 * g.cargo * g.cargo, g.x, g.y - 20, "BANK +%d");
    g.cargo = 0;
  }
}

static toward_t toward_ship(float x, float y) {
  float dx = g.x - x, dy = g.y - y, d = length(dx, dy);
  if (d == 0) d = 1;
  return (toward_t){dx / d, dy / d, d};
}

static laser_t laser_state(const thing_t *t) {
  float phase = fmodf(t->t, LASER_OPEN + LASER_WARN + LASER_ON);
  return phase < LASER_OPEN ? OPEN : phase < LASER_OPEN + LASER_WARN ? WARN : BURNING;
}

static void shove(toward_t to) {
  float away = 45 - (g.vx * to.x + g.vy * to.y);
  if (away > 0) {
    g.vx += to.x * away;
    g.vy += to.y * away;
  }
}

static void bump(toward_t to, const char *cause) {
  hurt(cause);
  shove(to);
}

static void boss_beaten(const char *text, float x, float y) {
  g.bosses++;
  say(text);
  gain(500 * g.bosses, x, y, "+%d");
}

static void hit_eye(void) {
  g.eye.hp--;
  g.eye.hit = 0.6f;
  if (g.eye.hp > 0) {
    say(g.eye.hp == 1 ? "ONE MORE!" : "IT HIT ITSELF!");
    return;
  }
  g.eye.state = DEAD;
  burst(g.eye.x, g.eye.ey, FIRE, 40, 130);
  boss_beaten("SENTINEL DESTROYED", g.eye.x, g.eye.ey);
  for (int dx = -30; dx <= 30; dx += 30) add(RELIC, clamp(g.eye.x + dx, 40, 280), g.eye.ey, 0, 0);
}

// One step of a thing. Returns false when it is gone.
static bool live(thing_t *t) {
  t->t += STEP;
  toward_t to = toward_ship(t->x, t->y);
  bool touching = !g.dead && to.d < radius[t->kind] + SHIP_R;
  switch (t->kind) {
    case SHARD: case IDOL: case RELIC:
      if (!touching) return true;
      if (g.cargo < HOLD) g.cargo++; // more still scores, but earns no bank bonus
      gain(value[t->kind], t->x, t->y, "+%d");
      burst(t->x, t->y, SPARK, 6, 50);
      return false;
    case FUEL:
      if (!touching) return true;
      g.fuel = fminf(100, g.fuel + 35);
      pop(t->x, t->y, "FUEL", 0);
      return false;
    case STALACTITE:
      if (!t->on) { // hangs until the ship is below, then shakes for a moment
        t->on = fabsf(g.x - t->x) < 26 && g.y > t->y && g.y < t->y + 150;
        t->t = 0;
        return true;
      }
      if (t->t < 0.5f) return true;
      t->vy += 150 * STEP;
      t->y += t->vy * STEP;
      if (!g.dead && fabsf(g.x - t->x) < SHIP_R + 4 && g.y > t->y - 4 && g.y < t->y + 18 + SHIP_R) hurt("STALACTITE");
      else if (!solid(t->x, t->y + 18)) return true;
      burst(t->x, t->y + 12, DUST, 8, 60);
      return false;
    case ROCK:
      if (solid(t->x + copysignf(radius[ROCK], t->vx), t->y)) t->vx = -t->vx;
      t->x += t->vx * STEP;
      if (touching) bump(to, "FLOATING ROCK");
      return true;
    case JELLY: {
      int pull = to.d < 150 && !g.dead ? 38 : 0;
      t->vx += (to.x * pull - t->vx) * STEP;
      t->vy += (to.y * pull - t->vy) * STEP;
      if (solid(t->x + t->vx * STEP + copysignf(8, t->vx), t->y)) t->vx *= -0.6f;
      else t->x += t->vx * STEP;
      if (solid(t->x, t->y + t->vy * STEP + copysignf(8, t->vy))) t->vy *= -0.6f;
      else t->y += t->vy * STEP;
      if (touching) {
        bump(to, "STUNG BY A JELLY");
        t->vx = -to.x * 60;
        t->vy = -to.y * 60;
      }
      return true;
    }
    case SPITTER:
      if (to.d > 150 || g.dead) t->t = fminf(t->t, 1.5f); // always a moment of warning
      else if (t->t > 2.4f) {
        t->t = 0;
        add(SHOT, t->x + to.x * 10, t->y + to.y * 10, to.x * 70, to.y * 70);
      }
      if (touching) bump(to, "BITTEN BY A SPITTER");
      return true;
    case LASER:
      if (laser_state(t) == BURNING && fabsf(g.y - t->y) < SHIP_R) hurt("CUT BY A LASER");
      return true;
    case SHOT:
      t->x += t->vx * STEP;
      t->y += t->vy * STEP;
      if (touching) hurt("SHOT BY A SPITTER");
      return !touching && t->t < 5 && !solid(t->x, t->y);
    case MISSILE: {
      // Turns slowly towards the ship: a ship behind the eye makes it fly into the eye.
      float now = atan2f(t->vy, t->vx), off = atan2f(to.y, to.x) - now;
      if (off > PI) off -= 2 * PI;
      if (off < -PI) off += 2 * PI;
      float a = now + clamp(off, -MISSILE_TURN * STEP, MISSILE_TURN * STEP), v = length(t->vx, t->vy);
      v += (MISSILE_SPEED - v) * STEP * 2;
      t->vx = cosf(a) * v;
      t->vy = sinf(a) * v;
      t->x += t->vx * STEP;
      t->y += t->vy * STEP;
      if (rnd(100) < 15) add_bit(SMOKE, t->x, t->y, 0, 0, 0.4f);
      float eye_d = g.eye.state == FIGHT ? length(t->x - g.eye.x, t->y - g.eye.ey) : 999;
      if (eye_d > EYE_R + 14) t->on = true; // it left the eye, from now on it can hit it
      bool hit = t->on && eye_d < EYE_R + 3;
      if (hit) hit_eye();
      if (touching) hurt("MISSILE");
      if (!touching && !hit && t->t < MISSILE_LIFE && !solid(t->x, t->y) && g.eye.state == FIGHT) return true;
      burst(t->x, t->y, FIRE, 10, 70);
      return false;
    }
  }
  return false;
}

// ---- Bosses ----

static void run_eye(void) {
  g.eye.hit = fmaxf(0, g.eye.hit - STEP);
  if (g.eye.state == ASLEEP && g.y > g.eye.y + 22) {
    g.eye.state = FIGHT;
    say("MAKE ITS MISSILES HIT IT");
  }
  if (g.eye.state != FIGHT) return;
  int before = (g.eye.t + 1.5f) / 3;
  g.eye.t += STEP;
  g.eye.x = 160 + 80 * sinf(g.eye.t * 0.5f);
  g.eye.ey = g.eye.y + 125 - 35 * sinf(g.eye.t * 0.8f);
  if ((int)((g.eye.t + 1.5f) / 3) != before && !g.dead) { // every 3 s
    int missiles = 0;
    bool fuel = false;
    for (const thing_t *t = g.things; t < g.things + g.thing_count; t++) {
      missiles += t->kind == MISSILE;
      fuel |= t->kind == FUEL && t->y > g.eye.y && t->y < g.eye.y + EYE_ROOM_H;
    }
    if (missiles < 2) add(MISSILE, g.eye.x, g.eye.ey - EYE_R, g.x < g.eye.x ? 12 : -12, -50);
    if (g.fuel < 40 && !fuel) add(FUEL, g.x < 160 ? 270 : 50, g.eye.y + 150, 0, 0);
  }
  // Missiles start upwards, away from the ship: time to get behind the eye before they have turned round.
  toward_t to = toward_ship(g.eye.x, g.eye.ey);
  if (!g.dead && to.d < EYE_R + SHIP_R) shove(to); // costs no hull: hiding behind the eye is how to win
}

static void run_worm(void) {
  int segment = (int)g.y / CHUNK / SEGMENT, start = (segment * SEGMENT + BOSS_CHUNK) * CHUNK;
  if (!g.worm.here && segment % 2 == 1 && g.y > start + 40 && g.y < start + CHUNK) {
    g.worm.here = true;
    g.worm.y = g.y - WORM_BEHIND;
    g.worm.end = start + (SEGMENT - 1 - BOSS_CHUNK) * CHUNK;
    g.worm.speed = fminf(60, 36 + 4 * segment);
    g.worm.gone = 0;
    say("A WORM! DIVE!");
  }
  if (!g.worm.here) return;
  if (g.worm.gone > 0) { // stuck in the rock, it pulls back
    g.worm.gone += STEP;
    g.worm.y -= 80 * STEP;
    if (g.worm.gone > 3) g.worm.here = false;
    return;
  }
  g.worm.y = fmaxf(g.worm.y + g.worm.speed * STEP, g.y - WORM_BEHIND); // never far behind
  if (g.y > g.worm.end) {
    g.worm.gone = STEP;
    boss_beaten("THE WORM IS STUCK", g.x, g.y - 20);
  } else if (!g.dead && g.y - SHIP_R < g.worm.y) {
    hurt("EATEN BY THE WORM");
    g.vy = fmaxf(g.vy, 60);
    g.worm.y -= 100; // it chews for a moment
  }
}

// One physics step of STEP seconds.
static void step(bool left, bool right) {
  g.time += STEP;
  g.safe = fmaxf(0, g.safe - STEP);
  if (g.dead) g.dead_for += STEP;
  else {
    fly(left, right);
    stand_on_pad();
    int deepest = (g.y - 80) / 10;
    if (deepest > g.deepest) {
      g.score += deepest - g.deepest; // a point per metre
      g.deepest = deepest;
    }
    g.stranded = g.fuel <= 0 && length(g.vx, g.vy) < 8 ? g.stranded + STEP : 0;
    if (g.stranded > 2 && !g.dead) die("OUT OF FUEL");
  }
  while (made < g.y + 480) make_chunk();
  if (g.eye.state != NO_EYE) run_eye();
  run_worm();

  int count = g.thing_count, kept = 0;
  for (int i = 0; i < g.thing_count; i++) // live() can append shots and relics: those stay, their life starts in the next step
    if (i >= count || (g.things[i].y > g.y - 400 && live(&g.things[i]))) g.things[kept++] = g.things[i];
  g.thing_count = kept;
  kept = 0;
  for (int i = 0; i < g.pad_count; i++)
    if (g.pads[i].y > made - ROWS) g.pads[kept++] = g.pads[i];
  g.pad_count = kept;
  if (g.eye.y < made - ROWS) g.eye.state = NO_EYE;
  for (int i = 0; i < g.bit_count;) {
    bit_t *b = &g.bits[i];
    b->life -= STEP;
    b->x += b->vx * STEP;
    b->y += b->vy * STEP;
    if (b->look != SMOKE) b->vy += GRAVITY * STEP;
    if (b->life > 0) i++;
    else *b = g.bits[--g.bit_count];
  }
  kept = 0;
  for (int i = 0; i < g.pop_count; i++)
    if ((g.pops[i].t += STEP) < 1) g.pops[kept++] = g.pops[i];
  g.pop_count = kept;
}

// ---- Shapes ----

static float cam; // world y of the screen's top row
static int best;
static const uint16_t zones[][3] = { // open cave, rock, lit edge
  {RGB(12, 12, 28), RGB(56, 56, 88), RGB(168, 168, 208)},
  {RGB(8, 20, 24), RGB(24, 72, 80), RGB(96, 208, 192)},
  {RGB(20, 8, 28), RGB(80, 32, 96), RGB(216, 120, 224)},
  {RGB(28, 8, 8), RGB(96, 36, 28), RGB(248, 144, 72)},
};

static const uint16_t *zone(int y) { return zones[y < 0 ? 0 : y / ZONE % 4]; }
static int sy(float y) { return below(y) - below(cam); }
static bool blink(float t, float period) { return fmodf(t, period) < period / 2; }

// Filled convex polygon of n numbers: x, y pairs.
static void poly(const float *p, int n, uint16_t color) {
  float top = LCD_H, bottom = 0;
  for (int i = 1; i < n; i += 2) {
    top = fminf(top, p[i]);
    bottom = fmaxf(bottom, p[i]);
  }
  for (int y = fmaxf(0, ceilf(top - 0.5f)); y < LCD_H && y < bottom; y++) {
    float a = LCD_W, b = 0, m = y + 0.5f;
    for (int i = 0; i < n; i += 2) {
      int j = (i + 2) % n;
      float y1 = p[i + 1], y2 = p[j + 1];
      if ((y1 <= m) == (y2 <= m)) continue;
      float x = p[i] + (m - y1) * (p[j] - p[i]) / (y2 - y1);
      a = fminf(a, x);
      b = fmaxf(b, x);
    }
    int left = below(a + 0.5f), w = below(b + 0.5f) - left;
    if (a < b) lcd_fill(left, y, w > 1 ? w : 1, 1, color);
  }
}
#define POLY(color, ...) poly((const float[]){__VA_ARGS__}, sizeof((const float[]){__VA_ARGS__}) / sizeof(float), color)

static void text(int x, int y, int scale, uint16_t color, const char *s) {
  lcd_text_big(x + scale, y + scale, scale, INK, s);
  lcd_text_big(x, y, scale, color, s);
}

static void centered(int y, int scale, uint16_t color, const char *s) { text(160 - (int)strlen(s) * 9 * scale / 2, y, scale, color, s); }

// ---- Cave ----

// Every textured tile is sent again while scrolling. So the detail sits along the edges, which change anyway, and is sparse elsewhere.

static uint32_t hash(uint32_t n) {
  n = (n ^ n >> 15) * 0x2c1b3c6d;
  n = (n ^ n >> 12) * 0x297a2d39;
  return n ^ n >> 15;
}

// Smooth 0..range along y, a new random value every `every` rows.
static int wave(int seed, int y, int every, int range) {
  int i = below((float)y / every), a = hash(seed + i * 8) % (range + 1), b = hash(seed + i * 8 + 8) % (range + 1);
  float t = (float)(y - i * every) / every;
  return a + (b - a) * t * t * (3 - 2 * t);
}

// Lighter rock that frays out away from the edge at x; dir points into the rock.
static void shade_edge(int x, int y, int w, int dir, int limit, uint16_t color) {
  int wide = 2 + wave(dir + 3, w, 7, 5);
  if (wide > limit) wide = limit;
  lcd_fill(dir < 0 ? x - wide : x, y, wide, 1, color);
  for (int i = w & 1; i < 4 && wide + i < limit; i += i < 3 ? 2 : 3) lcd_pixel(dir < 0 ? x - wide - i - 1 : x + wide + i, y, color);
}

static bool in_rock(int x, int w) {
  row_t s = row(w);
  return x < s.l - 18 || x > s.r + 18 || (x > s.a + 14 && x < s.b - 14);
}

// Cracks, pebbles and glints, at most one per 32x32 cell of solid rock.
static void draw_marks(void) {
  int top = below(cam) + HUD_H;
  for (int cy = top < 0 ? 0 : top >> 5; cy <= (top + LCD_H) >> 5; cy++)
    for (int cx = 0; cx < LCD_W / 32; cx++) {
      uint32_t h = hash(cy * 16 + cx);
      int x = cx * 32 + 4 + (h & 15), w = cy * 32 + 6 + (h >> 4 & 15), kind = h >> 8 & 7, y = sy(w);
      if (kind > 5 || y < HUD_H + 4 || !in_rock(x, w - 4) || !in_rock(x + 8, w + 6)) continue;
      const uint16_t *z = zone(w);
      uint16_t dark = mix(z[1], 0, 12);
      if (kind < 3) for (int i = 0; i < 4; i++) lcd_fill(x + i * 2, y + (kind == 1 ? -i : i) + (i & 1), 3, 1, dark); // crack
      else if (kind < 5) { // pebble
        lcd_fill(x, y, 6, 4, dark);
        lcd_fill(x + 1, y - 1, 4, 4, mix(z[1], z[2], 9));
      } else { // glint
        lcd_fill(x + 1, y - 2, 1, 5, z[2]);
        lcd_fill(x - 1, y, 5, 1, z[2]);
      }
    }
}

static void draw_cave(void) {
  for (int y = HUD_H; y < LCD_H; y++) {
    int w = y + below(cam), far = y + (below(cam) >> 3) * 2; // the far wall moves in steps of 2 px, to be sent half as often
    const uint16_t *z = zone(w);
    uint16_t rock = z[1], edge = z[2], wall = mix(z[0], rock, 9), light = mix(rock, edge, 7);
    row_t s = row(w), up = row(w - 2), down = row(w + 1);
    int fl = 70 + wave(1, far, 28, 60) + wave(5, far, 9, 12), fr = 250 - wave(3, far, 28, 60) - wave(7, far, 9, 12);
    if (fl < s.l) fl = s.l;
    if (fr > s.r) fr = s.r;
    if (fr < fl) fr = fl;
    lcd_fill(0, y, s.l, 1, rock);
    lcd_fill(s.l, y, fl - s.l, 1, wall);
    lcd_fill(fl, y, fr - fl, 1, z[0]);
    lcd_fill(fr, y, s.r - fr, 1, wall);
    lcd_fill(s.r, y, LCD_W - s.r, 1, rock);
    shade_edge(s.l, y, w, -1, s.l, light);
    shade_edge(s.r, y, w, 1, LCD_W - s.r, light);
    lcd_fill(s.l - 2, y, 2, 1, edge);
    lcd_fill(s.r, y, 2, 1, edge);
    // Rock below open cave is a floor: light it. And close the outline below a ledge.
    lcd_fill(up.l, y, s.l - up.l, 1, edge);
    lcd_fill(s.r, y, up.r - s.r, 1, edge);
    lcd_fill(down.l, y, s.l - down.l, 1, edge);
    lcd_fill(s.r, y, down.r - s.r, 1, edge);
    if (s.b <= s.a) continue;
    lcd_fill(s.a, y, s.b - s.a, 1, rock);
    shade_edge(s.a, y, w, 1, (s.b - s.a) >> 1, light);
    shade_edge(s.b, y, w, -1, (s.b - s.a) >> 1, light);
    lcd_fill(s.a, y, 2, 1, edge);
    lcd_fill(s.b - 2, y, 2, 1, edge);
    if (up.b <= up.a) lcd_fill(s.a, y, s.b - s.a, 1, edge);
    else {
      lcd_fill(s.a, y, up.a - s.a, 1, edge);
      lcd_fill(up.b, y, s.b - up.b, 1, edge);
    }
  }
  draw_marks();
  for (const pad_t *p = g.pads; p < g.pads + g.pad_count; p++) {
    int y = sy(p->y);
    uint16_t color = p->used ? GREY : blink(g.time, 0.8f) ? GREEN : mix(GREEN, 0, 16);
    lcd_fill(p->x, y, p->w, 4, color);
    for (int x = 0; x < p->w; x += 8) lcd_fill(p->x + x, y + 1, 4, 2, INK);
    lcd_fill(p->x, y - 5, 2, 5, color);
    lcd_fill(p->x + p->w - 2, y - 5, 2, 5, color);
  }
}

// ---- Creatures and loot ----

static void draw_thing(const thing_t *t) {
  int x = below(t->x), y = sy(t->y);
  if (y < -30 || y > LCD_H + 30) return;
  switch (t->kind) {
    case SHARD:
      POLY(CYAN, x, y - 6, x + 4, y, x, y + 6, x - 4, y);
      POLY(WHITE, x, y - 6, x + 1, y, x, y + 6, x - 4, y);
      break;
    case IDOL: // a little stone head
      lcd_fill(x - 6, y - 7, 12, 14, GOLD);
      lcd_fill(x - 8, y + 5, 16, 3, mix(GOLD, 0, 12));
      lcd_fill(x - 4, y - 3, 3, 3, INK);
      lcd_fill(x + 1, y - 3, 3, 3, INK);
      lcd_fill(x - 3, y + 2, 6, 1, INK);
      break;
    case RELIC:
      lcd_disc(x, y, 8, blink(g.time, 0.5f) ? RGB(255, 96, 200) : RGB(200, 64, 255));
      POLY(WHITE, x, y - 6, x + 5, y + 4, x - 5, y + 4);
      break;
    case FUEL:
      lcd_fill(x - 6, y - 7, 12, 15, RED);
      lcd_fill(x - 3, y - 9, 6, 2, GREY);
      lcd_text_big(x - 4, y - 8, 1, WHITE, "F");
      break;
    case STALACTITE:
      if (t->on && t->t < 0.5f) x += ((int)(g.time * 40) & 1) * 2 - 1;
      POLY(t->on ? ORANGE : GREY, x - 6, y - 2, x + 6, y - 2, x, y + 19);
      POLY(WHITE, x - 6, y - 2, x - 2, y - 2, x, y + 19);
      break;
    case ROCK:
      lcd_disc(x, y, 10, RGB(128, 96, 80));
      lcd_disc(x - 2, y - 2, 7, RGB(168, 136, 112));
      lcd_disc(x + 3, y + 3, 2, RGB(96, 64, 56));
      lcd_disc(x - 4, y - 3, 2, RGB(96, 64, 56));
      break;
    case JELLY: {
      int pulse = sinf(g.time * 5) > 0;
      for (int i = -7 - pulse; i <= 4; i++) { // the upper part of a disc
        int k = i < 3 ? i : 3, w = sqrtf((7 + pulse) * (7 + pulse) - k * k);
        lcd_fill(x - w, y - 1 + i, 2 * w + 1, 1, RGB(144, 248, 112));
      }
      for (int i = -1; i <= 1; i++) lcd_fill(x + i * 5 - 1, y + 4, 2, 6 - pulse * 2, RGB(120, 200, 96));
      lcd_fill(x - 4, y - 3, 3, 4, INK);
      lcd_fill(x + 2, y - 3, 3, 4, INK);
      break;
    }
    case SPITTER: {
      int swell = t->t > 1.6f ? 2 : 0; // about to shoot
      int side = g.x > t->x ? 1 : -1;
      lcd_disc(x, y, 8 + swell, RGB(200, 56, 104));
      lcd_disc(x + side * 5, y, 4 + swell, swell ? ORANGE : INK);
      lcd_fill(x - 2, y - 7, 4, 4, WHITE);
      lcd_fill(x - 1 + side, y - 6, 2, 2, INK);
      break;
    }
    case LASER: {
      row_t s = row(below(t->y));
      laser_t state = laser_state(t);
      if (state == BURNING) {
        lcd_fill(s.l, y - 2, s.r - s.l, 5, RED);
        lcd_fill(s.l, y - 1, s.r - s.l, 3, WHITE);
      } else if (state == WARN && blink(g.time, 0.16f)) lcd_fill(s.l, y, s.r - s.l, 1, RED);
      for (int side = -1; side <= 1; side += 2) { // a lamp on each wall shows the state
        int ex = side < 0 ? s.r : s.l;
        lcd_fill(ex - 5, y - 6, 10, 13, GREY);
        lcd_fill(ex + side * 3 - 2, y - 3, 4, 7, state == OPEN ? GREEN : state == WARN ? ORANGE : RED);
      }
      break;
    }
    case SHOT:
      lcd_disc(x, y, 3, ORANGE);
      lcd_disc(x, y, 1, WHITE);
      break;
    case MISSILE: {
      float v = length(t->vx, t->vy), dx = v > 0 ? t->vx / v : 0, dy = v > 0 ? t->vy / v : 0;
      POLY(t->on ? RED : GREY, x + dx * 8, y + dy * 8, x - dx * 6 - dy * 4, y - dy * 6 + dx * 4, x - dx * 6 + dy * 4, y - dy * 6 - dx * 4);
      lcd_disc(x - dx * 8, y - dy * 8, 2, blink(g.time, 0.1f) ? GOLD : ORANGE);
      break;
    }
  }
}

static void draw_gate(int y) {
  for (int x = 120; x < 200; x += 10) lcd_fill(x, sy(y), 9, WALL, x / 10 & 1 ? RED : RGB(120, 24, 40));
}

static void draw_eye(void) {
  if (g.eye.state == NO_EYE || g.eye.state == DEAD) return;
  if (g.eye.state == FIGHT) draw_gate(g.eye.y - WALL);
  draw_gate(g.eye.y + EYE_ROOM_H);
  int x = below(g.eye.x), y = sy(g.eye.ey);
  for (int i = 0; i < 8; i++) { // spikes
    float a = i * PI / 4 + g.time * 0.6f, c = cosf(a), s = sinf(a), r = EYE_R - 2;
    POLY(GREY, x + c * (r + 7), y + s * (r + 7), x + c * r - s * 5, y + s * r + c * 5, x + c * r + s * 5, y + s * r - c * 5);
  }
  lcd_disc(x, y, EYE_R, g.eye.hit > 0 && blink(g.eye.hit, 0.2f) ? RED : RGB(96, 96, 128));
  if (g.eye.state == ASLEEP) {
    lcd_fill(x - 10, y, 21, 2, INK);
    return;
  }
  lcd_disc(x, y, 12, WHITE);
  toward_t to = toward_ship(g.eye.x, g.eye.ey);
  lcd_disc(x + to.x * 5, y + to.y * 5, 6, RED);
  lcd_disc(x + to.x * 6, y + to.y * 6, 3, INK);
  for (int i = 0; i < g.eye.hp; i++) lcd_fill(x - g.eye.hp * 4 + i * 8, y - EYE_R - 12, 6, 4, RED);
}

static void draw_worm(void) {
  if (!g.worm.here) return;
  int y = sy(g.worm.y);
  for (int r = HUD_H; r < LCD_H && r < y - 10; r++) {
    row_t s = row(r + below(cam));
    lcd_fill(s.l + 2, r, s.r - s.l - 4, 1, (y - r) % 28 < 5 ? RGB(136, 48, 64) : RGB(200, 96, 88));
  }
  if (y < HUD_H - 12) return;
  row_t s = row(below(g.worm.y) - 10);
  float chew = sinf(g.time * 14) * 3;
  for (int x = s.l + 4; x < s.r - 12; x += 14) POLY(WHITE, x, y - 10, x + 13, y - 10, x + 6, y + 2 + (x / 14 & 1 ? chew : -chew));
  for (int side = -1; side <= 1; side += 2) {
    lcd_disc((s.l + s.r) / 2 + side * 26, y - 26, 8, WHITE);
    lcd_disc((s.l + s.r) / 2 + side * 26, y - 23, 4, INK);
  }
}

// ---- Ship ----

// A polygon in the ship's own coordinates. c and s belong to its angle.
static void ship_poly(float c, float s, const float *p, int n, uint16_t color) {
  float out[10];
  for (int i = 0; i < n; i += 2) {
    out[i] = g.x + p[i] * c - p[i + 1] * s;
    out[i + 1] = g.y - below(cam) + p[i] * s + p[i + 1] * c;
  }
  poly(out, n, color);
}
#define SHIP(color, ...) ship_poly(c, s, (const float[]){__VA_ARGS__}, sizeof((const float[]){__VA_ARGS__}) / sizeof(float), color)

static void draw_ship(void) {
  if (g.dead || (g.safe > 0 && blink(g.safe, 0.2f))) return; // blinks while it cannot be hit
  float c = cosf(g.angle), s = sinf(g.angle);
  for (int side = -1; side <= 1; side += 2) {
    if (side < 0 ? g.left : g.right) {
      nozzle_t n = nozzle(side, c, s);
      float x = n.x, y = n.y - below(cam), dx = n.dx, dy = n.dy, l = 13 + sinf(g.time * 90 + side) * 4;
      POLY(ORANGE, x - dy * 4, y + dx * 4, x + dy * 4, y - dx * 4, x + dx * l, y + dy * l);
      POLY(WHITE, x - dy * 2, y + dx * 2, x + dy * 2, y - dx * 2, x + dx * l * 0.6f, y + dy * l * 0.6f);
    }
    SHIP(GREY, side * 5, 2, side * 8, 0, side * 12, 6, side * 7, 9);  // the 45 degree thruster
    SHIP(GOLD, side * 3, 5, side * 5, 5, side * 6, 10, side * 3, 10); // leg
  }
  SHIP(WHITE, -8, -1, 8, -1, 6, 6, -6, 6);
  SHIP(RED, -8, -1, 8, -1, 7, 2, -7, 2);
  SHIP(CYAN, -6, -1, -4, -7, 0, -9, 4, -7, 6, -1);
  SHIP(WHITE, -3, -3, -2, -6, 0, -7, 0, -3);
}

static void draw_bits(void) {
  for (const bit_t *b = g.bits; b < g.bits + g.bit_count; b++) {
    int x = b->x, y = sy(b->y);
    if (y < HUD_H) continue;
    if (b->look == SMOKE) lcd_disc(x, y, 1, GREY);
    else if (b->look == FIRE) lcd_disc(x, y, 1 + b->life * 4, b->life > 0.5f ? GOLD : ORANGE);
    else lcd_fill(x, y, 2, 2, b->look == SPARK ? GOLD : GREY);
  }
}

static void draw_hud(void) {
  char s[16];
  lcd_fill(0, 0, LCD_W, HUD_H, INK);
  snprintf(s, sizeof s, "%d", g.score);
  lcd_text_big(4, 1, 1, WHITE, s);
  for (int i = 0; i < MAX_HULL; i++) {
    int x = 82 + i * 13;
    POLY(i < g.hull ? RED : RGB(56, 40, 56), x - 5, 6, x, 4, x + 5, 6, x + 4, 12, x, 15, x - 4, 12);
  }
  lcd_fill(118, 4, 82, 10, GREY);
  lcd_fill(119, 5, 80, 8, INK);
  lcd_fill(119, 5, g.fuel * 0.8f, 8, g.fuel >= 25 ? GREEN : blink(g.time, 0.4f) ? RED : ORANGE);
  snprintf(s, sizeof s, "*%d", g.cargo);
  lcd_text_big(206, 1, 1, g.cargo >= HOLD ? RED : CYAN, s);
  snprintf(s, sizeof s, "%dm", g.deepest);
  lcd_text_big(LCD_W - 3 - (int)strlen(s) * 9, 1, 1, GREY, s);
}

static void draw(void) {
  // The boss room fits the screen, so the camera rests there.
  float want = g.eye.state == FIGHT ? g.eye.y - WALL - HUD_H : g.y - (g.worm.here ? CHASED_Y : SHIP_Y) + g.vy * 0.25f;
  cam += (want - cam) * 0.12f;
  draw_cave();
  draw_worm();
  draw_eye();
  for (int i = 0; i < g.thing_count; i++) draw_thing(&g.things[i]);
  draw_bits();
  draw_ship();
  for (const pop_t *p = g.pops; p < g.pops + g.pop_count; p++) {
    int w = strlen(p->text) * 9;
    text(clamp(p->x - w / 2.0f, 2, 318 - w), sy(p->y) - 14 - p->t * 20, 1, GOLD, p->text);
  }
  if (g.time - g.message_at < 2.5f) centered(206, 1, WHITE, g.message);
  draw_hud();
}

// Each side of the badge glows with its thruster; otherwise the LEDs are a dimmer fuel gauge.
static void draw_leds(void) {
  bool boss = g.worm.here || g.eye.state == FIGHT;
  led_rgb_t leds[LED_COUNT];
  for (int i = 0; i < LED_COUNT; i++) {
    int up = i < 7 ? 6 - i : i - 7; // 0 = lowest
    if (g.safe > 1.2f || (g.dead && g.dead_for < 0.6f)) leds[i] = (led_rgb_t){40, 0, 0};
    else if ((i < 7 ? g.left : g.right) && up < 3) leds[i] = (led_rgb_t){40 - up * 9, 13 - up * 3, 0};
    else if (g.on_pad) leds[i] = (led_rgb_t){0, 20, 4};
    else if (up * 14 >= g.fuel) leds[i] = (led_rgb_t){0};
    else if (boss) leds[i] = (led_rgb_t){12 + 8 * sinf(g.time * 6), 0, 14};
    else leds[i] = g.fuel < 25 ? (led_rgb_t){12, 0, 0} : (led_rgb_t){0, 6, 4};
  }
  badge_leds(leds);
}

// ---- Flow ----

// UP and RIGHT are the outermost buttons beside MENU, one per thumb.
#define LEFT_THRUSTER BTN_UP
#define RIGHT_THRUSTER BTN_RIGHT

static void start(void) {
  new_game(badge_ms());
  cam = g.y - SHIP_Y;
}

// Waits on a finished picture. True to play, false to leave.
static bool wait_for_start(void) {
  while (1) {
    uint8_t pressed = badge_frame();
    if (pressed & BTN_MENU) return false;
    if (pressed & (LEFT_THRUSTER | RIGHT_THRUSTER)) return true;
  }
}

static bool title(void) {
  char s[40] = "UP/RIGHT: start";
  if (best) snprintf(s, sizeof s, "UP/RIGHT: start   BEST %d", best);
  start();
  draw();
  draw_leds();
  centered(26, 3, GOLD, "MOON CAVE");
  lcd_fill(0, 122, LCD_W, 100, INK);
  centered(126, 1, WHITE, "UP fires the left thruster,");
  centered(142, 1, WHITE, "RIGHT the right one, both lift.");
  centered(162, 1, CYAN, "Artifacts are heavy: land on");
  centered(178, 1, CYAN, "green pads to bank and refuel.");
  centered(200, 1, GOLD, s);
  return wait_for_start();
}

static bool results(bool record) {
  char s[40];
  lcd_fill(40, 62, 240, 128, GOLD);
  lcd_fill(42, 64, 236, 124, INK);
  centered(70, 1, RED, g.cause);
  snprintf(s, sizeof s, "%d", g.score);
  centered(90, 3, WHITE, s);
  snprintf(s, sizeof s, "BEST %d", best);
  centered(140, 1, record ? GOLD : GREY, record ? "NEW RECORD!" : s);
  snprintf(s, sizeof s, "%d m deep, %d bosses", g.deepest, g.bosses);
  centered(156, 1, GREY, s);
  centered(172, 1, CYAN, "UP/RIGHT: again");
  return wait_for_start();
}

// True when the ship is lost, false when the player leaves.
static bool play(void) {
  uint32_t last = play_ms(), owed = 0;
  while (g.dead_for < 1.5f) {
    uint32_t now = play_ms();
    owed += now - last < 100 ? now - last : 100;
    last = now;
    uint8_t held = badge_buttons();
    for (; owed >= STEP_MS; owed -= STEP_MS) step(held & LEFT_THRUSTER, held & RIGHT_THRUSTER);
    draw();
    draw_leds();
    if (play_frame() & BTN_EXIT) return false;
  }
  return true;
}

void moon_run(void) {
  best = save_load(SAVE_MOON);
  if (!title()) return;
  while (1) {
    start();
    bool lost = play(), record = g.score > best;
    if (record) save_store(SAVE_MOON, best = g.score); // also when leaving with MENU
    if (!lost || !results(record)) return;
  }
}
