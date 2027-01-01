// Aether Orb: tilt a metal orb through suspended mazes, brake it, hop it, beat the clock.
// AETHER.md explains the rules and the numbers, aether_levels.txt has the levels.
// Units: pixels and seconds. From top to bottom: tuning, levels, rules (no drawing, no input), pictures, input, screens.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include "owlwell_font.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- Feel: tune these on the badge ----

#define STEPS 120            // of physics per second
#define DT (1.0f / STEPS)
#define R 6.0f               // the orb's radius
#define ACCEL 300.0f         // px/s2 at full tilt
#define DRAG 1.1f            // share of speed lost per second
#define TOP_SPEED 340.0f
#define ICE_ACCEL 0.7f       // of ACCEL
#define ICE_DRAG 0.1f
#define BRAKE_DRAG 8.0f
#define BRAKE_ICE 1.8f
#define BRAKE_ACCEL 0.12f    // of ACCEL: what tilt still does to a braking orb
#define BRAKE_HOLD 10.0f     // a slower orb stands still
#define BOUNCE 0.35f
#define BUMPER_R 7.0f
#define BUMPER_BOUNCE 1.3f
#define BUMPER_KICK 90.0f
#define BOOST 300.0f
#define BELT 90.0f           // speed of a conveyor
#define BELT_GRIP 4.0f
#define HOP_TIME 0.35f
#define HOP_COOL 1.2f        // from one hop to the next
#define HOP_EARLY 0.15f      // a press this long before that still counts
#define HOP_ACCEL 0.35f      // of ACCEL: control in the air
#define TEETER_FROM 0.2f     // overhang, as part of the diameter...
#define TEETER_TO 0.55f      // ...at which the orb falls
#define TEETER_PULL 70.0f
#define BRIDGE 5.0f          // half the width of a narrow bridge
#define GLASS_TIME 0.7f
#define GLASS_BACK 3.0f
#define WARN 0.45f           // a laser flickers this long before it strikes
#define FALL_TIME 0.22f
#define BURST_TIME 0.2f      // both together: from dying to trying again
#define WIN_TIME 0.7f

#define DEAD_ZONE 3.0f       // degrees round neutral
#define FULL_TILT 25.0f
#define DPAD_TILT 0.75f      // what an arrow is worth when the D-pad steers
#define LEAD 0.25f           // the camera looks this many seconds ahead...
#define LEAD_MAX 48.0f       // ...but no further than this

#define VOID_SPEED 15.0f     // Endless: how fast the void rises at first...
#define VOID_FASTER 1.3f     // ...how much faster per room...
#define VOID_TOP 42.0f       // ...and at most
#define VOID_NEAR 190.0f     // it never falls further behind
#define VOID_CORE 26.0f      // a core pushes it back

#define ABYSS RGB(0x0B, 0x0E, 0x14)
#define GRID RGB(0x14, 0x1A, 0x24)
#define PANEL RGB(0x12, 0x18, 0x22)
#define WHITE RGB(242, 247, 255)
#define GREY RGB(0x8F, 0xA0, 0xBA)
#define DIM RGB(0x3A, 0x46, 0x5A)
#define CYAN RGB(0, 0xF0, 0xFF)
#define TEAL RGB(0x12, 0x3A, 0x46)
#define RED RGB(0xFF, 0x2A, 0x5F)
#define GOLD RGB(0xFF, 0xC8, 0x3D)
#define LIME RGB(0x39, 0xFF, 0x88)
#define VIOLET RGB(0x9D, 0x4E, 0xDD)
#define BLUE RGB(0x3D, 0x8B, 0xFF)
#define ORANGE RGB(0xFF, 0x8A, 0x3D)

// ---- Levels ----

#define LEVELS 24
#define PER_SECTOR 6
#define MAX_TILES 560 // as many as fit into bg beside everything else
#define MAX_THINGS 12 // per level
#define ROOM_ROWS 10
#define TILE 16

static const char level_text[] = {
#embed "aether_levels.txt"
  , 0
};

enum { LASER, SAW, WARP, WELL };
typedef struct { uint8_t kind, c, c2; int16_t r, r2; float a, b, phase; } thing_t; // tiles; period and on, or radius and pull

typedef enum { ROLLING, FALLING, BURST, WON } fate_t;
enum { HIT = 1, BUMPED = 2, CORE = 4, PLATE = 8, BOOSTED = 16, WARPED = 32, HOPPED = 64, LANDED = 128, CRACKED = 256, DIED = 512, ESCAPED = 1024, EDGE = 2048 };

// All that the rules change, so a copy of it is a saved game. The test tries out moves on copies.
typedef struct {
  float x, y, vx, vy;
  float hop, cool, want;       // seconds left in the air, until the next hop, and that a press is remembered
  float since;                 // since the fate changed
  float void_y;                // Endless: everything below is gone
  float event_x, event_y, hit; // where the last event was; how hard the orb hit
  int ticks, events, cracked;  // cracked: how many glass tiles are not whole
  fate_t fate;
  uint8_t cores;
  bool braking, on_plate, on_boost, on_warp, on_edge, swapped, unlocked, blue_up, orange_up;
  char tile[MAX_TILES];
  uint16_t glass[MAX_TILES];   // steps since it was touched, 0 = whole
} sim_t;

typedef struct { float x, y, vx, vy, left; uint16_t colour; } spark_t;
typedef struct { float x, y, age; uint16_t colour; } ring_t;
#define SPARKS 40
#define RINGS 4
#define TRAIL 14

typedef struct __attribute__((may_alias)) {
  uint8_t picture[MAX_TILES * TILE * TILE]; // the level without what moves, as numbers of theme colours
  sim_t sim;
  thing_t thing[2 * MAX_THINGS];
  spark_t spark[SPARKS];
  ring_t ring[RINGS];
  struct { float x, y; } trail[TRAIL];
  uint16_t queue[MAX_TILES], dist[MAX_TILES]; // the title's orb looks for its way
} world_t;
_Static_assert(sizeof(world_t) <= sizeof bg, "the world must fit into bg");
// RAM is nearly full, so the world lives in the spare picture, which nothing else uses meanwhile.
#define world (*(world_t *)bg)
#define sim world.sim

static struct {
  int number, sector; // 0 is the title screen's
  const char *name, *tip;
  int gold; // in 1/100 s
  int cols, rows, things, start_c, start_r;
  bool endless;
  int top, room; // Endless: the highest row built so far, and the room reached
} level;

static int wrap(int r) { return ((r % level.rows) + level.rows) % level.rows; } // Endless reuses rows that are far below
static int tile_index(int c, int r) { return wrap(r) * level.cols + c; }
static bool inside(int c, int r) {
  return c >= 0 && c < level.cols && (level.endless ? r >= level.top && r < level.top + level.rows && r < ROOM_ROWS : r >= 0 && r < level.rows);
}
static char tile_at(int c, int r) { return inside(c, r) ? sim.tile[tile_index(c, r)] : level.endless && r < level.top ? '#' : '_'; }
static int floor_div(float v) { return (int)floorf(v / TILE); }

static const char *next_line(const char *p) {
  while (*p && *p != '\n') p++;
  return *p ? p + 1 : p;
}
static bool starts(const char *p, const char *word) {
  size_t n = strlen(word);
  return !strncmp(p, word, n) && (p[n] == ' ' || p[n] == '\n');
}
// The line after the n-th "level" or "room", and that line itself.
static const char *find_level(const char *word, int n, const char **title) {
  const char *p = level_text;
  for (; *p; p = next_line(p))
    if (starts(p, word) && !n--) { *title = p; return next_line(p); }
  return 0;
}
static int count_rooms(void) {
  const char *title;
  int n = 0;
  while (find_level("room", n, &title)) n++;
  return n;
}
static int row_length(const char *p) { // 0 if this line is not a row of a map
  int n = 0;
  while (p[n] > ' ') n++;
  return p[n] == '\n' && n >= 20 ? n : 0;
}
static const char *find_map(const char *p, int *cols, int *rows) {
  while (!starts(p, "map")) p = next_line(p);
  p = next_line(p);
  *cols = row_length(p), *rows = 0;
  for (const char *q = p; row_length(q); q = next_line(q)) ++*rows;
  return p;
}
static void copy_line(char *to, int size, const char *p) {
  while (*p && *p != '\n' && --size) *to++ = *p++;
  *to = 0;
}

static float decimal(const char **p) { // strtof() may need the heap, for which there is no room
  while (**p == ' ') ++*p;
  float sign = **p == '-' ? -1 : 1, v = 0, unit = 1;
  if (**p == '-') ++*p;
  for (; **p >= '0' && **p <= '9'; ++*p) v = v * 10 + **p - '0';
  if (**p == '.')
    for (++*p; **p >= '0' && **p <= '9'; ++*p) v += (**p - '0') * (unit /= 10);
  return sign * v;
}

static void read_map(const char *p, int top, bool mirrored) {
  for (int r = 0; row_length(p); r++, p = next_line(p))
    for (int c = 0; c < level.cols; c++) {
      char t = p[mirrored ? level.cols - 1 - c : c];
      if (mirrored && strchr("<>lr", t)) t = t == '<' ? '>' : t == '>' ? '<' : t == 'l' ? 'r' : 'l';
      if (t == 'P') level.start_c = c, level.start_r = top + r, t = '.';
      sim.tile[tile_index(c, top + r)] = t;
      if (sim.glass[tile_index(c, top + r)]) sim.glass[tile_index(c, top + r)] = 0, sim.cracked--;
    }
  for (; *p > '\n'; p = next_line(p)) {
    static const char *const kinds[] = {"laser", "saw", "warp", "well"};
    thing_t t = {0};
    while (t.kind < 4 && !starts(p, kinds[t.kind])) t.kind++;
    if (t.kind == 4 || level.things == 2 * MAX_THINGS) continue;
    const char *q = strchr(p, ' ');
    t.c = decimal(&q), t.r = top + (int)decimal(&q);
    if (t.kind == WELL) t.c2 = t.c, t.r2 = t.r;
    else t.c2 = decimal(&q), t.r2 = top + (int)decimal(&q);
    if (mirrored) t.c = level.cols - 1 - t.c, t.c2 = level.cols - 1 - t.c2;
    if (t.kind != WARP) t.a = decimal(&q);
    if (t.kind == LASER || t.kind == WELL) t.b = decimal(&q);
    if (t.kind == LASER || t.kind == SAW) t.phase = decimal(&q);
    world.thing[level.things++] = t;
  }
}

// ---- Rules ----

static float middle(int tile) { return tile * TILE + TILE / 2; }
static float clamp(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float seconds(void) { return sim.ticks * DT; }

static bool solid(char t) {
  return t == '#' || (t == 'B' && sim.blue_up) || (t == 'R' && sim.orange_up) || (t == 'Q' && !sim.unlocked);
}

static bool ground(float x, float y) {
  int c = floor_div(x), r = floor_div(y);
  char t = tile_at(c, r);
  if (t == '_') return false;
  if (t == 'x') return sim.glass[tile_index(c, r)] <= GLASS_TIME * STEPS;
  bool across = fabsf(y - middle(r)) <= BRIDGE, along = fabsf(x - middle(c)) <= BRIDGE;
  return t == '-' ? across : t == '|' ? along : t == '+' ? across || along : true;
}

static void saw_at(const thing_t *t, float *x, float *y) {
  float f = 0.5f - 0.5f * cosf(6.2831853f * (seconds() / t->a + t->phase));
  *x = middle(t->c) + (t->c2 - t->c) * TILE * f;
  *y = middle(t->r) + (t->r2 - t->r) * TILE * f;
}

// 2 = deadly, 1 = about to be, 0 = off
static int laser_state(const thing_t *t) {
  if (!t->a) return sim.unlocked ? 0 : 2;
  float at = fmodf(seconds() + t->phase, t->a);
  return at < t->b ? 2 : at > t->a - WARN ? 1 : 0;
}

static void event(int what, float x, float y) {
  sim.events |= what;
  sim.event_x = x, sim.event_y = y;
}

static void fate_is(fate_t fate) {
  sim.fate = fate;
  sim.since = 0;
  if (fate != FALLING) event(fate == WON ? ESCAPED : DIED, sim.x, sim.y);
}

static void bounce(float nx, float ny, float back, float kick) {
  float into = sim.vx * nx + sim.vy * ny;
  if (into >= 0) return;
  if (back < 1 && into > -25) back = 0; // settles against the wall
  float change = kick - (1 + back) * into;
  sim.vx += nx * change, sim.vy += ny * change;
  if (kick || into < -60) {
    sim.hit = -into;
    event(kick ? BUMPED : HIT, sim.x - nx * R, sim.y - ny * R);
  }
}

// The deepest contact goes first: after it, the seam between two walls of one row no longer sticks out.
static void collide(void) {
  for (int pass = 0; pass < 3; pass++) {
    int c0 = floor_div(sim.x), r0 = floor_div(sim.y);
    float deepest = 0, nx = 0, ny = 0;
    bool bumper = false;
    for (int r = r0 - 1; r <= r0 + 1; r++)
      for (int c = c0 - 1; c <= c0 + 1; c++) {
        char t = tile_at(c, r);
        float dx, dy, reach = R;
        if (t == 'O') dx = sim.x - middle(c), dy = sim.y - middle(r), reach = R + BUMPER_R;
        else if (solid(t)) dx = sim.x - clamp(sim.x, c * TILE, c * TILE + TILE), dy = sim.y - clamp(sim.y, r * TILE, r * TILE + TILE);
        else continue;
        float d = sqrtf(dx * dx + dy * dy);
        if (reach - d <= deepest) continue;
        if (d < 0.01f) { // inside a wall: back to where it came from
          float v = sqrtf(sim.vx * sim.vx + sim.vy * sim.vy);
          dx = v > 1 ? -sim.vx : 0, dy = v > 1 ? -sim.vy : 1, d = v > 1 ? v : 1;
          deepest = R;
        } else deepest = reach - d;
        nx = dx / d, ny = dy / d;
        bumper = t == 'O';
      }
    if (!deepest) return;
    sim.x += nx * deepest, sim.y += ny * deepest;
    bounce(nx, ny, bumper ? BUMPER_BOUNCE : BOUNCE, bumper ? BUMPER_KICK : 0);
  }
}

static bool touches(char kind) { // does the orb touch a tile of this kind?
  for (int i = 0; i < 9; i++) {
    int c = floor_div(sim.x) + i % 3 - 1, r = floor_div(sim.y) + i / 3 - 1;
    if (tile_at(c, r) == kind && hypotf(sim.x - clamp(sim.x, c * TILE, c * TILE + TILE), sim.y - clamp(sim.y, r * TILE, r * TILE + TILE)) < R + 1) return true;
  }
  return false;
}

// A block waits with rising until the orb is off it.
static void move_blocks(void) {
  if (sim.blue_up == sim.swapped && (sim.swapped || !touches('B'))) sim.blue_up = !sim.swapped;
  if (sim.orange_up != sim.swapped && (!sim.swapped || !touches('R'))) sim.orange_up = sim.swapped;
}

static void meet_things(float *ax, float *ay) {
  bool grounded = sim.hop <= 0, near_warp = false;
  for (int i = 0; i < level.things; i++) {
    const thing_t *t = &world.thing[i];
    float x = middle(t->c), y = middle(t->r), x2 = middle(t->c2), y2 = middle(t->r2);
    if (t->kind == WELL) {
      float dx = x - sim.x, dy = y - sim.y, d = sqrtf(dx * dx + dy * dy);
      if (d >= t->a || d < 1) continue;
      float pull = t->b * (1 - 0.6f * d / t->a) / d;
      *ax += dx * pull, *ay += dy * pull;
    } else if (t->kind == WARP) {
      bool first = hypotf(sim.x - x, sim.y - y) < 9, second = hypotf(sim.x - x2, sim.y - y2) < 9;
      near_warp |= first || second;
      if (sim.on_warp || !(first || second)) continue;
      sim.on_warp = true;
      sim.x = first ? x2 : x, sim.y = first ? y2 : y;
      event(WARPED, sim.x, sim.y);
      return;
    } else if (!grounded) continue; // hopping clears beams and saws
    else if (t->kind == SAW) {
      saw_at(t, &x, &y);
      if (hypotf(sim.x - x, sim.y - y) < 7 + R * 0.7f) fate_is(BURST);
    } else if (laser_state(t) == 2) {
      bool upright = t->c == t->c2;
      float off = upright ? sim.x - x : sim.y - y, along = upright ? sim.y : sim.x;
      float from = upright ? fminf(y, y2) : fminf(x, x2), to = upright ? fmaxf(y, y2) : fmaxf(x, x2);
      if (fabsf(off) < 1 + R * 0.7f && along > from - TILE / 2 && along < to + TILE / 2) fate_is(BURST);
    }
  }
  if (!near_warp) sim.on_warp = false;
}

// ax and ay: -1 to 1 towards the screen's right and bottom.
static void step(float ax, float ay, bool brake, bool hop) {
  if (sim.fate != WON) sim.ticks++; // the clock
  sim.since += DT;
  if (level.endless) {
    sim.void_y -= fminf(VOID_TOP, VOID_SPEED + VOID_FASTER * level.room) * DT;
    sim.void_y = fminf(sim.void_y, sim.y + VOID_NEAR);
    if (sim.fate == ROLLING && sim.y > sim.void_y) fate_is(BURST);
  }
  for (int i = 0, left = sim.cracked; left; i++) { // broken glass comes back
    if (!sim.glass[i]) continue;
    left--;
    if (++sim.glass[i] > (GLASS_TIME + GLASS_BACK) * STEPS) sim.glass[i] = 0, sim.cracked--;
  }
  if (sim.fate == FALLING) {
    sim.x += sim.vx * DT, sim.y += sim.vy * DT;
    sim.vx *= 1 - 4 * DT, sim.vy *= 1 - 4 * DT;
    if (sim.since >= FALL_TIME) fate_is(BURST);
  }
  if (sim.fate != ROLLING) return;

  sim.want = hop ? HOP_EARLY : sim.want - DT;
  sim.cool = fmaxf(0, sim.cool - DT);
  if (sim.want > 0 && !sim.cool) {
    sim.hop = HOP_TIME;
    sim.cool = HOP_COOL;
    sim.want = 0;
    event(HOPPED, sim.x, sim.y);
  } else if (sim.hop > 0 && (sim.hop -= DT) <= 0) event(LANDED, sim.x, sim.y);
  bool grounded = sim.hop <= 0;
  sim.braking = brake && grounded;

  int c = floor_div(sim.x), r = floor_div(sim.y);
  char t = grounded ? tile_at(c, r) : 0;
  bool ice = t == 'I';
  float grip = !grounded ? HOP_ACCEL : brake ? BRAKE_ACCEL : ice ? ICE_ACCEL : 1;
  float drag = !grounded ? 0 : brake ? (ice ? BRAKE_ICE : BRAKE_DRAG) : ice ? ICE_DRAG : DRAG;
  ax *= ACCEL * grip, ay *= ACCEL * grip;
  if (!brake) {
    if (t == '<') ax += (-BELT - sim.vx) * BELT_GRIP;
    if (t == '>') ax += (BELT - sim.vx) * BELT_GRIP;
    if (t == '^') ay += (-BELT - sim.vy) * BELT_GRIP;
    if (t == 'v') ay += (BELT - sim.vy) * BELT_GRIP;
  }
  meet_things(&ax, &ay);
  if (sim.fate != ROLLING) return;

  sim.on_edge = false;
  if (grounded) {
    // A small overhang may cross the floor's end a bit; beyond that the orb falls.
    const float over = (TEETER_TO - 0.5f) * 2 * R, teeter = (0.5f - TEETER_FROM) * 2 * R;
    if (!ground(sim.x, sim.y) && !ground(sim.x - over, sim.y) && !ground(sim.x + over, sim.y) && !ground(sim.x, sim.y - over) && !ground(sim.x, sim.y + over)) {
      fate_is(FALLING);
      return;
    }
    static const float dirs[8][2] = {{1, 0}, {0.707f, 0.707f}, {0, 1}, {-0.707f, 0.707f}, {-1, 0}, {-0.707f, -0.707f}, {0, -1}, {0.707f, -0.707f}};
    float px = 0, py = 0;
    for (int i = 0; i < 8; i++)
      if (!ground(sim.x + dirs[i][0] * teeter, sim.y + dirs[i][1] * teeter)) px += dirs[i][0], py += dirs[i][1];
    float p = sqrtf(px * px + py * py);
    if (p > 0.5f) {
      sim.on_edge = true;
      event(EDGE, sim.x + px / p * R, sim.y + py / p * R);
      if (!brake) ax += px / p * TEETER_PULL, ay += py / p * TEETER_PULL;
    }
    if (t == 'x' && !sim.glass[tile_index(c, r)]) {
      sim.glass[tile_index(c, r)] = 1;
      sim.cracked++;
      event(CRACKED, middle(c), middle(r));
    }
    bool plate = t == '1' || t == '2';
    if (plate && !sim.on_plate) {
      if (t == '1') sim.swapped = !sim.swapped;
      else sim.unlocked = true; // for good, so that nobody gets locked in
      event(PLATE, middle(c), middle(r));
    }
    sim.on_plate = plate;
    bool boost = t && strchr("udlr", t);
    if (boost) {
      float *along = t == 'l' || t == 'r' ? &sim.vx : &sim.vy, *across = along == &sim.vx ? &sim.vy : &sim.vx;
      float way = t == 'l' || t == 'u' ? -1 : 1;
      *along = way * fmaxf(BOOST, *along * way);
      if (!sim.on_boost) {
        *across *= 0.3f;
        event(BOOSTED, sim.x, sim.y);
      }
    }
    sim.on_boost = boost;
  }
  move_blocks();

  sim.vx += (ax - sim.vx * drag) * DT, sim.vy += (ay - sim.vy * drag) * DT;
  float v = sqrtf(sim.vx * sim.vx + sim.vy * sim.vy);
  if (v > TOP_SPEED) sim.vx *= TOP_SPEED / v, sim.vy *= TOP_SPEED / v;
  if (sim.braking && !ice && v < BRAKE_HOLD) sim.vx = sim.vy = 0;
  sim.x += sim.vx * DT, sim.y += sim.vy * DT;
  collide();

  for (int i = 0; i < 9; i++) { // cores are easy to touch, also in the air
    int cc = floor_div(sim.x) + i % 3 - 1, rr = floor_div(sim.y) + i / 3 - 1;
    char what = tile_at(cc, rr);
    float d = hypotf(sim.x - middle(cc), sim.y - middle(rr));
    if (what == 'C' && d < R + 5) {
      sim.tile[tile_index(cc, rr)] = '.';
      sim.cores++;
      sim.void_y += VOID_CORE;
      event(CORE, middle(cc), middle(rr));
    }
    if (what == 'G' && d < 10) fate_is(WON);
  }
}

// ---- Pictures: the theme and the level's picture ----

enum {
  P_VOID, P_FADE1, P_FADE2, P_FADE3, P_RIM, P_FLOOR, P_FLOOR2, P_SEAM, P_SHADE, P_WALL, P_TOP, P_LEFT, P_FACE, P_FACE2, P_RIVET,
  P_ICE, P_ICE2, P_ICE_SEAM, P_GLINT, P_BELT, P_RAIL, P_PAD, COLOURS
};
static uint16_t palette[COLOURS];

static const struct { const char *name; uint16_t floor, wall, rivet; } themes[4] = {
  {"CALIBRATION DECK", RGB(0x22, 0x2A, 0x38), RGB(0x4B, 0x5B, 0x73), RGB(0x1F, 0xA5, 0xB5)},
  {"CRYO FOUNDRY", RGB(0x21, 0x30, 0x3F), RGB(0x4C, 0x6B, 0x82), RGB(0x7C, 0xB8, 0xD8)},
  {"PULSE REACTOR", RGB(0x2A, 0x23, 0x40), RGB(0x5A, 0x4A, 0x80), RGB(0xC8, 0x3A, 0x70)},
  {"AETHER CORE", RGB(0x2E, 0x2A, 0x26), RGB(0x75, 0x64, 0x3C), RGB(0xD8, 0xA8, 0x40)},
};

static void set_palette(int sector, int dim) { // dim: 0 to 32 towards the void
  uint16_t floor = themes[sector].floor, wall = themes[sector].wall;
  const uint16_t c[COLOURS] = {
    [P_VOID] = ABYSS, [P_FADE1] = mix(ABYSS, floor, 14), [P_FADE2] = mix(ABYSS, floor, 8), [P_FADE3] = mix(ABYSS, floor, 4),
    [P_RIM] = mix(wall, ABYSS, 4), [P_FLOOR] = floor, [P_FLOOR2] = mix(floor, ABYSS, 3), [P_SEAM] = mix(floor, ABYSS, 12), [P_SHADE] = mix(floor, ABYSS, 16),
    [P_WALL] = wall, [P_TOP] = mix(wall, WHITE, 9), [P_LEFT] = mix(wall, WHITE, 5), [P_FACE] = mix(wall, ABYSS, 24), [P_FACE2] = mix(wall, ABYSS, 27),
    [P_RIVET] = themes[sector].rivet, [P_ICE] = RGB(0x3E, 0x8F, 0xA8), [P_ICE2] = RGB(0x3A, 0x86, 0x9E), [P_ICE_SEAM] = RGB(0x2A, 0x66, 0x7C),
    [P_GLINT] = RGB(0x9A, 0xE0, 0xF0), [P_BELT] = RGB(0x15, 0x1A, 0x26), [P_RAIL] = RGB(0x5A, 0x6E, 0x88), [P_PAD] = RGB(0x12, 0x3A, 0x2A),
  };
  for (int i = 0; i < COLOURS; i++) palette[i] = mix(c[i], ABYSS, dim);
}

static uint32_t hash(uint32_t n) {
  n = (n ^ n >> 15) * 0x2C1B3C6D;
  n = (n ^ n >> 12) * 0x297A2D39;
  return n ^ n >> 15;
}

static bool is_wall(int c, int r) { return tile_at(c, r) == '#'; }
static bool is_pit(int c, int r) { char t = tile_at(c, r); return t == '_' || t == 'x' || t == '-' || t == '|' || t == '+'; }

static uint8_t void_pixel(int c, int r, int x, int y) {
  if (is_wall(c, r - 1)) return y < 2 ? P_FACE2 : y < 4 ? P_FADE1 : y < 7 ? P_FADE2 : y < 10 ? P_FADE3 : P_VOID;
  if (!is_pit(c, r - 1)) return y < 1 ? P_RIM : y < 4 ? P_FADE1 : y < 6 ? P_FADE2 : y < 8 ? P_FADE3 : P_VOID;
  if ((x == 0 && !is_pit(c - 1, r) && !is_wall(c - 1, r)) || (x == 15 && !is_pit(c + 1, r) && !is_wall(c + 1, r)) ||
      (y == 15 && !is_pit(c, r + 1) && !is_wall(c, r + 1))) return P_RIM;
  return P_VOID;
}

static uint8_t tile_pixel(char t, int c, int r, int x, int y) {
  if (t == '#') {
    if (y > 10 && !is_wall(c, r + 1)) return y == 11 ? P_FACE2 : P_FACE;
    if (y == 0 && !is_wall(c, r - 1)) return P_TOP;
    if (x == 0 && !is_wall(c - 1, r)) return P_LEFT;
    if (x == 15 && !is_wall(c + 1, r)) return P_FACE2;
    uint32_t h = hash(c * 131 + r * 7919);
    return h % 11 == 0 && (x - 7) / 2 == 0 && x > 6 && y > 4 && y < 7 ? P_RIVET : P_WALL;
  }
  if (t == '-' || t == '|' || t == '+') {
    int over_y = abs(2 * y - 15), over_x = abs(2 * x - 15); // from the middle, doubled
    bool across = t != '|' && over_y < 10, along = t != '-' && over_x < 10;
    if (across || along) {
      bool edge = !(across && over_y < 8) && !(along && over_x < 8);
      return edge ? P_LEFT : (across && !along ? x : y) == 15 ? P_SEAM : P_FLOOR;
    }
    return void_pixel(c, r, x, y);
  }
  if (t == '_' || t == 'x') return void_pixel(c, r, x, y);
  if (strchr("<>^v", t)) {
    bool flat = t == '<' || t == '>';
    char before = flat ? tile_at(c, r - 1) : tile_at(c - 1, r), after = flat ? tile_at(c, r + 1) : tile_at(c + 1, r);
    int k = flat ? y : x;
    return (k < 2 && before != t) || (k > 13 && after != t) ? P_RAIL : P_BELT;
  }
  if (y < 2 && is_wall(c, r - 1)) return P_SHADE;
  if (t == 'I') {
    if (x == 15 || y == 15) return P_ICE_SEAM;
    return (x + y == 9 && x > 2 && x < 7) || (x + y == 21 && x > 7 && x < 14) ? P_GLINT : (c + r) % 2 ? P_ICE : P_ICE2;
  }
  if (x == 15 || y == 15) return P_SEAM;
  if (strchr("udlr", t)) return P_PAD;
  return (c + r) % 2 ? P_FLOOR : P_FLOOR2;
}

static void paint_rows(int from, int to) {
  for (int r = from; r < to; r++)
    for (int c = 0; c < level.cols; c++) {
      char t = tile_at(c, r);
      for (int y = 0; y < TILE; y++) {
        uint8_t *p = &world.picture[(wrap(r) * TILE + y) * level.cols * TILE + c * TILE];
        for (int x = 0; x < TILE; x++) p[x] = tile_pixel(t, c, r, x, y);
      }
    }
}

// ---- Starting levels ----

static float cam_x, cam_y;
static int trail_next, shake; // ms of shaking left
static float tip_left, flash;
static uint16_t flash_colour;

static void aim_camera(float share) {
  float x = sim.x + clamp(sim.vx * LEAD, -LEAD_MAX, LEAD_MAX) - LCD_W / 2;
  float y = sim.y + clamp(sim.vy * LEAD, -LEAD_MAX, LEAD_MAX) - (level.endless ? 150 : LCD_H / 2);
  cam_x += (clamp(x, 0, level.cols * TILE - LCD_W) - cam_x) * share;
  cam_y += ((level.endless ? fminf(y, ROOM_ROWS * TILE - LCD_H) : clamp(y, 0, level.rows * TILE - LCD_H)) - cam_y) * share;
}

static void add_room(void) {
  const char *title;
  int cols, rows, built = 1 - level.top / ROOM_ROWS, kinds = built / 2 + 3, rooms = count_rooms() - 1;
  int choice = built ? 1 + rnd(kinds < rooms ? kinds : rooms) : 0; // harder kinds join in as it goes on
  level.top -= ROOM_ROWS;
  int kept = 0; // forget what is far below
  for (int i = 0; i < level.things; i++)
    if (world.thing[i].r < level.top + level.rows) world.thing[kept++] = world.thing[i];
  level.things = kept;
  const char *map = find_map(find_level("room", choice, &title), &cols, &rows);
  read_map(map, level.top, rnd(2));
  paint_rows(level.top, level.top + ROOM_ROWS + (built > 0)); // the row below can now tell what is above it
}

static void reset_sim(void) {
  memset(&sim, 0, sizeof sim);
  sim.blue_up = true;
}

static void orb_to_start(void) {
  sim.x = middle(level.start_c), sim.y = middle(level.start_r);
  memset(world.spark, 0, sizeof world.spark);
  for (int i = 0; i < RINGS; i++) world.ring[i].age = 1;
  for (int i = 0; i < TRAIL; i++) world.trail[i].x = sim.x, world.trail[i].y = sim.y;
  cam_x = cam_y = 0;
  aim_camera(1);
}

static void restart(void) {
  const char *title;
  int cols, rows;
  reset_sim();
  level.things = 0;
  read_map(find_map(find_level("level", level.number, &title), &cols, &rows), 0, false);
  orb_to_start();
}

static void load_level(int number) {
  const char *title, *p = find_level("level", number, &title);
  memset(&level, 0, sizeof level);
  level.number = number;
  level.sector = number ? (number - 1) / PER_SECTOR : 0;
  level.name = title + 6;
  for (; !starts(p, "map"); p = next_line(p)) {
    if (starts(p, "gold")) p += 5, level.gold = lroundf(decimal(&p) * 100);
    if (starts(p, "tip")) level.tip = p + 4;
  }
  find_map(p, &level.cols, &level.rows);
  restart();
  paint_rows(0, level.rows);
  set_palette(level.sector, 0);
}

static void start_endless(void) {
  memset(&level, 0, sizeof level);
  level.endless = true;
  level.sector = 2;
  level.name = "ENDLESS GAUNTLET\n";
  level.tip = "OUTRUN THE VOID. CORES PUSH IT BACK\n";
  level.cols = 20;
  level.rows = MAX_TILES / 20;
  level.top = ROOM_ROWS;
  reset_sim();
  set_palette(level.sector, 0);
  add_room();
  add_room();
  level.room = 1;
  level.start_c = 9, level.start_r = 7;
  orb_to_start();
  sim.void_y = sim.y + 150;
}

// ---- Pictures: what moves ----

static int left_x, top_y; // the camera, in whole pixels
static float now_s;       // for animations that go on while the rules stand still

static void tint(int x, int y, uint16_t colour, int t) {
  if (x >= 0 && x < LCD_W && y >= 0 && y < LCD_H) fb[y][x] = mix(fb[y][x], colour, t);
}

static void frame_rect(int x, int y, int w, int h, uint16_t colour) {
  lcd_fill(x, y, w, 1, colour), lcd_fill(x, y + h - 1, w, 1, colour);
  lcd_fill(x, y, 1, h, colour), lcd_fill(x + w - 1, y, 1, h, colour);
}

static void disc(float cx, float cy, float r, uint16_t colour, int t) {
  for (int y = ceilf(cy - r); y <= cy + r; y++)
    for (int x = ceilf(cx - r); x <= cx + r; x++)
      if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) tint(x, y, colour, t);
}

static void glow(float cx, float cy, float r, uint16_t colour, int t) { // fades outwards
  float each = t / (r * r);
  for (int y = ceilf(cy - r); y <= cy + r; y++)
    for (int x = ceilf(cx - r); x <= cx + r; x++) {
      int k = t - ((x - cx) * (x - cx) + (y - cy) * (y - cy)) * each;
      if (k > 0) tint(x, y, colour, k);
    }
}

static void circle(float cx, float cy, float r, uint16_t colour, int t) {
  int x0 = lroundf(cx), y0 = lroundf(cy), x = lroundf(r), y = 0, error = 1 - x;
  for (; x >= y; y++) {
    const int p[8][2] = {{x, y}, {-y, x}, {-x, -y}, {y, -x}, {y, x}, {-x, y}, {-y, -x}, {x, -y}};
    for (int i = 0; i < (y && x != y ? 8 : 4); i++) tint(x0 + p[i][0], y0 + p[i][1], colour, t);
    error += error < 0 ? 2 * y + 3 : 2 * (y - --x) + 5;
  }
}

static void line(float x, float y, float x2, float y2, uint16_t colour, int t) {
  int n = fmaxf(fabsf(x2 - x), fabsf(y2 - y)) + 1;
  for (int i = 0; i <= n; i++) tint(lroundf(x + (x2 - x) * i / n), lroundf(y + (y2 - y) * i / n), colour, t);
}

// The level's picture over a grid that moves at half the camera's speed.
static void draw_ground(void) {
  uint16_t plain[LCD_W], lines[LCD_W];
  int px = left_x / 2 + (int)(now_s * 3), py = top_y / 2 + (int)(now_s * 2);
  for (int x = 0; x < LCD_W; x++) plain[x] = (x + px) & 31 ? ABYSS : GRID, lines[x] = GRID;
  int from = left_x < 0 ? -left_x : 0, width = level.cols * TILE, to = width - left_x < LCD_W ? width - left_x : LCD_W;
  for (int y = 0; y < LCD_H; y++) {
    int at = top_y + y, row = at >= 0 ? at / TILE : -((TILE - 1 - at) / TILE);
    uint16_t *behind = (y + py) & 31 ? plain : lines, *d = fb[y];
    uint32_t h = hash((uint32_t)(y + py) / 4);
    int star = h % 3 || (y + py) % 4 ? -1 : (int)((h >> 8) - px) & 511;
    uint16_t kept = 0;
    if (star >= 0 && star < LCD_W) kept = behind[star], behind[star] = RGB(60, 74, 100);
    if (!inside(0, row)) for (int x = 0; x < LCD_W; x++) d[x] = behind[x];
    else {
      const uint8_t *s = &world.picture[(wrap(row) * TILE + (at & (TILE - 1))) * width + left_x];
      for (int x = 0; x < from; x++) d[x] = behind[x];
      for (int x = from; x < to; x++) d[x] = s[x] ? palette[s[x]] : behind[x];
      for (int x = to; x < LCD_W; x++) d[x] = behind[x];
    }
    if (star >= 0 && star < LCD_W) behind[star] = kept;
  }
}

static void draw_block(int x, int y, uint16_t colour, bool up, bool open_below) {
  if (up) {
    lcd_fill(x, y, TILE, TILE, colour);
    if (open_below) lcd_fill(x, y + 11, TILE, 5, mix(colour, ABYSS, 20));
    lcd_fill(x, y, TILE, 1, mix(colour, WHITE, 12));
  } else {
    frame_rect(x + 1, y + 1, 14, 14, colour);
    frame_rect(x + 4, y + 4, 8, 8, mix(colour, ABYSS, 16));
  }
}

static void chevron(int x, int y, char way, uint16_t colour) { // pointing at x, y; 7 px wide, 2 px thick
  for (int i = -3; i <= 3; i++)
    for (int k = 0; k < 2; k++) {
      int back = abs(i) + k;
      if (way == '<' || way == '>') lcd_pixel(x + (way == '>' ? -back : back), y + i, colour);
      else lcd_pixel(x + i, y + (way == 'v' ? -back : back), colour);
    }
}

static void draw_glass(int x, int y, int age) {
  bool breaking = age > 0;
  if (age > GLASS_TIME * STEPS) { // broken; an outline shows where it comes back
    if (age > (GLASS_TIME + GLASS_BACK - 0.5f) * STEPS) frame_rect(x + 1, y + 1, 14, 14, DIM);
    return;
  }
  if (breaking) x += age / 4 % 3 - 1;
  for (int j = 1; j < 15; j++)
    for (int i = 1; i < 15; i++) tint(x + i, y + j, breaking ? RED : RGB(0x8C, 0xC8, 0xD8), breaking ? 10 : 15);
  frame_rect(x, y, 16, 16, breaking ? RED : RGB(0xC8, 0xF0, 0xFA));
  if (breaking) {
    line(x + 2, y + 3, x + 12, y + 12, WHITE, 28);
    line(x + 12, y + 2, x + 4, y + 13, WHITE, 28);
    if (age > GLASS_TIME * STEPS / 2) line(x + 2, y + 9, x + 13, y + 7, WHITE, 28);
  } else line(x + 3, y + 6, x + 6, y + 3, WHITE, 26);
}

static void draw_core(int x, int y) {
  glow(x, y, 11, GOLD, 9);
  lcd_fill(x - 3, y + 6, 7, 2, mix(ABYSS, palette[P_FLOOR], 8));
  for (int j = -5; j <= 5; j++)
    for (int i = abs(j) - 5; i <= 5 - abs(j); i++)
      lcd_pixel(x + i, y + j, j < 0 ? (i < 0 ? RGB(0xFF, 0xF0, 0xB8) : GOLD) : i < 0 ? RGB(0xF0, 0xB0, 0x30) : RGB(0xC0, 0x7F, 0x10));
}

// Arcs that turn: the way out (violet) and the warps (cyan).
static void draw_vortex(float cx, float cy, float r, uint16_t a, uint16_t b) {
  glow(cx, cy, r * 1.8f, a, 12);
  for (int y = ceilf(cy - r); y <= cy + r; y++)
    for (int x = ceilf(cx - r); x <= cx + r; x++) {
      float dx = x - cx, dy = y - cy, d = sqrtf(dx * dx + dy * dy) / r;
      if (d > 1) continue;
      uint16_t colour = RGB(0x1B, 0x0B, 0x33);
      if (d < 0.2f) colour = WHITE;
      else if (d > 0.78f || (d > 0.36f && d < 0.58f)) {
        float turn = atan2f(dy, dx) / 6.2831853f + (d > 0.7f ? now_s * 0.6f : -now_s * 0.9f);
        turn -= floorf(turn);
        if (turn < 0.42f) colour = a;
        else if (turn > 0.5f && turn < 0.92f) colour = b;
      }
      lcd_pixel(x, y, colour);
    }
}

static void draw_tiles(void) {
  for (int r = floor_div(top_y); r * TILE < top_y + LCD_H; r++)
    for (int c = floor_div(left_x); c * TILE < left_x + LCD_W; c++) {
      if (!inside(c, r)) continue;
      int x = c * TILE - left_x, y = r * TILE - top_y;
      char t = tile_at(c, r);
      int roll = (int)(now_s * 24) & 7;
      switch (t) {
        case '<': case '>':
          for (int k = 0; k < 2; k++) chevron(x + (t == '>' ? k * 8 + roll : 15 - k * 8 - roll), y + 7, t, k == (c & 1) ? GOLD : RGB(0xA0, 0x78, 0x20));
          break;
        case '^': case 'v':
          for (int k = 0; k < 2; k++) chevron(x + 7, y + (t == 'v' ? k * 8 + roll : 15 - k * 8 - roll), t, k == (r & 1) ? GOLD : RGB(0xA0, 0x78, 0x20));
          break;
        case 'u': case 'd': case 'l': case 'r': {
          bool bright = (int)(now_s * 6) & 1;
          char way = t == 'u' ? '^' : t == 'd' ? 'v' : t == 'l' ? '<' : '>';
          int ux = t == 'r' ? 1 : t == 'l' ? -1 : 0, uy = t == 'd' ? 1 : t == 'u' ? -1 : 0;
          chevron(x + 7 - ux, y + 7 - uy, way, bright ? LIME : mix(LIME, ABYSS, 10));
          chevron(x + 7 + 5 * ux, y + 7 + 5 * uy, way, bright ? mix(LIME, ABYSS, 10) : LIME);
          break;
        }
        case 'x': draw_glass(x, y, sim.glass[tile_index(c, r)]); break;
        case 'B': draw_block(x, y, BLUE, sim.blue_up, tile_at(c, r + 1) != 'B'); break;
        case 'R': draw_block(x, y, ORANGE, sim.orange_up, tile_at(c, r + 1) != 'R'); break;
        case 'Q': draw_block(x, y, LIME, !sim.unlocked, tile_at(c, r + 1) != 'Q'); break;
        case '1': case '2': {
          uint16_t colour = t == '2' ? LIME : sim.swapped ? ORANGE : BLUE;
          frame_rect(x + 1, y + 1, 13, 13, mix(colour, ABYSS, 10));
          lcd_fill(x + 4, y + 4, 7, 7, colour);
          break;
        }
        case 'C': draw_core(x + 8, y + 7 + (int)(sinf(now_s * 3 + c) * 1.4f)); break;
        case 'O':
          disc(x + 10, y + 11, 8, ABYSS, 16);
          disc(x + 8, y + 8, 8, GOLD, 32);
          disc(x + 8, y + 8, 5, RGB(0x2A, 0x1C, 0x06), 32);
          disc(x + 8, y + 8, 3, RGB(0xFF, 0xE8, 0xA0), 32);
          break;
        case 'G': draw_vortex(x + 8, y + 8, 11, VIOLET, CYAN); break;
      }
    }
}

static void draw_low_things(void) { // that the orb rolls over
  for (int i = 0; i < level.things; i++) {
    const thing_t *t = &world.thing[i];
    float x = middle(t->c) - left_x, y = middle(t->r) - top_y, x2 = middle(t->c2) - left_x, y2 = middle(t->r2) - top_y;
    if (fmaxf(y, y2) < -100 || fminf(y, y2) > LCD_H + 100) continue;
    if (t->kind == WARP) {
      draw_vortex(x, y, 8, CYAN, WHITE);
      draw_vortex(x2, y2, 8, CYAN, WHITE);
    } else if (t->kind == WELL) {
      uint16_t colour = t->b > 0 ? VIOLET : ORANGE;
      for (int k = 0; k < 3; k++) { // rings drift the way it pulls
        float f = (k + (t->b > 0 ? 1 : 0)) / 3.0f - (t->b > 0 ? 1 : -1) * fmodf(now_s * 0.5f, 1) / 3;
        circle(x, y, f * t->a, colour, 20 - 14 * f);
      }
      disc(x, y, 5, colour, 32);
      disc(x, y, 3, ABYSS, 32);
    } else if (t->kind == SAW) {
      bool flat = t->r == t->r2;
      lcd_fill(fminf(x, x2), fminf(y, y2), flat ? fabsf(x2 - x) + 1 : 2, flat ? 2 : fabsf(y2 - y) + 1, RGB(0x80, 0x24, 0x44));
      disc(x, y, 3, RGB(0x98, 0x30, 0x54), 32);
      disc(x2, y2, 3, RGB(0x98, 0x30, 0x54), 32);
    }
  }
}

static void draw_high_things(void) {
  for (int i = 0; i < level.things; i++) {
    const thing_t *t = &world.thing[i];
    if (t->kind == SAW) {
      float x, y;
      saw_at(t, &x, &y);
      x -= left_x, y -= top_y;
      disc(x + 2, y + 3, 8, ABYSS, 14);
      for (int k = 0; k < 10; k++) { // teeth
        float a = now_s * 7 + k * 0.6283f;
        line(x + 6 * cosf(a), y + 6 * sinf(a), x + 9.5f * cosf(a + 0.25f), y + 9.5f * sinf(a + 0.25f), RED, 32);
      }
      disc(x, y, 7.3f, RED, 32);
      disc(x, y, 4.5f, RGB(0x50, 0x08, 0x20), 32);
      disc(x, y, 2, RGB(0xFF, 0xD0, 0xDC), 32);
    } else if (t->kind == LASER) {
      bool upright = t->c == t->c2;
      int state = laser_state(t);
      int x = middle(t->c < t->c2 ? t->c : t->c2) - left_x, y = middle(t->r < t->r2 ? t->r : t->r2) - top_y;
      int w = abs(t->c2 - t->c) * TILE, h = abs(t->r2 - t->r) * TILE;
      if (upright) y -= 8, h += 16; else x -= 8, w += 16;
      for (int end = 0; end < 2; end++) {
        int ex = x + end * w, ey = y + end * h;
        lcd_fill(ex - 3, ey - 3, 7, 7, RGB(0x50, 0x10, 0x28));
        frame_rect(ex - 3, ey - 3, 7, 7, RED);
      }
      if (!state || (state == 1 && (int)(now_s * 20) & 1)) continue;
      for (int k = -2; k <= 2; k++)
        for (int j = 0; j < (upright ? h : w); j++) {
          if (state == 1 && (k || j & 2)) continue;
          tint(upright ? x + k : x + j, upright ? y + j : y + k, k ? RED : RGB(0xFF, 0xC0, 0xD0), k == 0 ? 32 : abs(k) == 1 ? 26 : 10);
        }
    }
  }
}

static float tilt_x, tilt_y; // -1 to 1, as the rules get it

static void draw_ball(float cx, float cy, float r, bool blue) {
  uint16_t core = blue ? RGB(0x1A, 0x5C, 0xE0) : CYAN, light = blue ? RGB(0x60, 0x98, 0xFF) : RGB(0x73, 0xF7, 0xFF);
  uint16_t shade = mix(core, ABYSS, 11), rim = mix(core, ABYSS, 24);
  float hx = cx + (tilt_x * 0.3f - 0.22f) * r, hy = cy + (tilt_y * 0.3f - 0.3f) * r;
  for (int y = ceilf(cy - r); y <= cy + r; y++)
    for (int x = ceilf(cx - r); x <= cx + r; x++) {
      float d = (x - cx) * (x - cx) + (y - cy) * (y - cy), h = (x - hx) * (x - hx) + (y - hy) * (y - hy);
      if (d > r * r) continue;
      lcd_pixel(x, y, d > (r - 1) * (r - 1) ? rim : h < r * r * 0.07f ? WHITE : h < r * r * 0.4f ? light : (x - cx) + 2 * (y - cy) > r ? shade : core);
    }
}

static void draw_orb(void) {
  float x = sim.x - left_x, y = sim.y - top_y, r = R + 0.7f;
  if (sim.fate == BURST) return;
  if (sim.fate == WON) { // swirls into the portal, stretched
    float f = clamp(sim.since / (WIN_TIME * 0.6f), 0, 1), turn = f * 9;
    for (int k = 0; k < 6; k++) disc(sim.event_x - left_x + cosf(turn - k * 0.3f) * 9 * (1 - f), sim.event_y - top_y + sinf(turn - k * 0.3f) * 9 * (1 - f), r * (1 - f) * (1 - k * 0.12f), k ? CYAN : WHITE, 32 - k * 5);
    return;
  }
  for (int i = 0; i < TRAIL; i++) {
    int k = (trail_next + i) % TRAIL; // oldest first
    float d = hypotf(world.trail[k].x - sim.x, world.trail[k].y - sim.y);
    if (d > 3 && d < 130) disc(world.trail[k].x - left_x, world.trail[k].y - top_y, 1.5f + 3.5f * i / TRAIL, RGB(0, 0xC0, 0xD0), 4 + 14 * i / TRAIL);
  }
  if (sim.fate == FALLING) {
    draw_ball(x, y + 8 * sim.since, r * (1 - 0.75f * sim.since / FALL_TIME), false);
    return;
  }
  float up = sim.hop > 0 ? sinf(3.14159f * (1 - sim.hop / HOP_TIME)) : 0; // 0 to 1
  float sx = x + 2 + 2 * up, sy = y + 3 + 7 * up, sr = r * (1 - 0.3f * up);
  for (int j = ceilf(sy - sr); j <= sy + sr; j++) // an oval on the floor
    for (int i = ceilf(sx - sr); i <= sx + sr; i++)
      if ((i - sx) * (i - sx) + (j - sy) * (j - sy) * 1.5f <= sr * sr) tint(i, j, ABYSS, 20 - 9 * up);
  if (sim.on_edge) y += sinf(now_s * 40) * 0.7f;
  glow(x, y, 15, CYAN, 9);
  draw_ball(x, y - 5 * up, r * (1 + 0.35f * up), sim.braking);
  if (sim.braking) circle(x, y, 9 + fmodf(now_s * 8, 3), BLUE, 20);
}

static void draw_effects(void) {
  for (int i = 0; i < SPARKS; i++) {
    const spark_t *s = &world.spark[i];
    if (s->left > 0) line(s->x - left_x, s->y - top_y, s->x - left_x - s->vx * 0.04f, s->y - top_y - s->vy * 0.04f, s->colour, clamp(s->left * 90, 4, 32));
  }
  for (int i = 0; i < RINGS; i++) {
    const ring_t *g = &world.ring[i];
    if (g->age < 0.4f)
      for (int k = 0; k < 2; k++) circle(g->x - left_x, g->y - top_y, 6 + g->age * 70 - k * 4, g->colour, 30 * (1 - g->age / 0.4f) / (k + 1));
  }
}

static void draw_void(void) {
  for (int x = 0; x < LCD_W; x++) {
    int y = sim.void_y - top_y + sinf(x * 0.05f + now_s * 3) * 3 + sinf(x * 0.13f - now_s * 2) * 2;
    for (int k = 20; k > 0; k--) tint(x, y - k, RED, (20 - k) / 2);
    for (int k = y < 0 ? 0 : y; k < LCD_H; k++) fb[k][x] = k < y + 2 ? RGB(0xFF, 0x60, 0x90) : k < y + 7 ? RGB(0x40, 0x0C, 0x20) : RGB(0x10, 0x06, 0x0C);
  }
}

static void draw_scene(void) {
  int jolt = shake > 0 ? 1 + (shake > 50) : 0;
  left_x = lroundf(cam_x) + (jolt ? rnd(2 * jolt + 1) - jolt : 0);
  top_y = lroundf(cam_y) + (jolt ? rnd(2 * jolt + 1) - jolt : 0);
  draw_ground();
  draw_low_things();
  draw_tiles();
  bool flying = sim.hop > 0;
  if (flying) draw_high_things();
  draw_orb();
  if (!flying) draw_high_things();
  draw_effects();
  if (level.endless) draw_void();
}

// ---- Words ----

static int text_width(const char *s, int size) { return 6 * size * (int)strlen(s) - size; }

static void text(int x, int y, int size, uint16_t colour, const char *s) { // 6 px per character, 9 px high
  for (; *s; s++, x += 6 * size)
    for (int i = 0; i < (int)(sizeof glyphs / sizeof *glyphs); i++) {
      if (glyphs[i].c != *s) continue;
      int inset = (5 - glyphs[i].width) / 2;
      for (int pass = 0; pass < 2; pass++) // the shadow first
        for (int r = 0; r < 9; r++)
          for (int c = 0; c < glyphs[i].width; c++)
            if (glyphs[i].rows[r] & 16 >> c) lcd_fill(x + (c + inset) * size + !pass, y + r * size + !pass, size, size, pass ? colour : ABYSS);
      break;
    }
}
static void centred(int x, int y, int size, uint16_t colour, const char *s) { text(x - text_width(s, size) / 2, y, size, colour, s); }

static void time_text(char out[16], int t) {
  if (t > 599999) t = 599999;
  snprintf(out, 16, "%02d:%02d.%02d", t / 6000, t / 100 % 60, t % 100);
}

static void key_box(int i, int y, int w, int h, const char *s) { // right above button i
  int x = 36 + i * 62, size = !s[1] && h > 15 ? 2 : 1; // big arrows where they fit
  lcd_fill(x - w / 2, y, w, h, RGB(0x2A, 0x34, 0x46));
  frame_rect(x - w / 2, y, w, h, RGB(0x56, 0x66, 0x80));
  centred(x, y + (h - 9 * size) / 2, size, WHITE, s);
}

// What the five buttons do. ^ _ < > are arrows; a null means nothing.
static void key_labels(const char *menu, const char *up, const char *down, const char *left, const char *right) {
  const char *const labels[5] = {menu, up, down, left, right};
  lcd_fill(0, 219, LCD_W, 21, ABYSS);
  for (int i = 0; i < 5; i++) if (labels[i]) key_box(i, 221, 58, 17, labels[i]);
}

static void button(int x, int y, int w, int h, bool on, uint16_t colour, const char *s) {
  lcd_fill(x, y, w, h, on ? TEAL : PANEL);
  frame_rect(x, y, w, h, on ? CYAN : DIM);
  centred(x + w / 2, y + (h - 9) / 2, 1, colour, s);
}

static void star(float cx, float cy, float r, uint16_t colour) {
  for (int y = ceilf(cy - r); y <= cy + r; y++)
    for (int x = ceilf(cx - r); x <= cx + r; x++) {
      float a = atan2f(x - cx, cy - y), d = hypotf(x - cx, y - cy);
      a = fabsf(remainderf(a, 1.2566371f)); // 0 at a tip, 36 degrees between two
      float px = d * cosf(a), py = d * sinf(a), inner = 0.45f * r, ix = inner * 0.809f, iy = inner * 0.588f;
      if ((px - r) * iy - py * (ix - r) <= 0.3f * r) lcd_pixel(x, y, colour); // inside the edge from tip to notch
    }
}

static void shade_box(int x, int y, int w, int h) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) fb[j][i] = mix(fb[j][i], ABYSS, 23);
}

static int best_rooms;
static bool dpad, no_imu;

static const char *const *play_keys(void) { // what the buttons do while playing
  static const char *const keys[2][5] = {{"PAUSE", "HOP", 0, 0, "BRAKE"}, {"HOP", "^", "_", "<", ">"}};
  return keys[dpad || no_imu];
}

static void draw_hud(void) {
  char s[32];
  shade_box(6, 5, 84, 23);
  time_text(s, sim.ticks * 100 / STEPS);
  text(10, 7, 1, WHITE, s);
  if (level.endless) {
    snprintf(s, sizeof s, "ROOM %d", level.room);
    text(10, 18, 1, CYAN, s);
  } else {
    memcpy(s, "GOLD ", 5);
    time_text(s + 5, level.gold);
    text(10, 18, 1, sim.ticks * 100 / STEPS > level.gold ? GREY : GOLD, s);
  }
  shade_box(262, 5, 52, 23);
  if (level.endless) {
    snprintf(s, sizeof s, "BEST %d", best_rooms);
    text(310 - text_width(s, 1), 7, 1, GOLD, s);
  } else
    for (int i = 0; i < 3; i++)
      for (int y = -5; y <= 5; y++)
        for (int x = abs(y) - 5; x <= 5 - abs(y); x++)
          if (i < sim.cores || abs(x) + abs(y) == 5) lcd_pixel(272 + i * 16 + x, 12 + y, i < sim.cores ? GOLD : DIM);
  int ready = 42 * (1 - sim.cool / HOP_COOL);
  lcd_fill(267, 21, 42, 3, DIM);
  lcd_fill(267, 21, ready, 3, ready < 42 ? CYAN : LIME);
  if (tip_left > 0 && level.tip) {
    char tip[48];
    copy_line(tip, sizeof tip, level.tip);
    int w = text_width(tip, 1) + 20;
    lcd_fill((LCD_W - w) / 2, 203, w, 15, PANEL);
    frame_rect((LCD_W - w) / 2, 203, w, 15, DIM);
    centred(LCD_W / 2, 206, 1, WHITE, tip);
  }
  for (int i = 0; i < 5; i++) if (play_keys()[i]) key_box(i, 225, 38, 13, play_keys()[i]); // small: the level goes on below
}

// ---- Effects of what the rules report ----

static void sparks(float x, float y, int count, float speed, uint16_t a, uint16_t b) {
  for (int i = 0; i < SPARKS && count; i++) {
    if (world.spark[i].left > 0) continue;
    float turn = rnd(628) / 100.0f, v = speed * (40 + rnd(60)) / 100;
    world.spark[i] = (spark_t){x, y, v * cosf(turn), v * sinf(turn), 0.2f + rnd(20) / 100.0f, count % 2 ? a : b};
    count--;
  }
}

static void add_ring(float x, float y, uint16_t colour) {
  int oldest = 0;
  for (int i = 1; i < RINGS; i++)
    if (world.ring[i].age > world.ring[oldest].age) oldest = i;
  world.ring[oldest] = (ring_t){x, y, 0, colour};
}

static void light_up(uint16_t colour) { flash = 1, flash_colour = colour; }

static void show_events(void) {
  int e = sim.events;
  float x = sim.event_x, y = sim.event_y;
  sim.events = 0;
  if (e & HIT && sim.hit > 130) {
    sparks(x, y, 5, 90, WHITE, palette[P_TOP]);
    if (sim.hit > 200) shake = 80;
  }
  if (e & BUMPED) sparks(x, y, 10, 150, GOLD, WHITE), shake = 80, light_up(GOLD);
  if (e & CORE) sparks(x, y, 10, 90, GOLD, WHITE), add_ring(x, y, GOLD), light_up(GOLD);
  if (e & PLATE) add_ring(x, y, LIME), light_up(sim.swapped ? ORANGE : LIME);
  if (e & BOOSTED) sparks(x, y, 5, 80, LIME, WHITE), light_up(LIME);
  if (e & WARPED) add_ring(x, y, CYAN), sparks(x, y, 10, 110, CYAN, WHITE), light_up(CYAN);
  if (e & LANDED) add_ring(x, y, CYAN);
  if (e & CRACKED) sparks(x, y, 3, 40, WHITE, WHITE);
  if (e & EDGE && rnd(6) == 0) sparks(x, y, 1, 30, GREY, GREY);
  if (e & DIED) sparks(x, y, 20, 170, RED, WHITE), add_ring(x, y, RED), shake = 80, light_up(RED);
  if (e & ESCAPED) sparks(x, y, 20, 170, CYAN, VIOLET), add_ring(x, y, VIOLET), light_up(VIOLET);
}

static void show_leds(float dt) {
  led_rgb_t leds[LED_COUNT];
  flash = fmaxf(0, flash - 2.5f * dt);
  int base = clamp(hypotf(sim.vx, sim.vy) / 30, 1, 9), f = flash * 40;
  for (int i = 0; i < LED_COUNT; i++)
    leds[i] = (led_rgb_t){(flash_colour >> 11) * f / 31, base * (1 - flash) + (flash_colour >> 5 & 63) * f / 63, base * (1 - flash) + (flash_colour & 31) * f / 31};
  badge_leds(leds);
}

// ---- Input: tilt and buttons become what the rules take ----

static float angle_x, angle_y, neutral_x, neutral_y; // degrees; what the badge is held at, and what counts as level
static bool auto_zero;
static uint32_t last_ms;
static int owed, menu_held; // thousandths of a step; ms
static bool menu_used;
static struct { uint8_t pressed; float dt; int steps; bool brake, hop, pause; } in;

static void read_tilt(void) {
  float right, down;
  no_imu = !badge_tilt(&right, &down);
  if (no_imu) return;
  angle_x += (asinf(clamp(right, -1, 1)) * 57.29578f - angle_x) * 0.5f;
  angle_y += (asinf(clamp(down, -1, 1)) * 57.29578f - angle_y) * 0.5f;
}

static void set_neutral(void) { neutral_x = angle_x, neutral_y = angle_y; }

// Shows the frame and reads everything for the next one.
static void frame(void) {
  in.pressed = badge_frame();
  uint8_t held = badge_buttons();
  uint32_t ms = badge_ms(), took = ms - last_ms;
  last_ms = ms;
  if (took > 100) took = 100; // the game was suspended, or a level was loaded
  in.dt = took / 1000.0f;
  now_s = fmodf(now_s + in.dt, 1000);
  owed += took * STEPS;
  in.steps = owed / 1000;
  owed %= 1000;
  read_tilt();
  float x = angle_x - neutral_x, y = angle_y - neutral_y, m = sqrtf(x * x + y * y);
  float f = m > DEAD_ZONE ? clamp((m - DEAD_ZONE) / (FULL_TILT - DEAD_ZONE), 0, 1) / m : 0;
  if (dpad || no_imu) {
    tilt_x = (!!(held & BTN_RIGHT) - !!(held & BTN_LEFT)) * DPAD_TILT;
    tilt_y = (!!(held & BTN_DOWN) - !!(held & BTN_UP)) * DPAD_TILT;
    in.brake = (held & (BTN_LEFT | BTN_RIGHT)) == (BTN_LEFT | BTN_RIGHT) || (held & (BTN_UP | BTN_DOWN)) == (BTN_UP | BTN_DOWN);
    in.hop = in.pressed & BTN_MENU;
    menu_held = held & BTN_MENU ? menu_held + (int)took : 0;
    in.pause = menu_held >= 500 && !menu_used;
    menu_used = menu_held >= 500;
  } else {
    tilt_x = x * f, tilt_y = y * f;
    in.brake = held & BTN_RIGHT;
    in.hop = in.pressed & BTN_UP;
    in.pause = in.pressed & BTN_MENU;
  }
}

// ---- Saving ----

enum { CLEARED = 1, ALL_CORES = 2, GOLD_TIME = 4 };
static int records[LEVELS + 1]; // best time in 1/100 s * 8 + stars

static int best_time(int n) { return records[n] / 8; }
static int star_count(int n) { return __builtin_popcount(records[n] & 7); }
static bool is_open(int n) { return n == 1 || records[n - 1]; }

static void load_saved(void) {
  for (int n = 1; n <= LEVELS; n++) records[n] = save_load(SAVE_ORB + n - 1);
  best_rooms = save_load(SAVE_ORB_ROOMS);
  int s = save_load(SAVE_ORB_SETTINGS); // 1 << 18 marks it as written
  auto_zero = !s || s >> 16 & 1;
  dpad = s >> 17 & 1;
  neutral_x = s ? (s & 255) - 100 : 0;
  neutral_y = s ? (s >> 8 & 255) - 100 : 0;
}
static void save_settings(void) {
  save_store(SAVE_ORB_SETTINGS, 1 << 18 | dpad << 17 | auto_zero << 16 | (int)(lroundf(neutral_y) + 100) << 8 | (int)(lroundf(neutral_x) + 100));
}

static int finish_level(int n, int time, int cores) { // keeps the best of each; returns the stars of this run
  int stars = CLEARED | (cores == 3 ? ALL_CORES : 0) | (time <= level.gold ? GOLD_TIME : 0), best = best_time(n);
  records[n] = (best && best < time ? best : time) * 8 + ((records[n] & 7) | stars);
  save_store(SAVE_ORB + n - 1, records[n]);
  return stars;
}

// ---- Screens ----

static void darken(int x, int y, int w, int h, int t) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) fb[j][i] = mix(fb[j][i], ABYSS, t);
}

// One second without moving. False if the player gave up with LEFT.
static bool hold_steady(int cx, int y) {
  float done = 0;
  while (done < 1) {
    float x0 = angle_x, y0 = angle_y;
    lcd_fill(cx - 80, y, 160, 20, PANEL);
    centred(cx, y, 1, LIME, "HOLD STEADY");
    lcd_fill(cx - 60, y + 13, 120, 4, DIM);
    lcd_fill(cx - 60, y + 13, 120 * done, 4, LIME);
    frame();
    if (in.pressed & BTN_LEFT) return false;
    done = hypotf(angle_x - x0, angle_y - y0) < 1.5f ? done + in.dt : 0;
  }
  set_neutral();
  return true;
}

typedef enum { RESUME, RESTART, NEXT, LEAVE, QUIT } choice_t; // LEAVE: to the map or title, QUIT: to the badge's menu

static choice_t pause_menu(void) {
  static const char *const items[] = {"RESUME", "RESTART", "RECALIBRATE TILT", "EXIT TO MAP", "EXIT GAME"};
  darken(0, 0, LCD_W, LCD_H, 18);
  key_labels("RESUME", "^", "_", "RESTART", "SELECT");
  for (int at = 0;;) {
    lcd_fill(70, 34, 180, 164, PANEL);
    frame_rect(70, 34, 180, 164, GREY);
    centred(LCD_W / 2, 42, 2, WHITE, "PAUSED");
    for (int i = 0; i < 5; i++) {
      button(82, 70 + i * 25, 156, 22, i == at, WHITE, "");
      text(92, 77 + i * 25, 1, i == at ? WHITE : GREY, i == 3 && level.endless ? "EXIT TO TITLE" : items[i]);
    }
    frame();
    if (in.pressed & BTN_UP) at = (at + 4) % 5;
    if (in.pressed & BTN_DOWN) at = (at + 1) % 5;
    if (in.pressed & BTN_LEFT) return RESTART;
    if (in.pressed & BTN_MENU) return RESUME;
    if (!(in.pressed & BTN_RIGHT)) continue;
    if (at == 2) {
      if (!hold_steady(LCD_W / 2, 121)) continue;
      save_settings();
    }
    return at == 1 ? RESTART : at == 3 ? LEAVE : at == 4 ? QUIT : RESUME;
  }
}

// Name and times for a second, then the way the badge is held becomes level.
static void splash(void) {
  char name[24], s[32];
  copy_line(name, sizeof name, level.name);
  draw_scene();
  darken(0, 0, LCD_W, LCD_H, 20);
  lcd_fill(0, 62, LCD_W, 103, PANEL);
  lcd_fill(0, 62, LCD_W, 1, CYAN), lcd_fill(0, 164, LCD_W, 1, CYAN);
  if (level.endless) snprintf(s, sizeof s, "BEST: ROOM %d", best_rooms);
  else snprintf(s, sizeof s, "SECTOR %d - LEVEL %d", level.sector + 1, (level.number - 1) % PER_SECTOR + 1);
  centred(LCD_W / 2, 70, 1, GREY, s);
  centred(LCD_W / 2, 85, text_width(name, 3) < 310 ? 3 : 2, WHITE, name);
  if (!level.endless) {
    memcpy(s, "GOLD ", 5), time_text(s + 5, level.gold);
    centred(best_time(level.number) ? 110 : 160, 118, 1, GOLD, s);
    memcpy(s, "BEST ", 5), time_text(s + 5, best_time(level.number));
    if (best_time(level.number)) centred(210, 118, 1, CYAN, s);
  }
  centred(LCD_W / 2, 135, 1, WHITE, auto_zero ? "HOLD COMFORTABLY" : "GET READY");
  centred(LCD_W / 2, 174, 1, GREY, "PRESS ANY KEY TO START NOW");
  const char *const *keys = play_keys();
  key_labels(keys[0], keys[1], keys[2], keys[3], keys[4]);
  frame(); // loading took its time
  for (float t = 0; t < 1.2f;) {
    lcd_fill(100, 149, 120, 4, DIM);
    lcd_fill(100, 149, 120 * t / 1.2f, 4, CYAN);
    frame();
    t += in.dt;
    if (in.pressed) break;
  }
  if (auto_zero) set_neutral();
}

// Runs the rules for one frame and moves everything that follows from them.
static void advance(float ax, float ay, bool brake, bool hop, int steps, float dt) {
  static float trail_wait;
  for (int i = 0; i < steps; i++) {
    step(ax, ay, brake, hop && !i);
    if (sim.events) show_events();
  }
  if (hop && !steps) sim.want = HOP_EARLY;
  for (trail_wait += dt; trail_wait > 0.03f; trail_wait -= 0.03f) {
    world.trail[trail_next].x = sim.x, world.trail[trail_next].y = sim.y;
    trail_next = (trail_next + 1) % TRAIL;
  }
  for (int i = 0; i < SPARKS; i++) world.spark[i].x += world.spark[i].vx * dt, world.spark[i].y += world.spark[i].vy * dt, world.spark[i].left -= dt;
  for (int i = 0; i < RINGS; i++) world.ring[i].age += dt;
  shake -= dt * 1000;
  tip_left -= dt;
  aim_camera(fminf(1, 6 * dt));
  if (level.endless && level.top * TILE > cam_y - 2 * TILE) add_room();
}

static void count_rooms_passed(void) {
  int reached = 1 + (ROOM_ROWS - 1 - floor_div(sim.y)) / ROOM_ROWS;
  if (reached > level.room) level.room = reached;
}

static choice_t result_screen(int time, int stars, int before) {
  static const char *const names[] = {"CLEAR", "CORES", "GOLD"};
  char s[40], name[24];
  copy_line(name, sizeof name, level.name);
  darken(0, 0, LCD_W, LCD_H, 20);
  key_labels("MAP", 0, 0, "RETRY", level.number == LEVELS ? "MAP" : "NEXT");
  for (float t = 0;; t += in.dt) {
    float tally = clamp(t / 0.6f, 0, 1);
    lcd_fill(40, 24, 240, 168, PANEL);
    frame_rect(40, 24, 240, 168, GREY);
    snprintf(s, sizeof s, "%d-%d %s", level.sector + 1, (level.number - 1) % PER_SECTOR + 1, name);
    centred(LCD_W / 2, 34, 1, GREY, s);
    centred(LCD_W / 2, 47, 2, CYAN, level.number == LEVELS ? "CORE ESCAPED" : "LEVEL CLEAR");
    for (int i = 0; i < 3; i++) {
      float age = t - 0.3f - i * 0.25f;
      bool on = stars >> i & 1 && age > 0;
      star(120 + i * 40, 86, on && age < 0.15f ? 20 - 40 * age : 14, on ? GOLD : DIM);
      centred(120 + i * 40, 104, 1, GREY, names[i]);
    }
    text(58, 120, 1, GREY, "CLEAR TIME"), text(58, 133, 1, GREY, "GOLD TIME"), text(58, 146, 1, GREY, "ENERGY CORES");
    time_text(s, time * tally), text(262 - text_width(s, 1), 120, 1, WHITE, s);
    time_text(s, level.gold), text(262 - text_width(s, 1), 133, 1, GOLD, s);
    snprintf(s, sizeof s, "%d/3", (int)(sim.cores * tally)), text(262 - text_width(s, 1), 146, 1, GOLD, s);
    if (tally == 1) {
      int won = before - time;
      bool record = !before || won > 0;
      if (!before) snprintf(s, sizeof s, "FIRST RECORD");
      else if (record) snprintf(s, sizeof s, "NEW RECORD! -%d.%02dS", won / 100, won % 100);
      else memcpy(s, "BEST ", 5), time_text(s + 5, before);
      lcd_fill(56, 161, 208, 17, record ? RGB(0x14, 0x38, 0x28) : PANEL);
      frame_rect(56, 161, 208, 17, record ? LIME : DIM);
      centred(LCD_W / 2, 165, 1, record ? LIME : GREY, s);
    }
    show_leds(in.dt);
    frame();
    if (in.pressed & BTN_RIGHT) return level.number == LEVELS ? LEAVE : NEXT;
    if (in.pressed & BTN_LEFT) return RESTART;
    if (in.pressed & BTN_MENU) return LEAVE;
  }
}

static choice_t gauntlet_over(int before) {
  char s[24];
  darken(0, 0, LCD_W, LCD_H, 14);
  lcd_fill(60, 60, 200, 110, PANEL);
  frame_rect(60, 60, 200, 110, RED);
  centred(LCD_W / 2, 70, 2, RED, "VOID WINS");
  snprintf(s, sizeof s, "ROOM %d", level.room);
  centred(LCD_W / 2, 98, 2, WHITE, s);
  time_text(s, sim.ticks * 100 / STEPS);
  centred(LCD_W / 2, 124, 1, GREY, s);
  if (level.room > before) snprintf(s, sizeof s, "NEW RECORD!");
  else snprintf(s, sizeof s, "BEST: ROOM %d", before);
  centred(LCD_W / 2, 146, 1, level.room > before ? LIME : GOLD, s);
  key_labels(0, 0, 0, "TITLE", "AGAIN");
  for (float t = 0;; t += in.dt) {
    frame();
    if (t > 0.3f && in.pressed & BTN_RIGHT) return RESTART; // not by a late brake
    if (t > 0.3f && in.pressed & (BTN_LEFT | BTN_MENU)) return LEAVE;
  }
}

// Level 0 is the Endless Gauntlet here. Returns NEXT, LEAVE or QUIT.
static choice_t play(int number) {
  if (number) load_level(number);
  else start_endless();
  splash();
  tip_left = 4;
  while (1) {
    draw_scene();
    draw_hud();
    show_leds(in.dt);
    frame();
    choice_t choice = RESUME;
    if (in.pause) {
      choice = pause_menu();
      frame();
      in.hop = false; // that was the menu's button
    } else {
      advance(tilt_x, tilt_y, in.brake, in.hop, in.steps, in.dt);
      if (level.endless && sim.fate == ROLLING) count_rooms_passed();
      if (sim.fate == BURST && sim.since > BURST_TIME) {
        if (number) restart(), add_ring(sim.x, sim.y, CYAN);
        else {
          int before = best_rooms;
          draw_scene();
          if (level.room > best_rooms) save_store(SAVE_ORB_ROOMS, best_rooms = level.room);
          choice = gauntlet_over(before);
        }
      }
      if (sim.fate == WON && sim.since > WIN_TIME) {
        int time = sim.ticks * 100 / STEPS, before = best_time(number);
        draw_scene();
        choice = result_screen(time, finish_level(number, time, sim.cores), before);
        frame();
      }
    }
    if (choice == NEXT || choice == LEAVE || choice == QUIT) return choice;
    if (choice == RESTART) {
      if (number) restart();
      else start_endless();
    }
  }
}

// A backdrop for menus.
static void draw_backdrop(void) {
  for (int y = 0; y < LCD_H; y++) lcd_fill(0, y, LCD_W, 1, (y + 7) & 31 ? ABYSS : GRID);
  for (int x = 7; x < LCD_W; x += 32) lcd_fill(x, 0, 1, LCD_H, GRID);
}

static void thumbnail(int x0, int y0, int number) { // in 64x48 px
  const char *title, *p;
  int cols, rows;
  p = find_map(find_level("level", number, &title), &cols, &rows);
  int k = cols > 21 || rows > 16 ? 2 : 3, sector = (number - 1) / PER_SECTOR;
  lcd_fill(x0, y0, 64, 48, ABYSS);
  x0 += (64 - cols * k) / 2, y0 += (48 - rows * k) / 2;
  for (int r = 0; r < rows; r++, p = next_line(p))
    for (int c = 0; c < cols; c++) {
      uint16_t colour = themes[sector].floor;
      switch (p[c]) {
        case '_': continue;
        case '#': colour = themes[sector].wall; break;
        case 'I': colour = RGB(0x3E, 0x8F, 0xA8); break;
        case 'x': colour = RGB(0x8C, 0xC8, 0xD8); break;
        case 'C': case 'O': case '<': case '>': case '^': case 'v': colour = GOLD; break;
        case 'u': case 'd': case 'l': case 'r': case 'Q': case '2': colour = LIME; break;
        case 'B': case '1': colour = BLUE; break;
        case 'R': colour = ORANGE; break;
        case 'P': colour = CYAN; break;
        case 'G': colour = VIOLET; break;
      }
      lcd_fill(x0 + c * k, y0 + r * k, k, k, colour);
    }
}

static void draw_map(int at) {
  char s[40];
  int sector = (at - 1) / PER_SECTOR, first = sector * PER_SECTOR + 1, stars = 0;
  draw_backdrop();
  for (int n = first; n < first + PER_SECTOR; n++) stars += star_count(n);
  if (sector) snprintf(s, sizeof s, "< SECTOR %d", sector);
  text(14, 9, 1, GREY, sector ? s : "< TITLE");
  snprintf(s, sizeof s, "SECTOR %d >", sector + 2);
  if (sector < 3) text(306 - text_width(s, 1), 9, 1, GREY, s);
  centred(LCD_W / 2, 5, 1, CYAN, themes[sector].name);
  snprintf(s, sizeof s, "%d/18 STARS", stars);
  centred(LCD_W / 2, 17, 1, GOLD, s);
  for (int i = 0; i < PER_SECTOR; i++) {
    int n = first + i, x = 12 + i % 3 * 100, y = 32 + i / 3 * 93;
    bool open = is_open(n);
    lcd_fill(x, y, 96, 88, RGB(0x1A, 0x21, 0x2E));
    frame_rect(x, y, 96, 88, n == at ? CYAN : DIM);
    if (n == at) frame_rect(x + 1, y + 1, 94, 86, CYAN);
    snprintf(s, sizeof s, "%d-%d", sector + 1, i + 1);
    text(x + 6, y + 6, 1, n == at ? WHITE : GREY, s);
    if (open) thumbnail(x + 27, y + 5, n);
    else {
      lcd_fill(x + 27, y + 5, 64, 48, ABYSS);
      for (int k = 6; k < 9; k++) circle(x + 59, y + 26, k - 0.5f, GREY, 32);
      lcd_fill(x + 51, y + 26, 17, 13, GREY);
      lcd_fill(x + 58, y + 30, 3, 5, ABYSS);
    }
    const char *title;
    find_level("level", n, &title);
    copy_line(s, 16, title + 6);
    text(x + 6, y + 58, 1, open ? WHITE : GREY, s);
    if (best_time(n)) time_text(s, best_time(n));
    else snprintf(s, sizeof s, "--:--.--");
    text(x + 6, y + 73, 1, GREY, s);
    for (int k = 0; k < 3; k++) star(x + 65 + k * 10, y + 77, 4.6f, records[n] >> k & 1 ? GOLD : DIM);
  }
  key_labels(is_open(at) ? "PLAY" : 0, "^", "_", at == 1 || at == 4 ? "TITLE" : "<", at == LEVELS || at == LEVELS - 3 ? 0 : ">");
}

static choice_t campaign(void) { // returns LEAVE or QUIT
  int at = 1;
  while (at < LEVELS && records[at]) at++; // the first one not yet cleared
  for (bool changed = true;;) {
    if (changed) draw_map(at);
    changed = in.pressed;
    frame();
    int col = (at - 1) % 3, row = (at - 1) % PER_SECTOR / 3;
    if (in.pressed & (BTN_UP | BTN_DOWN)) at += row ? -3 : 3;
    else if (in.pressed & BTN_RIGHT && (col < 2 || at + 4 <= LEVELS)) at += col < 2 ? 1 : 4;
    else if (in.pressed & BTN_LEFT) {
      if (!col && at <= PER_SECTOR) return LEAVE;
      at -= col ? 1 : 4;
    } else if (in.pressed & BTN_MENU && is_open(at)) {
      choice_t choice;
      while ((choice = play(at)) == NEXT) at++;
      if (choice == QUIT) return QUIT;
      frame();
    }
    changed = in.pressed || changed;
  }
}

static void settings(void) {
  const float was_x = neutral_x, was_y = neutral_y;
  const bool was_auto = auto_zero, was_dpad = dpad;
  char s[32];
  for (int at = 0;;) {
    draw_backdrop();
    centred(LCD_W / 2, 10, 2, WHITE, "CALIBRATE TILT");
    const int cx = 88, cy = 112, r = 62;
    disc(cx, cy, r, PANEL, 32);
    circle(cx, cy, r, GREY, 24), circle(cx, cy, r * 0.56f, DIM, 32);
    lcd_fill(cx - r, cy, 2 * r, 1, DIM), lcd_fill(cx, cy - r, 1, 2 * r, DIM);
    disc(cx, cy, r * DEAD_ZONE / FULL_TILT, LIME, 10), circle(cx, cy, r * DEAD_ZONE / FULL_TILT, LIME, 32);
    float dx = (angle_x - neutral_x) / FULL_TILT, dy = (angle_y - neutral_y) / FULL_TILT, m = fmaxf(1, hypotf(dx, dy));
    glow(cx + dx / m * r, cy + dy / m * r, 14, CYAN, 9);
    draw_ball(cx + dx / m * r, cy + dy / m * r, R + 0.7f, false);
    text(178, 44, 1, GREY, "NEUTRAL");
    snprintf(s, sizeof s, "PITCH %d@ ROLL %d@", (int)lroundf(neutral_y), (int)lroundf(neutral_x));
    text(178, 55, 1, WHITE, no_imu ? "NO SENSOR" : s);
    text(178, 70, 1, GREY, "FULL SPEED"), text(178, 81, 1, CYAN, "AT 25@ TILT");
    button(174, 98, 136, 20, at == 0, WHITE, "SET NEUTRAL NOW");
    for (int i = 0; i < 2; i++) {
      bool on = i ? dpad : auto_zero;
      int y = 122 + i * 24;
      button(174, y, 136, 20, at == i + 1, WHITE, "");
      text(182, y + 6, 1, WHITE, i ? "D-PAD STEERS" : "SET AT START");
      text(302 - text_width(on ? "ON" : "OFF", 1), y + 6, 1, on ? LIME : GREY, on ? "ON" : "OFF");
    }
    centred(LCD_W / 2, 198, 1, GREY, at == 0 ? "THE ANGLE YOU HOLD NOW COUNTS AS LEVEL" : at == 1 ? "EVERY LEVEL STARTS AT THE ANGLE YOU HOLD" : "HOP: MENU, PAUSE: HOLD MENU, BRAKE: < AND >");
    key_labels("SAVE", "^", "_", "CANCEL", at ? "CHANGE" : "SET");
    frame();
    if (in.pressed & BTN_UP) at = (at + 2) % 3;
    if (in.pressed & BTN_DOWN) at = (at + 1) % 3;
    if (in.pressed & BTN_RIGHT) {
      if (at == 0 && hold_steady(LCD_W / 2, 194)) auto_zero = false; // or the next level would undo it
      if (at == 1) auto_zero = !auto_zero;
      if (at == 2) dpad = !dpad;
    } else if (in.pressed & BTN_MENU) { save_settings(); return; }
    else if (in.pressed & BTN_LEFT) { neutral_x = was_x, neutral_y = was_y, auto_zero = was_auto, dpad = was_dpad; return; }
  }
}

// The title's orb plays by itself: cores first, then the portal, along the shortest way over safe tiles.
static void steer_demo(float *ax, float *ay) {
  uint16_t *queue = world.queue, *dist = world.dist;
  int count = level.cols * level.rows, target = -1, c = floor_div(sim.x), r = floor_div(sim.y), at = tile_index(c, r), n = 0;
  for (int i = 0; i < count; i++)
    if (sim.tile[i] == 'C' || (sim.tile[i] == 'G' && target < 0)) target = i;
  memset(dist, 0, sizeof world.dist);
  dist[target] = 1;
  queue[n++] = target;
  const int next[4] = {1, -1, level.cols, -level.cols};
  for (int q = 0; q < n && !dist[at]; q++)
    for (int k = 0; k < 4; k++) {
      int to = queue[q] + next[k];
      if (dist[to] || strchr("#_O", sim.tile[to]) || (sim.glass[to] > 0 && to != at)) continue;
      dist[to] = dist[queue[q]] + 1;
      queue[n++] = to;
    }
  int go = at;
  for (int k = 0; k < 4; k++)
    if (dist[at + next[k]] && dist[at + next[k]] < dist[go]) go = at + next[k];
  *ax = clamp(((middle(go % level.cols) - sim.x) * 5 - sim.vx) / 60, -1, 1);
  *ay = clamp(((middle(go / level.cols) - sim.y) * 5 - sim.vy) / 60, -1, 1);
}

static int title(int at) { // returns the choice, or -1 to leave the game
  static const char *const items[] = {"PLAY CAMPAIGN", "ENDLESS GAUNTLET", "CALIBRATE & SETTINGS"};
  load_level(0);
  set_palette(0, 13);
  while (1) {
    bool locked = !records[PER_SECTOR];
    draw_scene();
    shade_box(0, 40, LCD_W, 73);
    lcd_fill(0, 40, LCD_W, 1, CYAN), lcd_fill(0, 113, LCD_W, 1, CYAN);
    centred(LCD_W / 2 + 2, 49, 5, RGB(0, 0x58, 0x68), "AETHER ORB");
    centred(LCD_W / 2, 47, 5, CYAN, "AETHER ORB");
    centred(LCD_W / 2, 99, 1, GREY, "PRECISION KINETIC MAZE");
    for (int i = 0; i < 3; i++) button(86, 130 + i * 23, 148, 18, i == at, i == 1 && locked && at != 1 ? DIM : i == at ? WHITE : GREY, i == 1 && locked && at == 1 ? "CLEAR SECTOR 1 FIRST" : items[i]);
    key_labels("EXIT", "^", "_", 0, at == 1 && locked ? 0 : "SELECT");
    show_leds(in.dt);
    frame();
    float ax = 0, ay = 0;
    if (sim.fate == ROLLING) steer_demo(&ax, &ay);
    tilt_x = ax, tilt_y = ay;
    advance(ax, ay, false, false, in.steps, in.dt);
    if ((sim.fate == BURST || sim.fate == WON) && sim.since > WIN_TIME) restart();
    if (in.pressed & BTN_UP) at = (at + 2) % 3;
    if (in.pressed & BTN_DOWN) at = (at + 1) % 3;
    if (in.pressed & BTN_MENU) return -1;
    if (in.pressed & BTN_RIGHT && !(at == 1 && locked)) return at;
  }
}

void aether_run(void) {
  rng = badge_ms() | 1; // 0 until some game sets it, and then rnd() gives only zeros
  load_saved();
  last_ms = badge_ms();
  for (int at = 0; (at = title(at)) >= 0;) {
    if (at == 0 && campaign() == QUIT) return;
    if (at == 1 && play(0) == QUIT) return;
    if (at == 2) settings();
  }
}
