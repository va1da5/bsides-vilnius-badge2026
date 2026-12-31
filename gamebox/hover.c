// Hover Havoc: a hover car races four rivals on six tracks. A port of the TypeScript game in
// bsides2026-badge-games-sandbox, whose DESIGN.md explains the rules, the tracks and the numbers.
// Units: metres and seconds. z runs along the road, x to the right of its middle, y up.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hover_rings.h"

#define PI 3.14159265f

// ---- Feel ----
#define STEP_MS 10
#define STEP (STEP_MS / 1000.0f)
#define MAX_SPEED 60.0f
#define ACCEL 24
#define BOOST 1.3f // times the top speed
#define BOOST_TIME 3 // s
#define BOOST_ACCEL 60
#define FULL 40 // good deeds that earn a nitro
// The car eases off by itself before bends, so that this much of the steering is enough to hold them.
#define EFFORT 0.65f // the rivals'; the player's is in vehicles[]
#define EASE 30     // how hard it slows down for that
#define GRASS_SPEED 12
#define GRASS_DRAG 100 // leaving the road costs most of the speed within half a second
#define CHOKE 1        // for a second after the grass...
#define CHOKED 0.25f    // ...only a quarter of the power
#define STEER 21.0f     // m/s sideways at full tilt and full speed
#define DEAD_ZONE 0.03f // g
#define FULL_TILT 0.28f // g, about 16 degrees
#define STEER_LAG 18   // higher = more direct
#define STEER_SLOW 25  // m/s: below this the car still steers as if it drove that fast, to get back on the road
#define PUSH 28.0f      // how hard curves push outwards; grows with the square of the speed
#define GRAVITY 36     // also decides how early a crest throws the car
#define JUMP 11.5f
#define JUMP_EARLY 0.15f // a press this long before landing still counts

#define ROAD 4.6f           // half the width
#define LIMIT (ROAD + 4.5f) // the car gets no further, the crowd stands behind it
#define CAR 0.9f            // half the width
#define WALL (ROAD + 0.7f)  // where a track has walls instead of grass
#define SCRAPE 60          // m/s lost per second along a wall...
#define SCRAPED 28         // ...and the least that is left
#define HEADROOM 2.4f       // m a car can rise in the tunnel
#define GRIP (STEER / PUSH) // speed at which a bend of 1 m radius could be held with full steering; divide by the bend

// The player's choice is the difficulty.
enum { DRIFTER, NOVA, WRAITH, VEHICLE_COUNT };
static const struct {
  const char *name, *level;
  float top;    // m/s
  float effort; // part of the steering that bends need
  float keep;   // speed left after a hit
  float rivals; // their speed
  float pause;  // time between their attacks
} vehicles[VEHICLE_COUNT] = {
  {"DRIFTER", "EASY", 54, 0.5f, 0.65f, 0.87f, 1.6f},
  {"NOVA", "MEDIUM", MAX_SPEED, EFFORT, 0.4f, 1, 1},
  {"WRAITH", "HARD", 68, 0.9f, 0.25f, 1.2f, 0.75f},
};
static int vehicle = NOVA;

// ---- Track ----
#define SEG 4
#define START 6 // segment
#define LINE (START + 4) // segment with the start line
#define VIEW 45 // segments drawn ahead
#define RUN_OUT (VIEW + 65) // segments behind the finish: the fastest car with nitro needs 55 to stop, and still looks ahead
#define MAX_SEGMENTS 1900
#define MAX_POINTS 200
#define MAX_THINGS 10 // per segment
#define PICKUP_X 2.2f

typedef enum {
  CRYSTAL, PALM, ROCK, REED, CROWD, ARROW, PYLON, GATE,
  METEOR, HABITAT, MONOLITH, PROBE, CRATER, // Nebula Ring
  BLOSSOM, ARCH, LANTERN, BRIDGE,           // Twin Serpent
  AMBER, SPIRE, COLUMN,                     // Ion Temple
  TOWER, YACHT, GLINT, LAMP,                // Neon Harbour
  PINE, COIL, BOULDER,                      // Storm Peaks
} kind_t;
typedef struct { kind_t kind; float x, size; int look; } thing_t;

// The saved scores depend on this order.
enum { MEADOW, NEBULA, SERPENT, ION, HARBOUR, STORM, TRACK_COUNT };
static const struct {
  const char *name;
  const ring_t *ring; // none: built by glow_meadow()
  kind_t far[4];      // by look
  kind_t near, low;
  bool walls;         // instead of grass
  int medals[3];      // points for bronze, silver and gold, with every vehicle
} tracks[TRACK_COUNT] = {
  {"GLOW MEADOW", 0, {ROCK, CRYSTAL, PALM, PALM}, CRYSTAL, REED, false, {3000, 6000, 10000}},
  {"NEBULA RING", &nebula, {HABITAT, MONOLITH, METEOR, METEOR}, PROBE, CRATER, false, {6000, 12000, 18000}},
  {"TWIN SERPENT", &serpent, {ARCH, BLOSSOM, BLOSSOM, BLOSSOM}, LANTERN, REED, false, {3000, 6000, 10000}},
  {"ION TEMPLE", &ion, {SPIRE, COLUMN, AMBER, AMBER}, COLUMN, REED, false, {3000, 6000, 10000}},
  {"NEON HARBOUR", &harbour, {YACHT, GLINT, TOWER, TOWER}, GLINT, GLINT, true, {3000, 6000, 10000}},
  {"STORM PEAKS", &storm, {COIL, BOULDER, PINE, PINE}, BOULDER, REED, false, {3000, 6000, 10000}},
};
static int track;

// Grand Prix: all tracks in this order, the longest last. Only the podium goes on, and the rivals get faster.
static const uint8_t cup_order[TRACK_COUNT] = {MEADOW, ION, SERPENT, STORM, HARBOUR, NEBULA};
#define PODIUM 3
#define HEAT 0.03f
static float cup_heat(int round) { return 1 + round * HEAT; }

static int segments, finish;              // segments of the track, and the one with the finish line
static float curve[MAX_SEGMENTS];         // bend of each segment, 1 / radius, positive = right
static float height[MAX_SEGMENTS + 1];    // of the road at the start of each segment
static int tunnel[2];                     // segments, from and to
static int bridge;                        // segment below another part of the track, 0 = none
static int crowds[10][2], crowd_count;    // segments, from and to
static float coin_x[MAX_SEGMENTS];        // at most one coin per segment: where it is across the road, NAN = none...
static float coin_up[MAX_SEGMENTS];       // ...and how high
static uint8_t pickups[MAX_SEGMENTS][2];  // power-ups: two per row, left and right, 0 = none
static float outline[MAX_POINTS][2];      // the track from above: metres to the east and north, from the start line to the finish
static float starts[MAX_POINTS];          // metres from the line to each point
static int point_count;

static float clamp(float v, float a, float b) { return fmaxf(a, fminf(b, v)); }
static int below(float v) { return floorf(v); }
static int nearest(float v) { return floorf(v + 0.5f); }
static float sign(float v) { return (v > 0) - (v < 0); }

static uint32_t hash(uint32_t n) {
  n = (n ^ n >> 15) * 0x2c1b3c6d;
  n = (n ^ n >> 12) * 0x297a2d39;
  return n ^ n >> 15;
}

static float measure(void) {
  starts[0] = 0;
  for (int i = 1; i < point_count; i++) starts[i] = starts[i - 1] + hypotf(outline[i][0] - outline[i - 1][0], outline[i][1] - outline[i - 1][1]);
  return starts[point_count - 1];
}

// East and north in metres after t = 0..1 of the way.
static void map_at(float t, float at[2]) {
  float d = clamp(t, 0, 0.9999f) * starts[point_count - 1];
  int i = 0;
  while (starts[i + 1] <= d) i++;
  float u = (d - starts[i]) / (starts[i + 1] - starts[i]);
  for (int k = 0; k < 2; k++) at[k] = outline[i][k] + (outline[i + 1][k] - outline[i][k]) * u;
}

// How much of the track lies behind this z, 0..1.
static float progress(float z) { return clamp((z / SEG - LINE) / (finish - LINE), 0, 1); }

static void road(int count, float bend, float climb) {
  float from = height[segments];
  for (int i = 0; i < count; i++) {
    float t = (i + 0.5f) / count;
    curve[segments] = bend * fminf(1, fminf(t * 4, (1 - t) * 4)); // eases in and out
    height[++segments] = from + climb * (1 - cosf(PI * (i + 1) / count)) / 2;
  }
}

static void hops(int count, int length, float climb) {
  while (count--) {
    road(length, 0, climb);
    road(length, 0, -climb);
  }
}

// Crests of 7 m in 12 segments, or 3.5 m in 8, make a fast car hop.
static void glow_meadow(void) {
  segments = 0;
  height[0] = 0;
  road(28, 0, 0);
  road(35, 0.002f, 0);
  hops(1, 10, 3);
  road(40, -0.003f, 6);
  hops(1, 12, 7);
  road(40, 0.0045f, -4);
  road(25, -0.004f, 0);
  road(25, 0.004f, 3);
  hops(3, 8, 3.5f);
  road(45, -0.004f, -5);
  hops(1, 12, 7);
  road(30, 0, 0);
  road(60, 0.005f, 6); // the second half: longer and sharper bends
  road(35, -0.0055f, 0);
  road(35, 0.0055f, -6);
  road(20, 0, 0);
  hops(2, 12, 7);
  road(70, -0.005f, 4);
  road(30, 0.003f, 0);
  hops(3, 8, 3.5f);
  road(50, 0.0045f, -4);
  road(35, 0, 0);
  finish = segments;
  float turned = 0, east = 0, north = 0;
  point_count = 0;
  outline[point_count][0] = outline[point_count][1] = 0;
  point_count++;
  for (int i = LINE; i < finish; i++) {
    turned += curve[i] * SEG;
    east += sinf(turned) * SEG;
    north += cosf(turned) * SEG;
    if (i % 8 && i != finish - 1) continue;
    outline[point_count][0] = east;
    outline[point_count++][1] = north;
  }
  road(RUN_OUT, 0, 0); // room to roll out, and something to see
  const int stands[][2] = {{8, 24}, {112, 136}, {212, 256}, {396, 430}, {520, 560}, {690, 730}, {finish - 24, finish + 12}};
  crowd_count = 7;
  memcpy(crowds, stands, sizeof stands);
}

// The rings are drawn as outlines. Their tightest radii would bend the road off the screen, so bends are squeezed
// to MAX_BEND at most: hairpins become merely tight, gentle bends get up to 1.4 times sharper, so that they can be felt.
#define MAX_BEND 0.015f
#define SQUEEZE 0.0105f
#define SMOOTH 14    // m, spreads the angles of the outline over the road
#define RISE_SCALE 2 // 13 m would hardly show

static int segment_at(int metres) { return LINE + nearest(metres / (float)SEG); }

static float rise(const ring_t *r, int i) {
  int n = r->rise_count;
  return (r->rise[(i + n - 1) % n] + 2 * r->rise[i % n] + r->rise[(i + 1) % n]) / 40.0f;
}

static void lay(const ring_t *r) {
  int legs = r->point_count;
  point_count = legs + 1;
  for (int i = 0; i <= legs; i++)
    for (int k = 0; k < 2; k++) outline[i][k] = r->points[i % legs * 2 + k] / 10.0f;
  int lap = nearest(measure() / SEG);
  finish = LINE + lap;
  segments = finish + RUN_OUT;
  for (int i = 0; i < segments; i++) curve[i] = 0;
  for (int i = 0; i < legs; i++) {
    int b = (i + legs - 1) % legs;
    float angle = atan2f(outline[b + 1][1] - outline[b][1], outline[b + 1][0] - outline[b][0]) -
                  atan2f(outline[i + 1][1] - outline[i][1], outline[i + 1][0] - outline[i][0]);
    float right = remainderf(angle, 2 * PI);
    for (int k = -12; k <= 12; k++) { // a bell curve around the point
      int seg = below(starts[i] / SEG) + k;
      float off = ((seg + 0.5f) * SEG - starts[i]) / SMOOTH;
      curve[LINE + (seg + lap) % lap] += right * expf(-off * off / 2) / (SMOOTH * sqrtf(2 * PI));
    }
  }
  for (int i = LINE; i < finish; i++) curve[i] = sign(curve[i]) * MAX_BEND * (1 - expf(-fabsf(curve[i]) / SQUEEZE));
  // The lap closes: behind the finish it starts again.
  for (int i = 0; i < LINE; i++) curve[i] = curve[i + lap];
  for (int i = finish; i < segments; i++) curve[i] = curve[i - lap];
  for (int i = 0; i <= segments; i++) {
    float t = (i - LINE + lap) % lap / (float)lap * r->rise_count;
    int k = t;
    float u = t - k;
    height[i] = RISE_SCALE * (rise(r, k) + (rise(r, k + 1) - rise(r, k)) * u * u * (3 - 2 * u));
  }
  for (int c = 0; c < 4 && r->crests[c]; c++)
    for (int k = -12; k <= 12; k++) height[segment_at(r->crests[c]) + k] += 3 * (1 + cosf(k * PI / 12));
  if (r->tunnel[1])
    for (int k = 0; k < 2; k++) tunnel[k] = segment_at(r->tunnel[k]);
  if (r->bridge) bridge = segment_at(r->bridge);
  crowd_count = r->stand_count;
  for (int i = 0; i < crowd_count; i++)
    for (int k = 0; k < 2; k++) crowds[i][k] = segment_at(r->stands[i][k]);
}

// Rows of coins: on the outside of bends, where the risk is, else in a lane. Every third row on a straight hangs in the air.
static void place_coins(void) {
  for (int i = 0; i < segments; i++) coin_x[i] = NAN, coin_up[i] = 0, pickups[i][0] = pickups[i][1] = 0;
  for (int i = LINE + 16, row = 0; i < finish - 14; row++) {
    uint32_t h = hash(i + 500);
    float bend = curve[i + 4];
    bool high = row % 3 == 2 && fabsf(bend) < 0.0025f;
    float x = fabsf(bend) > 0.0025f ? -sign(bend) * (ROAD - 1.2f) : ((int)(h % 3) - 1) * 2.6f;
    for (int k = 0; k < (high ? 3 : 6); k++, i += 2) {
      coin_x[i] = x;
      coin_up[i] = high ? 1.7f : 0;
    }
    if (row % 2 == 0) { // two different power-ups to choose from
      int first = (h >> 8) % 5;
      pickups[i + 5][0] = 1 + first;
      pickups[i + 5][1] = 1 + (first + 1 + (h >> 12) % 4) % 5;
    }
    i += 12 + (h >> 4) % 8;
  }
}

static bool in_tunnel(int segment) { return segment >= tunnel[0] && segment < tunnel[1]; }

static void select_track(int which) {
  track = which;
  tunnel[0] = tunnel[1] = bridge = 0;
  if (tracks[track].ring) lay(tracks[track].ring);
  else glow_meadow();
  measure();
  place_coins();
}

// What stands at a segment: always the same, so it need not be stored. Returns how many.
static int things_at(int i, thing_t things[MAX_THINGS]) {
  int count = 0;
  bool crowd = false;
  for (int k = 0; k < crowd_count; k++) crowd |= i >= crowds[k][0] && i < crowds[k][1];
  if (!in_tunnel(i))
    for (int side = -1; side <= 1; side += 2) {
      uint32_t h = hash(i * 2 + (side + 1) / 2 + 7);
      int look = h >> 8 & 3;
      float some = (h >> 12 & 15) / 15.0f;
#define ADD(kind, x, size) things[count++] = (thing_t){kind, side * (x), size, look}
      if (crowd && i % 2 == 0) ADD(CROWD, LIMIT + 1.5f + some, 1);
      if (h % 5 == 0) ADD(tracks[track].far[look], LIMIT + 4 + some * 9, look == 1 ? 2 + some : 1 + some * 0.6f);
      if (fabsf(curve[i]) > 0.0025f && curve[i] * side < 0) {
        if (i % 5 == 0) ADD(ARROW, ROAD + 1.7f, 1); // on the outside
      } else if (i > LINE && !crowd && h % 9 == 1) ADD(tracks[track].near, ROAD + 2.2f + some * 2, 0.8f + some * 0.5f);
      else if (h % 3 == 2) ADD(tracks[track].low, ROAD + 1.2f + some * 6, 1);
      if (i % (tracks[track].walls ? 12 : 4) == 0) ADD(tracks[track].walls ? LAMP : PYLON, ROAD + 0.8f, 1); // regular, so that they show the speed
#undef ADD
    }
  if (i == LINE || i == finish) things[count++] = (thing_t){GATE, 0, 1, i == finish};
  if (bridge && i == bridge) things[count++] = (thing_t){BRIDGE, 0, 1, 0};
  return count;
}

static float slope_of(int i) { return (height[i + 1] - height[i]) / SEG; }

static float ground(float z) {
  int i = clamp(z / SEG, 0, segments - 1);
  return height[i] + slope_of(i) * (z - i * SEG);
}

// Without the kinks between segments, or the car would hop at each of them.
static float slope(float z) {
  float t = clamp(z / SEG - 0.5f, 0, segments - 1.01f);
  int i = t;
  return slope_of(i) + (slope_of(i + 1) - slope_of(i)) * (t - i);
}

// ---- Race ----

static const float solid[BOULDER + 1] = { // half the width of the only things that stop a car
  [CRYSTAL] = 0.7f, [ARROW] = 0.5f, [PROBE] = 0.6f, [LANTERN] = 0.5f, [COLUMN] = 0.6f, [BOULDER] = 0.8f,
};

enum { NONE, NITRO, COMET, PULSE, MINE, SHIELD };
static const char *const power_names[] = {"", "NITRO", "COMET", "PULSE", "MINE", "SHIELD"};
#define HIT 150 // points
#define BLOCKED 50
#define COMET_SPEED 100  // of the player's
#define COMET_CLOSING 22 // m/s faster than the player, of those that hunt the player: slow enough to react
#define PULSE_REACH 18   // m
#define SHIELD_TIME 6
#define TOSS 0.5f         // s a thrown mine flies, harmless
#define LOW 0.9f          // m: whoever is higher jumps over comets and mines
#define STUN 1.3f         // s a rival spins
#define FIRST_ATTACK 14  // s
#define MAX_SHOTS 8

#define PLAYER -1 // owner or target of a shot; 0..3 = a rival
#define NOBODY -2
typedef struct { int kind, owner, target; float z, x, age, from_z, from_x; } shot_t; // a comet or a mine

#define RIVALS 4
typedef struct {
  float z, x, speed;
  float vx;    // sideways
  float aim;   // x it steers to
  float dodge; // seconds left to keep aim, while it gets past somebody
  bool turbo;
  float stun;  // seconds left of spinning
  float lead;  // the most it was ahead since it was last overtaken; -1 = overtaken and not yet 8 m ahead again
} rival_t;
static const float pace[RIVALS] = {58, 56.5f, 55, 53.5f}; // top speeds on a straight; the player reaches MAX_SPEED
// Now and then one gets a boost and passes the player, who can win the points for overtaking again.
#define TURBO 1.35f
#define TURBO_TIME 6
#define TURBO_EVERY 20
#define REACH 2.5f // two cars touch when closer than this
#define WIDTH 1.6f
#define YIELD 45  // m ahead of the player, within which rivals leave one side of the road free

// Points, all but the last times the combo
#define COIN 10
#define OVERTAKE 100
#define CLOSE 50
#define LEAP 100
#define BIG_AIR 50
#define ROCKET 100
static const int prize[RIVALS + 1] = {1000, 600, 300, 100, 0};
#define CHAIN 8 // good deeds for one more in the combo
#define MAX_COMBO 5

static struct {
  float heat;    // times the speed of the rivals
  bool launched; // the power button has decided the start
  rival_t rivals[RIVALS];
  int rival_count;
  int convoy;    // -1 or 1: side of the road where rivals line up when the player comes from behind
  uint8_t taken[MAX_SEGMENTS]; // 1 = coin, 2 and 4 = left and right power-up
  int score, coins;
  int chain;     // good deeds in a row
  int place;     // at the finish, 1..5
  char news[28]; // what the last points were for
  float news_at, coin_at, picked_at, scraped_at, pulse_at, hit_at, landed_at, bumped_at;
  float flying;  // seconds in the air
  float z, x, y; // y is absolute, like height
  float speed, vy;
  float steer;   // -1..1, smoothed
  float kick;    // sideways speed after a bump
  float heading; // radians turned since the start, moves the mountains
  bool air, grass;
  int charge;    // 0..FULL
  float boost;   // seconds left
  int power;     // held power-up
  float shield;  // seconds left
  shot_t shots[MAX_SHOTS];
  int shot_count;
  float attack_at, duel_at; // when a rival next attacks the player, or another rival
  float choke;       // seconds left of weak engines
  float jump_asked;  // seconds left to honour it
  float time;        // since GO
  float finished;    // race time, 0 = still racing
} g;

static void new_game(float heat) {
  memset(&g, 0, sizeof g);
  g.heat = heat;
  g.convoy = -1;
  g.rival_count = RIVALS;
  for (int i = 0; i < RIVALS; i++) {
    float x = i & 1 ? 2.4f : -2.4f;
    g.rivals[i] = (rival_t){.z = START * SEG + 5 + i / 2 * 6, .x = x, .aim = x};
  }
  g.news_at = g.coin_at = g.picked_at = g.scraped_at = g.pulse_at = g.hit_at = g.landed_at = g.bumped_at = -9;
  g.z = START * SEG;
  g.y = ground(g.z);
  g.attack_at = FIRST_ATTACK;
  g.duel_at = 9;
}

// Tilt in g to -1..1.
static float steering(float tilt) { return sign(tilt) * clamp((fabsf(tilt) - DEAD_ZONE) / (FULL_TILT - DEAD_ZONE), 0, 1); }

static int combo(void) { return g.chain / CHAIN < MAX_COMBO ? 1 + g.chain / CHAIN : MAX_COMBO; }

// 1 = leading.
static int position(void) {
  if (g.place) return g.place;
  int p = 1;
  for (int i = 0; i < g.rival_count; i++) p += g.rivals[i].z > g.z;
  return p;
}

static int medal(int score) { // 0 = none, 1..3 = bronze, silver, gold
  int won = 0;
  while (won < 3 && score >= tracks[track].medals[won]) won++;
  return won;
}

static void tell(const char *what) {
  snprintf(g.news, sizeof g.news, "%s", what);
  g.news_at = g.time;
}

static void award(int points, int deeds, const char *what) {
  int won = points * combo(), most = CHAIN * (MAX_COMBO - 1);
  g.score += won;
  if (g.boost == 0) g.charge = g.charge + deeds < FULL ? g.charge + deeds : FULL;
  g.chain = g.chain + deeds < most ? g.chain + deeds : most;
  if (!what) return;
  snprintf(g.news, sizeof g.news, "%s +%d", what, won);
  g.news_at = g.time;
}

static void lose_level(void) { g.chain = g.chain > CHAIN ? g.chain - CHAIN : 0; }

static void lose_combo(void) {
  if (combo() > 1) tell("COMBO LOST");
  g.chain = 0;
}

static void bump(const thing_t *thing) {
  lose_combo();
  g.speed *= 0.5f;
  g.kick = thing->x > 0 ? -11 : 11; // always back to the road
  g.vy = 5;
  g.air = true;
  g.bumped_at = g.time;
}

// Rivals drive on rails: along the road, a lane at a time, slower in tight bends, never into somebody. They always give the player a race.
static void step_rival(rival_t *r, int i) {
  int segment = r->z / SEG;
  if (segment > segments - 12) { // far behind the finish
    r->speed = 0;
    return;
  }
  float ahead = r->z - g.z, up = g.y - ground(g.z), rivals = vehicles[vehicle].rivals * g.heat;
  bool over = g.finished > 0;
  // At the start the turbo spreads the field.
  r->turbo = !over && r->stun == 0 && (g.time > 12 ? ahead < 40 && fmodf(g.time + i * 6.5f, TURBO_EVERY) < TURBO_TIME : g.time < 6 - i * 1.2f);
  float patience = 1 - clamp(ahead / 400, 0, 0.2f); // waits for the player
  float want = pace[i] * rivals * (r->turbo ? TURBO : ahead > 0 ? patience : 1 + fminf(0.35f, -ahead / 150)); // or stays at its heels
  r->stun = fmaxf(0, r->stun - STEP);
  if (r->stun > 0) want = 18;
  for (int k = 0; k < 6; k++) want = fminf(want, EFFORT * GRIP * rivals * patience / (fabsf(curve[segment + k]) + 1e-6f));

  r->dodge = fmaxf(0, r->dodge - STEP);
  bool yields = ahead > 0 && ahead < YIELD && !over;
  for (int k = up < 1 ? PLAYER : 0; k < g.rival_count; k++) {
    float z = k < 0 ? g.z : g.rivals[k].z, x = k < 0 ? g.x : g.rivals[k].x, speed = k < 0 ? g.speed : g.rivals[k].speed, gap = z - r->z;
    if (k == i || gap <= 0 || gap > 16 || fabsf(x - r->x) > 2) continue;
    if (r->dodge == 0 && !yields) {
      r->aim = x > 0 ? x - 2.6f : x + 2.6f;
      r->dodge = 1.2f;
    }
    if (gap < (yields ? 8 : 4.5f)) want = fminf(want, speed * 0.95f);
  }
  if (yields) r->aim = g.convoy * (ROAD - 1.5f);
  else if (r->dodge == 0) r->aim = ((int)(hash((segment >> 5) * 4 + i) % 5) - 2) * 1.3f; // another lane every 128 m
  r->vx += (clamp((r->aim - r->x) * 2, -6, 6) - r->vx) * 6 * STEP;
  r->x = clamp(r->x + r->vx * STEP, 1 - ROAD, ROAD - 1);
  r->speed = want > r->speed ? fminf(want, r->speed + (g.time < 3 ? 36 : 27) * STEP) : fmaxf(want, r->speed - 60 * STEP);
  r->z += r->speed * STEP;

  if (over) return;
  float now = r->z - g.z, side = g.x - r->x, gap = fabsf(side);
  int away = side < 0 ? 1 : -1; // from the player
  if (r->lead >= 0) r->lead = fmaxf(r->lead, now);
  if (r->lead >= 0 && now < -1) { // overtaken; pays again only after it got well ahead
    if (r->lead > 4 && r->stun == 0) { // passing a spinning one is no feat, the hit already paid
      if (up > 1 && gap < WIDTH) award(OVERTAKE + LEAP, 6, "LEAP!");
      else if (gap < WIDTH + 0.9f) award(OVERTAKE + CLOSE, 5, "CLOSE!");
      else award(OVERTAKE, 4, "OVERTAKE");
    }
    r->lead = -1;
  } else if (now > 8) r->lead = fmaxf(r->lead, now);
  if (fabsf(now) > REACH || gap > WIDTH || up > 1) return;
  if (now > 0 && (g.boost > 0 || r->stun > 0)) { // a boost pushes it aside, a spinning one gives way
    r->x = clamp(r->x + away * 25 * STEP, 1 - ROAD, ROAD - 1);
    r->speed = fminf(r->speed, 45);
  } else if (now > 1 && g.speed > r->speed) { // drove into its back
    lose_combo();
    g.speed = r->speed * 0.6f;
    r->speed += 8;
    g.kick = -away * 4;
    g.bumped_at = g.time;
  } else if (now < -1 && r->speed > g.speed) r->speed = g.speed * 0.9f; // its fault costs the player nothing
  else { // side by side
    g.kick = -away * 5;
    r->x += away * 8 * STEP;
  }
}

static void shoot(int kind, float z, float x, int owner, int target, float from_z, float from_x) {
  if (g.shot_count < MAX_SHOTS) g.shots[g.shot_count++] = (shot_t){kind, owner, target, z, x, 0, from_z, from_x};
}

// The next rival ahead of this place.
static int next_ahead(float z, float reach) {
  int best = NOBODY;
  for (int i = 0; i < g.rival_count; i++) {
    float d = g.rivals[i].z - z;
    if (d <= 0 || d >= reach) continue;
    best = i;
    reach = d;
  }
  return best;
}

// A press of the power button this close to GO is a rocket start, one shortly before that chokes the engines. Even earlier ones do not count.
#define ROCKET_EARLY 0.25f // s
#define ROCKET_LATE 0.3f
#define TOO_SOON 0.8f
#define ROCKET_TIME 1.2f

// The power button, pressed this many seconds before GO (negative = after it).
static void launch(float before) {
  if (g.launched || before > TOO_SOON) return;
  g.launched = true;
  if (before > ROCKET_EARLY) {
    g.choke = CHOKE;
    tell("TOO SOON");
  } else if (before >= -ROCKET_LATE) {
    g.boost = ROCKET_TIME;
    award(ROCKET, 4, "ROCKET START");
  }
}

static void use_power(void) {
  int power = g.power, hits = 0, kept = 0;
  g.power = NONE;
  if (power == NITRO) g.boost = BOOST_TIME;
  else if (power == SHIELD) g.shield = SHIELD_TIME;
  else if (power == COMET) shoot(COMET, g.z + 2, g.x, PLAYER, next_ahead(g.z, 150), g.z + 2, g.x);
  else if (power == MINE) shoot(MINE, g.z - 3, g.x, PLAYER, NOBODY, g.z - 3, g.x);
  if (power != PULSE) return;
  g.pulse_at = g.time;
  for (int i = 0; i < g.shot_count; i++) // removes whatever is already announced
    if (g.shots[i].owner == PLAYER || fabsf(g.shots[i].z - g.z) > 40) g.shots[kept++] = g.shots[i];
  g.shot_count = kept;
  for (rival_t *r = g.rivals; r < g.rivals + g.rival_count; r++) {
    if (fabsf(r->z - g.z) >= PULSE_REACH) continue;
    r->stun = STUN;
    r->vx = r->x < g.x ? -9 : 9;
    hits++;
  }
  char what[20] = "HIT!";
  if (hits > 1) snprintf(what, sizeof what, "%d HITS!", hits);
  if (hits) award(HIT * hits, 5, what);
}

static void hit_player(void) {
  if (g.shield > 0) {
    g.shield = 0;
    award(BLOCKED, 2, "BLOCKED");
    return;
  }
  if (g.boost == 0) g.speed *= vehicles[vehicle].keep;
  g.boost = 0;
  g.hit_at = g.time;
  lose_level();
  tell("HIT!");
  g.attack_at = fmaxf(g.attack_at, g.time + 6);
}

// Seconds until a comet reaches the player, 9 = none comes.
static float danger(void) {
  float soon = 9;
  for (const shot_t *s = g.shots; s < g.shots + g.shot_count; s++)
    if (s->kind == COMET && s->target == PLAYER && s->z < g.z) soon = fminf(soon, (g.z - s->z) / COMET_CLOSING);
  return soon;
}

// The first rival that is not spinning and this far ahead of the player, -1 = none.
static int rival_between(float from, float to) {
  for (int i = 0; i < g.rival_count; i++) {
    float d = g.rivals[i].z - g.z;
    if (d > from && d < to && g.rivals[i].stun == 0) return i;
  }
  return -1;
}

// One attack on the player at a time, always announced: comets from behind, mines thrown far ahead.
static void rivals_attack(void) {
  bool busy = false;
  for (int i = 0; i < g.shot_count; i++) busy |= g.shots[i].target == PLAYER;
  if (g.time > g.attack_at && !busy) {
    int behind = rival_between(-60, -12), ahead = rival_between(6, 60);
    const rival_t *r = &g.rivals[behind >= 0 ? behind : ahead >= 0 ? ahead : 0];
    float z = fminf(r->z + 2, g.z - 30);
    if (behind >= 0) shoot(COMET, z, r->x, behind, PLAYER, z, r->x);
    else if (ahead >= 0) shoot(MINE, g.z + 100, g.x, ahead, PLAYER, r->z, r->x);
    if (behind >= 0 || ahead >= 0) g.attack_at = g.time + (position() == 1 ? 7 : 10) * vehicles[vehicle].pause + hash(g.time * 10) % 4;
  }
  if (g.time <= g.duel_at) return;
  g.duel_at = g.time + 9;
  for (int i = 0; i < g.rival_count; i++) { // near the player, where it can be seen
    const rival_t *r = &g.rivals[i];
    int target = next_ahead(r->z, 60);
    if (fabsf(r->z - g.z) >= 50 || r->stun > 0 || target < 0) continue;
    shoot(COMET, r->z + 2, r->x, i, target, r->z + 2, r->x);
    return;
  }
}

// 0..1 of its way for a thrown mine, 1 for everything else.
static float flight(const shot_t *s) { return s->kind == MINE && s->from_z != s->z ? fminf(1, s->age / TOSS) : 1; }

static bool near_shot(const shot_t *s, float z, float x) { return fabsf(z - s->z) < 1.5f && fabsf(x - s->x) < (s->kind == MINE ? 1.7f : 1.5f); }

// False when it is gone.
static bool step_shot(shot_t *s) {
  s->age += STEP;
  if (s->kind == COMET) {
    s->z += (s->target == PLAYER ? g.speed + COMET_CLOSING : s->owner == PLAYER ? COMET_SPEED : 80) * STEP;
    if (s->target != NOBODY) s->x += clamp(((s->target == PLAYER ? g.x : g.rivals[s->target].x) - s->x) * 6, -14, 14) * STEP;
    if (s->age > (s->target == PLAYER ? 5 : 3)) return false;
  } else if (flight(s) < 1) return true;
  else if (s->age > 20 || s->z < g.z - 90) return false;

  if (s->owner != PLAYER && (s->kind == MINE || s->target == PLAYER)) {
    if (g.y - ground(g.z) < LOW && near_shot(s, g.z, g.x)) {
      hit_player();
      return false;
    }
    if (s->z > g.z + 3 && s->kind == COMET) { // jumped over
      award(BLOCKED, 2, "DODGED");
      return false;
    }
    if (s->kind == MINE && s->z < g.z - 2) return false;
  }
  if (s->target == PLAYER) return true; // meant for the player only
  for (int i = 0; i < g.rival_count; i++) {
    rival_t *r = &g.rivals[i];
    if (i == s->owner || r->stun > 0 || !near_shot(s, r->z, r->x)) continue;
    r->stun = STUN;
    if (s->owner == PLAYER) award(HIT, 5, "HIT!");
    return false;
  }
  return true;
}

// The speed that lets the car reach every bend ahead slowly enough.
static float safe_speed(void) {
  float safe = vehicles[vehicle].top * (g.boost > 0 ? BOOST : 1);
  for (int i = g.z / SEG, k = 0; k < 26; k++) {
    float hold = vehicles[vehicle].effort * GRIP / (fabsf(curve[i + k]) + 1e-6f), far = fmaxf(0, (i + k) * SEG - g.z);
    if (hold < safe) safe = fminf(safe, sqrtf(hold * hold + 2 * EASE * far));
  }
  return safe;
}

// tilt in g to the right; jump, use = newly pressed.
static void step(float tilt, bool jump, bool use) {
  g.time += STEP;
  bool over = g.finished > 0, walls = tracks[track].walls;
  g.steer += ((over ? clamp(-g.x / 3, -1, 1) : steering(tilt)) - g.steer) * STEER_LAG * STEP;
  bool outside = fabsf(g.x) > ROAD;
  if (outside && !g.air && !g.grass && !over) lose_level(); // leaving the road
  g.grass = !g.air && outside;
  g.boost = fmaxf(0, g.boost - STEP);
  g.shield = fmaxf(0, g.shield - STEP);
  if (use && !g.launched) launch(-g.time);
  if (use && !over) use_power();
  if (g.charge == FULL && g.power == NONE) { // coins earn a nitro
    g.power = NITRO;
    g.charge = 0;
  }
  g.choke = g.grass ? CHOKE : fmaxf(0, g.choke - STEP);

  float safe = safe_speed();
  if (over) g.speed = fmaxf(0, g.speed - 18 * STEP);
  else if (g.grass && g.speed > GRASS_SPEED) g.speed = fmaxf(GRASS_SPEED, g.speed - GRASS_DRAG * STEP);
  else if (g.speed > safe) g.speed = fmaxf(safe, g.speed - 1.5f * EASE * STEP);
  else if (!outside || g.speed < GRASS_SPEED) { // hopping along the grass gains nothing
    bool weak = g.choke > 0 && (g.speed > GRASS_SPEED || g.time < CHOKE);
    g.speed = fminf(safe, g.speed + (g.boost > 0 ? BOOST_ACCEL : weak ? ACCEL * CHOKED : ACCEL) * STEP);
  }

  int segment = g.z / SEG;
  float bend = curve[segment];
  float lift = fminf(g.speed, MAX_SPEED * MAX_SPEED / fmaxf(g.speed, 1)); // less above 60 m/s, or a faster car would fly off crests too high
  float old_climb = slope(g.z) * lift;
  g.z += g.speed * STEP;
  g.heading += bend * g.speed * STEP;
  g.x += (g.steer * STEER * fmaxf(g.speed, fminf(STEER_SLOW, g.speed * 4)) / MAX_SPEED - PUSH * bend * g.speed * g.speed / MAX_SPEED + g.kick) * STEP;
  float most = walls ? WALL - CAR : LIMIT;
  if (walls && !over && fabsf(g.x) > most) {
    if (g.time - g.scraped_at > 0.5f) lose_level(); // like leaving the road
    g.scraped_at = g.time;
    g.speed = fmaxf(fminf(g.speed, SCRAPED), g.speed - (SCRAPE + ACCEL) * STEP);
    g.kick = -sign(g.x) * 2;
  }
  g.x = clamp(g.x, -most, most);
  g.kick -= g.kick * 4 * STEP;

  if (jump && !over) g.jump_asked = JUMP_EARLY;
  float climb = slope(g.z) * lift;
  if (!g.air) {
    if (g.jump_asked > 0) {
      g.vy = fmaxf(0, climb) * 0.6f + JUMP; // off a rising road it goes higher
      g.air = true;
    } else if (g.boost == 0 && climb - old_climb < -GRAVITY * STEP) { // the road falls away faster than the car; a boost presses it down, or it would fly
      g.vy = old_climb;
      g.air = true;
    }
  }
  g.jump_asked = fmaxf(0, g.jump_asked - STEP);
  float floor = ground(g.z);
  if (g.air) {
    g.vy -= GRAVITY * STEP;
    g.flying += STEP;
    g.y += g.vy * STEP;
    if (in_tunnel(segment) && g.y > floor + HEADROOM) {
      g.y = floor + HEADROOM;
      g.vy = fminf(g.vy, 0);
    }
    if (g.y <= floor && g.vy <= climb) {
      if (climb - g.vy > 4) g.landed_at = g.time;
      g.air = false;
      if (g.flying > 1 && !over) award(BIG_AIR, 3, "BIG AIR");
      g.flying = 0;
    }
  }
  if (!g.air || g.y < floor) g.y = floor;

  int now = g.z / SEG;
  float up = g.y - floor;
  if (now > segment && up < 1.5f) {
    thing_t things[MAX_THINGS];
    int count = things_at(now, things);
    for (int i = 0; i < count; i++)
      if (solid[things[i].kind] > 0 && fabsf(things[i].x - g.x) < solid[things[i].kind] * things[i].size + CAR) bump(&things[i]);
  }
  if (now > segment && !over && !(g.taken[now] & 1) && fabsf(coin_x[now] - g.x) < 1.4f && fabsf(coin_up[now] - up) < 1.1f) {
    g.taken[now] |= 1;
    g.coins++;
    g.coin_at = g.time;
    award(COIN, 1, 0);
  }
  if (now > segment && !over && up < 1.1f)
    for (int side = 0; side < 2; side++) {
      if (!pickups[now][side] || fabsf((side ? PICKUP_X : -PICKUP_X) - g.x) >= 1.6f) continue;
      g.power = pickups[now][side]; // replaces the held one
      g.picked_at = g.time;
      g.taken[now] |= side ? 4 : 2;
    }
  if (!over) {
    rivals_attack();
    int kept = 0;
    for (int i = 0; i < g.shot_count; i++)
      if (step_shot(&g.shots[i])) g.shots[kept++] = g.shots[i];
    g.shot_count = kept;
  } else g.shot_count = 0;
  if (next_ahead(g.z, YIELD + 10) == NOBODY) g.convoy = g.x > 0 ? -1 : 1; // never swaps sides in front of the player
  for (int i = 0; i < g.rival_count; i++) step_rival(&g.rivals[i], i);
  if (!over && g.z >= finish * SEG) {
    g.finished = g.time;
    g.place = position();
    g.score += prize[g.place - 1];
  }
}

// ---- Shapes, cut off at clip_y (behind a hill) and faded by haze ----

#define HORIZON 95
#define FOCAL 220
#define CAM_H 3
#define CAR_Z 7       // the camera is this far behind the car
#define NEAR 1
#define CAR_SIZE 0.72f // of the models below, which are about 2.7 m wide

#define WHITE RGB(255, 255, 255)
#define INK RGB(32, 20, 64)
#define GOLD RGB(255, 208, 88)
#define RED RGB(255, 72, 80)
#define PINK RGB(255, 80, 168)
#define CYAN RGB(96, 240, 255)
#define HULL RGB(255, 96, 72)
#define SHELL RGB(236, 228, 255)
#define GLASS RGB(56, 88, 176)
#define GOLDEN RGB(255, 192, 48)
#define LIME RGB(120, 224, 96)
#define VIOLET RGB(184, 88, 248)
#define BLUE RGB(56, 152, 255)
#define DARK RGB(72, 60, 128)
#define TEAL RGB(40, 208, 192)
#define MAGENTA RGB(232, 40, 136)
#define WING RGB(144, 120, 208)
#define SHADOW RGB(40, 28, 84)

typedef uint32_t __attribute__((may_alias)) word_t;
typedef enum { PEAKS, HILLS, MESAS, PINES, CITY } shape_t;
typedef struct { // mountains
  int peaks, low, tall;
  shape_t shape;
  int seed, speed;
  uint16_t body, light, cap;
  int icing; // rows of cap; more than 5: snow
  uint16_t windows;
} layer_t;

typedef struct {
  uint16_t sky[6]; // from the top to the horizon
  uint16_t haze, grass[2], tar[2], edge[2], glow[4];
  layer_t layers[2];
  void (*heavens)(void);        // painted into the sky once
  void (*passing)(float now);   // moves in the sky, behind the mountains
  void (*signal)(float x, float y, uint16_t lit, float now); // a start light that belongs to the world; lit = the colour it glows in, 0 = still dark
  uint16_t signal_color;
  uint8_t signal_led[3];
} look_t;
static const look_t *look; // set by paint_sky()

static int clip_y = LCD_H;
static int haze; // 0..32

static uint16_t fade(uint16_t color) { return haze ? mix(color, look->haze, haze) : color; }

static void span(float from, float to, int y, uint16_t color) {
  int x = nearest(fmaxf(0, from)), n = nearest(fminf(LCD_W, to)) - x;
  if (n <= 0 || y < 0 || y >= clip_y) return;
  uint16_t *p = &fb[y][x];
  if (x & 1) *p++ = color, n--;
  for (; n >= 2; n -= 2, p += 2) *(word_t *)p = color * 0x10001u; // most of a frame is spent here
  if (n) *p = color;
}

static void box(float x, float y, float w, float h, uint16_t color) {
  color = fade(color);
  int top = nearest(y), end = nearest(y + h);
  if (end <= top) end = top + 1;
  if (end > clip_y) end = clip_y;
  for (int r = top > 0 ? top : 0; r < end; r++) span(x, fmaxf(x + w, x + 1), r, color);
}

// from, to: the part to fill, -1 = top, 1 = bottom.
static void oval_part(float cx, float cy, float rx, float ry, uint16_t color, int from, int to) {
  color = fade(color);
  int y = nearest(cy + ry * from), end = nearest(cy + ry * to);
  if (end > clip_y) end = clip_y;
  for (y = y > 0 ? y : 0; y < end; y++) {
    float d = (y + 0.5f - cy) / ry, w = rx * sqrtf(fmaxf(0, 1 - d * d));
    span(cx - w, cx + w, y, color);
  }
}
static void oval(float cx, float cy, float rx, float ry, uint16_t color) { oval_part(cx, cy, rx, ry, color, -1, 1); }
static void dome(float cx, float base, float rx, float ry, uint16_t color) { oval_part(cx, base, rx, ry, color, -1, 0); }

// Rounded box.
static void pill(float x, float y, float w, float h, float r, uint16_t color) {
  color = fade(color);
  int row = nearest(y), end = nearest(y + h);
  if (end > clip_y) end = clip_y;
  for (row = row > 0 ? row : 0; row < end; row++) {
    float d = fmaxf(0, fmaxf(y + r - row - 0.5f, row + 0.5f - (y + h - r))), cut = r - sqrtf(fmaxf(0, r * r - d * d));
    span(x + cut, x + w - cut, row, color);
  }
}

// Filled polygon without dents across, x, y pairs.
static void fill_poly(uint16_t color, const float *p, int count) {
  color = fade(color);
  float top = clip_y, bottom = 0;
  for (int i = 1; i < count; i += 2) {
    top = fminf(top, p[i]);
    bottom = fmaxf(bottom, p[i]);
  }
  int y = nearest(fmaxf(0, top)), end = nearest(fminf(clip_y, bottom));
  for (; y < end; y++) {
    float a = LCD_W, b = 0, m = y + 0.5f;
    for (int i = 0; i < count; i += 2) {
      int j = i + 2 < count ? i + 2 : 0;
      float y1 = p[i + 1], y2 = p[j + 1];
      if ((y1 <= m) == (y2 <= m)) continue;
      float x = p[i] + (m - y1) * (p[j] - p[i]) / (y2 - y1);
      a = fminf(a, x);
      b = fmaxf(b, x);
    }
    span(a, b, y, color);
  }
}
#define POLY(color, ...) fill_poly(color, (const float[]){__VA_ARGS__}, sizeof((const float[]){__VA_ARGS__}) / sizeof(float))

#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))
#define BOTH(e) for (int e = -1; e <= 1; e += 2) // left and right

static void text(int x, int y, int scale, uint16_t color, const char *s) {
  const int off[][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {scale, scale + 1}};
  for (int i = 0; i < 5; i++) lcd_text_big(x + off[i][0], y + off[i][1], scale, INK, s);
  lcd_text_big(x, y, scale, color, s);
}
static void centered(int y, int scale, uint16_t color, const char *s) { text(160 - (int)strlen(s) * 9 * scale / 2, y, scale, color, s); }

// ---- Map on the title: the track from above in the top right corner, north is up ----

#define MAP_DOTS 130

static void draw_map(void) {
  static float at[MAP_DOTS][2];
  float left = INFINITY, right = -INFINITY, top = -INFINITY, bottom = INFINITY;
  for (int i = 0; i < MAP_DOTS; i++) {
    map_at(i / (MAP_DOTS - 1.0f), at[i]);
    left = fminf(left, at[i][0]), right = fmaxf(right, at[i][0]);
    bottom = fminf(bottom, at[i][1]), top = fmaxf(top, at[i][1]);
  }
  float scale = fminf(46 / (right - left), 70 / (top - bottom));
  for (int size = 5; size >= 2; size -= 3)
    for (int i = 0; i < MAP_DOTS; i++)
      box(313 + (at[i][0] - right) * scale - size / 2.0f, 7 + (top - at[i][1]) * scale - size / 2.0f, size, size, size == 5 ? INK : WHITE);
  box(311 + (at[0][0] - right) * scale, 5 + (top - at[0][1]) * scale, 4, 4, PINK); // start line
}

// ---- Mountains: two layers that slide as the road turns ----

#define RING 640 // px until a layer repeats
static uint8_t tops[2][RING];

static void raise_mountains(const layer_t *l, uint8_t *to) {
  for (int x = 0; x < RING; x++) {
    float top = l->low;
    for (int k = 0; k < l->peaks; k++) {
      uint32_t h = hash(l->seed + k);
      float middle = k * (float)RING / l->peaks + h % 24, high = l->tall * (0.55f + (h >> 8 & 15) / 33.0f);
      float d = fabsf(fmodf(x - middle + RING * 1.5f, RING) - RING / 2);
      if (l->shape == CITY) { // towers side by side
        if (d < 6 + (h & 7)) top = fmaxf(top, l->low + high);
        continue;
      }
      float wide = high * (l->shape == HILLS ? 1.9f : l->shape == MESAS ? 1.3f : 1.05f);
      float part = l->shape == HILLS ? cosf(d / wide * PI) / 2 + 0.5f : l->shape == MESAS ? fminf(1, (1 - d / wide) * 2.5f) : 1 - d / wide;
      if (d < wide) top = fmaxf(top, l->low + high * part);
    }
    if (l->shape == PINES) top += 7 - abs(x % 8 - 4) * 1.6f + (hash(x >> 3) & 3);
    to[x] = nearest(top);
  }
}

static void draw_mountains(int bottom) {
  if (bottom > HORIZON + 1) bottom = HORIZON + 1;
  for (int n = 0; n < 2; n++) {
    const layer_t *l = &look->layers[n];
    int at = (below(l->speed * g.heading) % RING + RING) % RING;
    for (int x = 0; x < LCD_W; x++, at = (at + 1) % RING) {
      int top = tops[n][at], y = HORIZON - top;
      uint16_t color = tops[n][(at + 2) % RING] > top ? l->body : l->light; // lit by the suns on the right
      int cap = l->icing > 5 ? HORIZON - 36 - abs(at % 12 - 6) : y + l->icing; // icing drips down to a fixed height
      for (; y < bottom && y < cap; y++) fb[y][x] = l->cap;
      bool windows = l->windows && at % 4 < 2;
      for (; y < bottom; y++) fb[y][x] = windows && y % 5 < 2 && hash((at >> 2) * 131 + y) % 3 == 0 ? l->windows : color;
    }
  }
}

// ---- Things beside the road: x, y = foot on the screen, s = px per metre ----

// Faceted crystal: dark left face, light right face. lean moves the tip, all in pixels.
static void shard(float x, float y, float w, float h, float lean, uint16_t color) {
  float shoulder = y - h * 0.72f, sx = x + lean * 0.72f, tip = y - h;
  POLY(mix(color, INK, 12), x - w * 0.7f, y, sx - w, shoulder, x + lean, tip, sx + w, shoulder, x + w * 0.7f, y);
  POLY(color, x + w * 0.1f, y, sx - w * 0.1f, shoulder, x + lean, tip, sx + w, shoulder, x + w * 0.7f, y);
  POLY(mix(color, WHITE, 16), sx - w * 0.1f, shoulder, x + lean, tip, sx + w, shoulder);
}

static void draw_crowd(const thing_t *t, float x, float y, float s, int i, float now) { // slim aliens with light sticks behind a barrier
  static const uint16_t skins[] = {RGB(120, 216, 176), RGB(176, 144, 240), RGB(240, 152, 168), RGB(128, 184, 240)};
  for (int k = 2; k >= 0; k--) {
    uint32_t h = hash(i * 8 + k + (t->x > 0 ? 4 : 0));
    uint16_t skin = skins[h & 3];
    float cx = x + (k - 1) * s * 1.1f, foot = y - fabsf(sinf(now * 5 + (h & 7))) * s * 0.2f, tall = 1.6f + (h >> 4 & 3) * 0.12f;
    float wave = sinf(now * 6 + (h & 7)) * 0.25f, hand = cx + s * (0.45f + wave * 0.4f), high = foot - s * (tall + 0.35f);
    if (s > 4) {
      POLY(skin, cx + s * 0.1f, foot - s * 1, cx + s * 0.2f, foot - s * 1.1f, hand + s * 0.05f, high, hand - s * 0.05f, high);
      POLY(look->glow[h >> 6 & 3], hand - s * 0.05f, high, hand + s * 0.05f, high, hand + s * (0.07f + wave), high - s * 0.6f, hand + s * (wave - 0.07f), high - s * 0.6f);
    }
    POLY(RGB(64, 48, 120), cx - s * 0.18f, foot, cx + s * 0.18f, foot, cx + s * 0.27f, foot - s * 1.15f, cx - s * 0.27f, foot - s * 1.15f);
    oval(cx, foot - s * tall, s * 0.32f, s * 0.36f, skin);
    if (s > 4) pill(cx - s * 0.27f, foot - s * (tall + 0.1f), s * 0.54f, s * 0.2f, s * 0.1f, INK); // visor
  }
  box(x - s * 1.8f, y - s * 0.7f, s * 3.6f, s * 0.7f, INK);
  box(x - s * 1.8f, y - s * 0.6f, s * 3.6f, s * 0.14f, look->glow[t->look]);
}

static void draw_gate(bool last, float x, float y, float s) {
  float w = s * (ROAD + 1.2f), top = y - s * 6.4f, wide = w * 2 - s * 1.2f;
  uint16_t light = last ? PINK : CYAN;
  BOTH(e) {
    POLY(e < 0 ? INK : RGB(88, 72, 152), x + e * w, y, x + e * (w + s * 1.1f), y, x + e * (w + s * 0.3f), top, x + e * (w - s * 0.5f), top);
    POLY(light, x + e * (w + s * 0.1f), y, x + e * (w + s * 0.35f), y, x + e * (w - s * 0.2f), top, x + e * (w - s * 0.4f), top);
  }
  POLY(INK, x - w - s * 0.9f, top - s * 0.4f, x + w + s * 0.9f, top - s * 0.4f, x + w - s * 0.2f, top + s * 1.4f, x - w + s * 0.2f, top + s * 1.4f);
  box(x - w - s * 0.5f, top - s * 0.4f, w * 2 + s, s * 0.2f, light);
  if (last)
    for (int k = 0; k < 20; k++) box(x - w + s * 0.6f + k * wide / 20, top + s * (k & 1 ? 0.1f : 0.55f), wide / 20, s * 0.45f, WHITE);
  else
    for (int k = 0; k < 7; k++) {
      float cx = x + (k - 3) * s * 1.3f;
      POLY(k % 3 ? RGB(120, 96, 200) : GOLD, cx - s * 0.4f, top + s, cx, top + s * 0.1f, cx + s * 0.4f, top + s);
    }
}

static void draw_bridge(float x, float y, float s) { // the track crosses itself up there
  uint16_t stone = RGB(128, 104, 148), dark = mix(stone, INK, 14);
  float w = s * (ROAD + 2), top = y - s * 8.4f, under = y - s * 6;
  BOTH(e) {
    float a = x + e * w, b = x + e * (w + s * 34);
    box(fminf(a, b), top, fabsf(b - a), y - top, dark);
    POLY(stone, a, y, a + e * s * 1.4f, y, a + e * s * 1.4f, top, a, top);
    POLY(stone, a, under - s * 0.2f, a, y - s * 3.4f, x + e * (w - s * 2.2f), under - s * 0.2f);
  }
  box(x - w, top, w * 2, under - top, stone);
  box(x - w, under - s * 0.35f, w * 2, s * 0.35f, dark);
  for (int k = -16; k < 16; k++) box(x + k * s * 1.25f, top - s * 0.5f, s * 1.27f, s * 0.5f, look->edge[k & 1 ? 0 : 1]);
}

static void draw_thing(const thing_t *t, float x, float y, float s, int i, float now) {
  uint16_t color = look->glow[t->look];
  bool detail = s * t->size > 4;
  int in = t->x < 0 ? 1 : -1; // towards the road
  x += t->x * s;
  s *= t->size;
  switch (t->kind) {
    case CRYSTAL:
      shard(x - s * 0.55f, y, s * 0.28f, s * 1.3f, -s * 0.4f, color);
      shard(x + s * 0.6f, y, s * 0.26f, s * 1, s * 0.35f, color);
      shard(x, y, s * 0.42f, s * 2.3f, s * 0.12f, color);
      break;
    case PALM: { // bent trunk, drooping blades with glowing tips
      static const float blades[][2] = {{-2, 1.1f}, {2, 1.1f}, {-1.9f, 0}, {1.9f, 0}, {-1, -0.9f}, {1, -0.9f}};
      float knee = x + in * s * 0.3f, top = y - s * 4.6f, tx = x + in * s * 0.9f, sway = sinf(now * 1.5f + i) * s * 0.08f;
      uint16_t bark = RGB(96, 56, 136), leaf = t->look & 1 ? RGB(232, 72, 144) : RGB(255, 128, 80);
      POLY(bark, x - s * 0.3f, y, x + s * 0.3f, y, knee + s * 0.17f, y - s * 2.6f, knee - s * 0.17f, y - s * 2.6f);
      POLY(bark, knee - s * 0.17f, y - s * 2.6f, knee + s * 0.17f, y - s * 2.6f, tx + s * 0.1f, top, tx - s * 0.1f, top);
      for (int k = 0; k < COUNT(blades); k++) {
        float dx = blades[k][0], dy = blades[k][1], ex = tx + dx * s + sway, ey = top + dy * s, mx = tx + dx * s * 0.5f, my = top + (dy * 0.35f - 0.55f) * s;
        POLY(dx < 0 ? mix(leaf, INK, 10) : leaf, tx, top, mx, my - s * 0.12f, ex, ey, mx, my + s * 0.42f);
        if (detail) oval(ex, ey, s * 0.13f, s * 0.13f, CYAN);
      }
      break;
    }
    case ROCK: { // hovers above its shadow
      float base = y - s * (2.2f + sinf(now * 1.2f + i) * 0.12f);
      uint16_t stone = RGB(132, 88, 176);
      oval(x, y, s * 1.2f, s * 0.15f, mix(look->grass[1], INK, 12));
      POLY(mix(stone, INK, 14), x - s * 1.7f, base, x + s * 1.7f, base, x + s * 0.7f, base + s * 1.1f, x + s * 0.1f, base + s * 1.8f, x - s * 0.8f, base + s * 0.9f);
      POLY(stone, x + s * 0.1f, base, x + s * 1.7f, base, x + s * 0.7f, base + s * 1.1f, x + s * 0.1f, base + s * 1.8f);
      POLY(look->grass[0], x - s * 1.7f, base, x - s * 1.1f, base - s * 0.35f, x + s * 1.2f, base - s * 0.35f, x + s * 1.7f, base);
      shard(x + s * 0.5f, base - s * 0.3f, s * 0.24f, s * 1.2f, s * 0.15f, color);
      shard(x - s * 0.4f, base - s * 0.3f, s * 0.18f, s * 0.8f, -s * 0.15f, color);
      break;
    }
    case METEOR: { // hovers, hot inside
      float cy = y - s * (2.4f + sinf(now * 1.1f + i) * 0.15f);
      uint16_t stone = RGB(124, 116, 140);
      oval(x, y, s * 1.2f, s * 0.15f, mix(look->grass[1], INK, 12));
      POLY(mix(stone, INK, 14), x - s * 1.5f, cy + s * 0.1f, x - s * 0.9f, cy - s * 1.1f, x + s * 0.3f, cy - s * 1.4f, x + s * 1.4f, cy - s * 0.5f, x + s * 1.2f, cy + s * 0.7f, x - s * 0.1f, cy + s * 1.3f);
      POLY(stone, x - s * 0.1f, cy - s * 0.2f, x + s * 0.3f, cy - s * 1.4f, x + s * 1.4f, cy - s * 0.5f, x + s * 1.2f, cy + s * 0.7f, x - s * 0.1f, cy + s * 1.3f);
      if (!detail) break;
      POLY(color, x - s * 1.1f, cy - s * 0.2f, x - s * 0.1f, cy - s * 0.3f, x - s * 0.1f, cy - s * 0.1f, x - s * 0.9f, cy + s * 0.1f);
      POLY(color, x - s * 0.1f, cy - s * 0.3f, x + s * 0.7f, cy + s * 0.5f, x + s * 0.6f, cy + s * 0.65f, x - s * 0.1f, cy - s * 0.05f);
      break;
    }
    case HABITAT: { // a garden under glass
      static const float trees[][2] = {{-1.2f, 1}, {0.1f, 1.6f}, {1.2f, 0.9f}};
      dome(x, y - s * 0.4f, s * 2.4f, s * 2.3f, RGB(72, 168, 184));
      for (int k = 0; k < 3; k++) dome(x + trees[k][0] * s, y - s * 0.4f, s * 0.75f, trees[k][1] * s, k ? RGB(72, 200, 128) : RGB(48, 160, 112));
      POLY(WHITE, x + s * 0.7f, y - s * 2.2f, x + s * 1.1f, y - s * 2, x + s * 1.9f, y - s * 0.9f, x + s * 1.7f, y - s * 0.9f);
      box(x - s * 2.6f, y - s * 0.45f, s * 5.2f, s * 0.45f, RGB(96, 104, 132));
      box(x - s * 2.6f, y - s * 0.45f, s * 5.2f, s * 0.12f, color);
      break;
    }
    case MONOLITH: { // dark slab with lit signs
      static const float signs[][2] = {{1.6f, 0.4f}, {1.3f, 0.2f}, {1, 0.4f}, {0.7f, 0.3f}};
      POLY(RGB(52, 56, 84), x - s * 0.5f, y, x + s * 0.2f, y, x + s * 0.2f, y - s * 2.1f, x - s * 0.5f, y - s * 1.9f);
      POLY(RGB(108, 116, 148), x + s * 0.2f, y, x + s * 0.5f, y, x + s * 0.5f, y - s * 1.95f, x + s * 0.2f, y - s * 2.1f);
      for (int k = 0; k < 4; k++) box(x - s * 0.36f, y - signs[k][0] * s, signs[k][1] * s, s * 0.1f, color);
      break;
    }
    case PROBE: { // a landed one, with solar wings
      uint16_t steel = RGB(208, 216, 228);
      BOTH(e) {
        POLY(INK, x + e * s * 0.55f - s * 0.05f, y, x + e * s * 0.55f + s * 0.05f, y, x + e * s * 0.2f + s * 0.05f, y - s * 0.7f, x + e * s * 0.2f - s * 0.05f, y - s * 0.7f);
        box(x + (e < 0 ? -1.15f : 0.4f) * s, y - s * 1.15f, s * 0.75f, s * 0.4f, RGB(48, 96, 200));
      }
      box(x - s * 0.36f, y - s * 1.35f, s * 0.72f, s * 0.75f, RGB(224, 160, 64));
      box(x + s * 0.05f, y - s * 1.35f, s * 0.31f, s * 0.75f, GOLD);
      dome(x, y - s * 1.35f, s * 0.4f, s * 0.3f, steel);
      box(x - s * 0.04f, y - s * 2, s * 0.08f, s * 0.5f, steel);
      oval(x, y - s * 2, s * 0.12f, s * 0.12f, color);
      break;
    }
    case CRATER:
      if (s < 3) break;
      oval(x, y, s * 1.1f, s * 0.2f, RGB(224, 230, 236));
      oval(x, y + s * 0.02f, s * 0.85f, s * 0.13f, RGB(100, 108, 132));
      break;
    case BLOSSOM: { // knotted trunk under a cloud of petals
      static const float tufts[][3] = {{-1.3f, 3, 1.1f}, {1.5f, 2.9f, 1.1f}, {0.2f, 3.3f, 1.5f}, {0.9f, 4.1f, 1.1f}, {-0.5f, 4.2f, 1}};
      uint16_t petal = t->look & 1 ? RGB(255, 144, 184) : RGB(255, 184, 208);
      float tx = x + in * s * 0.7f;
      POLY(RGB(104, 64, 88), x - s * 0.32f, y, x + s * 0.32f, y, tx + s * 0.14f, y - s * 3, tx - s * 0.14f, y - s * 3);
      for (int k = 0; k < COUNT(tufts); k++) {
        float cx = x + (in * 0.4f + tufts[k][0]) * s, dy = tufts[k][1], w = tufts[k][2];
        oval(cx, y - dy * s, w * s, w * s * 0.7f, mix(petal, INK, 8));
        oval(cx + w * s * 0.15f, y - (dy + w * 0.14f) * s, w * s * 0.8f, w * s * 0.5f, petal);
      }
      break;
    }
    case ARCH: { // a floating stone gate
      float base = y - s * (0.6f + sinf(now * 1.2f + i) * 0.12f);
      uint16_t stone = RGB(216, 84, 92), dark = mix(stone, INK, 13);
      oval(x, y, s * 2, s * 0.16f, mix(look->grass[1], INK, 12));
      BOTH(e) {
        float foot = x + e * 1.3f * s, head = x + e * 1.3f * s * 0.92f;
        POLY(e < 0 ? dark : stone, foot - s * 0.24f, base, foot + s * 0.24f, base, head + s * 0.2f, base - s * 3.8f, head - s * 0.2f, base - s * 3.8f);
        box(foot - s * 0.24f, base - s * 0.12f, s * 0.48f, s * 0.14f, GOLD);
      }
      box(x - s * 1.6f, base - s * 3, s * 3.2f, s * 0.3f, dark);
      POLY(stone, x - s * 2.3f, base - s * 4.4f, x + s * 2.3f, base - s * 4.4f, x + s * 1.9f, base - s * 3.7f, x - s * 1.9f, base - s * 3.7f);
      POLY(RGB(255, 200, 176), x - s * 2.3f, base - s * 4.4f, x, base - s * 4.25f, x + s * 2.3f, base - s * 4.4f, x + s * 2.2f, base - s * 4.15f, x - s * 2.2f, base - s * 4.15f);
      break;
    }
    case LANTERN: { // stone, with a light inside
      uint16_t stone = RGB(136, 128, 152);
      POLY(mix(stone, INK, 10), x - s * 0.5f, y, x + s * 0.5f, y, x + s * 0.18f, y - s * 0.7f, x - s * 0.18f, y - s * 0.7f);
      box(x - s * 0.36f, y - s * 1.35f, s * 0.72f, s * 0.65f, stone);
      box(x - s * 0.22f, y - s * 1.22f, s * 0.44f, s * 0.4f, GOLD);
      POLY(mix(stone, INK, 14), x - s * 0.75f, y - s * 1.3f, x + s * 0.75f, y - s * 1.3f, x, y - s * 1.95f);
      break;
    }
    case BRIDGE: draw_bridge(x, y, s); break;
    case AMBER: { // tall, with flat crowns one above the other
      static const float crowns[][2] = {{2.6f, 1.9f}, {4, 1.5f}, {5.3f, 1}};
      uint16_t leaf = t->look & 1 ? RGB(248, 144, 48) : RGB(255, 184, 56);
      POLY(RGB(120, 72, 64), x - s * 0.26f, y, x + s * 0.26f, y, x + s * 0.1f, y - s * 5.6f, x - s * 0.1f, y - s * 5.6f);
      for (int k = 0; k < 3; k++) {
        float h = y - crowns[k][0] * s, w = crowns[k][1] * s;
        POLY(mix(leaf, INK, 9), x - w, h, x - w * 0.6f, h - s * 0.9f, x + w * 0.6f, h - s * 0.9f, x + w, h, x + w * 0.3f, h + s * 0.35f, x - w * 0.5f, h + s * 0.3f);
        POLY(leaf, x, h, x + w * 0.1f, h - s * 0.9f, x + w * 0.6f, h - s * 0.9f, x + w, h, x + w * 0.3f, h + s * 0.35f);
      }
      break;
    }
    case SPIRE: { // stones that hang in line, light between them
      uint16_t stone = RGB(216, 176, 136);
      box(x - s * 0.1f, y - s * 5.4f, s * 0.2f, s * 5.4f, look->glow[0]);
      for (int k = 0; k < 4; k++) {
        float w = (0.9f - k * 0.18f) * s, foot = y - s * (k * 1.45f + sinf(now * 1.4f + i + k) * 0.08f), high = foot - s * 1.15f;
        POLY(mix(stone, INK, 12), x - w, foot, x + w, foot, x + w * 0.84f, high, x - w * 0.84f, high);
        POLY(stone, x + w * 0.1f, foot, x + w, foot, x + w * 0.84f, high, x + w * 0.1f, high);
      }
      break;
    }
    case COLUMN: { // of a ruin, broken off at some height
      static const float heights[] = {2.2f, 3.2f, 1.5f, 2.7f};
      uint16_t stone = RGB(232, 200, 160);
      float top = y - heights[t->look] * s;
      box(x - s * 0.62f, y - s * 0.35f, s * 1.24f, s * 0.35f, mix(stone, INK, 8));
      POLY(mix(stone, INK, 12), x - s * 0.42f, y - s * 0.35f, x + s * 0.42f, y - s * 0.35f, x + s * 0.38f, top + s * 0.1f, x + s * 0.05f, top - s * 0.25f, x - s * 0.38f, top + s * 0.3f);
      POLY(stone, x + s * 0.05f, y - s * 0.35f, x + s * 0.42f, y - s * 0.35f, x + s * 0.38f, top + s * 0.1f, x + s * 0.05f, top - s * 0.25f);
      box(x - s * 0.46f, y - s * 1.1f, s * 0.92f, s * 0.16f, look->glow[0]);
      break;
    }
    case TOWER: { // stands in the water
      static const uint16_t walls[] = {RGB(48, 40, 112), RGB(40, 56, 120), RGB(72, 40, 112)};
      uint32_t h = hash(i + 31);
      float high = s * (8 + h % 9), w = s * 1.9f, top = y - high;
      uint16_t wall = walls[h % 3];
      box(x - w, top, w * 2, high, mix(wall, INK, 14));
      box(x - w * 0.2f, top, w * 1.2f, high, wall);
      box(x - w, top - s * 0.25f, w * 2, s * 0.3f, color);
      for (int row = 0; detail && row < 7; row++)
        for (int k = 0; k < 4; k++)
          if (hash(h + row * 4 + k) % 3) box(x + (k - 1.65f) * w * 0.48f, top + s * (0.9f + row * 1.15f), w * 0.26f, s * 0.5f, row & 1 ? RGB(255, 208, 120) : RGB(152, 224, 255));
      box(x - w, y, w * 2, s * 0.4f, mix(color, look->grass[0], 18));
      break;
    }
    case YACHT: {
      float sea = y + sinf(now * 1.6f + i) * s * 0.1f;
      box(x - s * 2, sea + s * 0.1f, s * 4, s * 0.25f, mix(color, look->grass[0], 16));
      POLY(RGB(216, 216, 248), x - s * 2.6f, sea - s * 1, x + s * 2.3f, sea - s * 1, x + s * 1.7f, sea, x - s * 1.8f, sea);
      box(x - s * 2.3f, sea - s * 0.85f, s * 4.4f, s * 0.16f, color);
      POLY(RGB(120, 112, 184), x - s * 0.9f, sea - s * 1, x - s * 0.5f, sea - s * 1.8f, x + s * 1.2f, sea - s * 1.8f, x + s * 1.6f, sea - s * 1);
      box(x - s * 0.4f, sea - s * 1.6f, s * 1.5f, s * 0.3f, GOLD);
      break;
    }
    case GLINT: // light on the water
      box(x - s * 0.9f, y, s * 1.8f, s * 0.07f, mix(color, look->grass[0], 14));
      box(x - s * 0.4f, y - s * 0.2f, s * 1.1f, s * 0.07f, mix(color, look->grass[0], 20));
      break;
    case LAMP: { // leans over the road
      float top = y - s * 5;
      POLY(RGB(112, 104, 168), x - s * 0.1f, y, x + s * 0.1f, y, x + s * 0.06f, top, x - s * 0.06f, top);
      POLY(RGB(112, 104, 168), x, top - s * 0.08f, x + in * s * 1.5f, top - s * 0.35f, x + in * s * 1.5f, top - s * 0.15f, x, top + s * 0.12f);
      oval(x + in * s * 1.6f, top - s * 0.15f, s * 0.4f, s * 0.2f, i / 12 & 1 ? CYAN : PINK);
      break;
    }
    case PINE: {
      static const float layers[][2] = {{0.6f, 1.5f}, {1.9f, 1.15f}, {3.1f, 0.75f}};
      uint16_t leaf = t->look & 1 ? RGB(36, 96, 84) : RGB(48, 116, 92);
      box(x - s * 0.16f, y - s * 0.8f, s * 0.32f, s * 0.8f, RGB(72, 56, 72));
      for (int k = 0; k < 3; k++) {
        float up = layers[k][0], w = layers[k][1] * s;
        POLY(mix(leaf, INK, 13), x - w, y - up * s, x, y - (up + 2.1f) * s, x + w, y - up * s, x, y - (up - 0.25f) * s);
        POLY(leaf, x, y - (up - 0.25f) * s, x, y - (up + 2.1f) * s, x + w, y - up * s);
      }
      break;
    }
    case COIL: { // draws the lightning, a spark climbs it
      float high = y - s * 5.2f;
      uint16_t steel = RGB(136, 152, 176);
      BOTH(e) POLY(e < 0 ? mix(steel, INK, 12) : steel, x + e * s * 0.9f - s * 0.1f, y, x + e * s * 0.9f + s * 0.1f, y, x + e * s * 0.15f + s * 0.06f, high, x + e * s * 0.15f - s * 0.06f, high);
      for (float k = 0.25f; k < 1; k += 0.25f) box(x - s * (0.95f - k * 0.8f), y - s * 5.2f * k, s * (1.9f - k * 1.6f), s * 0.12f, steel);
      oval(x, high, s * 0.5f, s * 0.5f, mix(color, INK, 10));
      oval(x, high, s * 0.32f, s * 0.32f, WHITE);
      if (detail) oval(x, y - s * 5 * fmodf(now * 0.9f + i * 0.37f, 1), s * 0.22f, s * 0.22f, color);
      break;
    }
    case BOULDER: { // moss on top
      uint16_t stone = RGB(108, 120, 140);
      POLY(mix(stone, INK, 13), x - s * 0.95f, y, x - s * 0.8f, y - s * 0.75f, x - s * 0.1f, y - s * 1.25f, x + s * 0.7f, y - s * 0.95f, x + s * 1, y);
      POLY(stone, x + s * 0.05f, y, x - s * 0.1f, y - s * 1.25f, x + s * 0.7f, y - s * 0.95f, x + s * 1, y);
      POLY(RGB(88, 160, 112), x - s * 0.8f, y - s * 0.75f, x - s * 0.1f, y - s * 1.25f, x + s * 0.7f, y - s * 0.95f, x + s * 0.1f, y - s * 0.85f);
      break;
    }
    case REED: {
      static const float stems[][2] = {{-0.25f, 0.7f}, {0, 1.1f}, {0.25f, 0.85f}};
      if (s < 3) break;
      for (int k = 0; k < 3; k++) {
        float foot = x + stems[k][0] * s * 0.6f, tip = x + stems[k][0] * s * 1.5f, high = y - stems[k][1] * s;
        POLY(RGB(24, 104, 120), foot - s * 0.05f, y, foot + s * 0.05f, y, tip, high);
        oval(tip, high, s * 0.08f, s * 0.12f, color);
      }
      break;
    }
    case PYLON:
      POLY(INK, x - s * 0.16f, y, x + s * 0.16f, y, x + s * 0.08f, y - s * 0.8f, x - s * 0.08f, y - s * 0.8f);
      box(x - s * 0.08f, y - s * 0.8f, s * 0.16f, s * 0.35f, i >> 2 & 1 ? CYAN : PINK);
      break;
    case ARROW: { // floating light sign on the outside, points inwards
      POLY(INK, x - s * 1.1f, y - s * 2.1f, x + s * 1.1f, y - s * 2.1f, x + s * 0.95f, y - s * 0.8f, x - s * 0.95f, y - s * 0.8f);
      for (int k = 0; k < 2; k++) {
        float a = x + in * s * (k ? 0.35f : -0.45f), w = in * s * 0.35f;
        POLY(GOLD, a - w, y - s * 1.95f, a, y - s * 1.95f, a + w, y - s * 1.45f, a, y - s * 1.45f);
        POLY(GOLD, a, y - s * 1.45f, a + w, y - s * 1.45f, a, y - s * 0.95f, a - w, y - s * 0.95f);
      }
      break;
    }
    case CROWD: draw_crowd(t, x, y, s, i, now); break;
    case GATE: draw_gate(t->look, x, y, s);
  }
}

// ---- What passes in the sky: small, so that it costs little to send ----

// One flight in each stretch of `every` seconds: how far it is (0..1) and a number to vary it. False while the sky is empty.
static bool flight_at(float now, float every, float seconds, float *t, uint32_t *h) {
  int n = below(now / every);
  *h = hash(n + 60);
  *t = (now - n * every) / seconds;
  return *t < 1;
}

static void shooting_star(float now) {
  float t;
  uint32_t h;
  if (!flight_at(now, 2.6f, 0.7f, &t, &h)) return;
  int dir = h & 1 ? 1 : -1;
  float length = 36 * sinf(t * PI); // the tail grows, then burns out
  float x = 50 + (h >> 4) % 220 + dir * t * 90, y = 16 + (h >> 12) % 24 + t * 34;
  for (int k = 0; k < length; k++) {
    int px = nearest(x - dir * k), py = nearest(y - k * 0.38f), glow = 32 * (1 - k / length);
    for (int row = py; row < py + (k < 8 ? 2 : 1); row++)
      if (px >= 0 && px < LCD_W && row >= 0 && row < clip_y) fb[row][px] = mix(fb[row][px], WHITE, glow);
  }
}

// Where a slow flyer is on its way across the screen, and its direction.
static bool crossing(float now, float every, float seconds, float wide, float *x, float *y, int *dir) {
  float t;
  uint32_t h;
  if (!flight_at(now, every, seconds, &t, &h)) return false;
  *dir = h & 1 ? 1 : -1;
  *x = 160 + *dir * (t - 0.5f) * (LCD_W + wide * 2);
  *y = 32 + (h >> 4) % 14;
  return true;
}

// Winged creatures in a V.
static void flock(float now, uint16_t color) {
  static const int8_t places[][2] = {{0, 0}, {15, -7}, {15, 7}, {30, -13}, {30, 14}}; // behind, beside
  float x, y;
  int dir;
  if (!crossing(now, 11, 8, 50, &x, &y, &dir)) return;
  for (int k = 0; k < COUNT(places); k++) {
    int back = places[k][0], side = places[k][1];
    float cx = x - dir * back, cy = y + side + sinf(now * 2 + back) * 1.5f, tip = cy - 1 - sinf(now * 6 + back * 0.4f + side) * 5, bent = (cy + tip) / 2;
    BOTH(e) POLY(e == dir ? color : mix(color, INK, 10), cx, cy - 1, cx + e * 4, bent - 2, cx + e * 9, tip, cx + e * 4, bent + 1, cx, cy + 2);
    box(cx - 1 + dir, cy - 1, 3, 3, color);
  }
}

// A long creature that swims through the air.
static void sky_serpent(float now) {
  float x, y;
  int dir;
  if (!crossing(now, 13, 10, 80, &x, &y, &dir)) return;
  for (int k = 19; k >= 0; k--) {
    float cx = x - dir * k * 3.4f, cy = y + sinf(now * 3 - k * 0.42f) * 6, r = k < 2 ? 4 : 4.2f - k * 0.17f;
    if (k % 4 == 2) POLY(GOLD, cx - 3, cy, cx + 3, cy, cx - dir * 4, cy - r - 4); // fins
    oval(cx, cy, r, r, RGB(232, 88, 112));
    oval(cx, cy + r * 0.4f, r * 0.7f, r * 0.5f, RGB(255, 200, 168));
    if (k == 0) box(cx + dir - 1, cy - 2, 2, 2, INK);
  }
}

// A wedge-shaped star cruiser led by two fighters.
static void cruiser(float now) {
  static const int8_t fighters[][2] = {{40, -14}, {58, -5}};
  float x, y;
  int dir;
  if (!crossing(now, 14, 11, 70, &x, &y, &dir)) return;
  float cy = y + 4 + sinf(now * 0.9f);
  uint16_t light = RGB(216, 224, 232), steel = RGB(148, 160, 180), dark = RGB(84, 92, 120);
#define AT(a, b) x + dir * (a), cy + (b) // written flying to the right
  for (int k = 0; k < 3; k++) { // engines
    float up = (k - 1) * 3.5f, length = 9 + sinf(now * 20 + k * 2) * 2;
    POLY(RGB(72, 200, 255), AT(-35, up - 1.5f), AT(-35, up + 1.5f), AT(-35 - length, up));
    box(x - dir * 36 - 1, cy + up - 1, 2, 2, WHITE);
  }
  POLY(steel, AT(-30, -5), AT(-27, -11), AT(-8, -8), AT(4, -4)); // decks
  POLY(dark, AT(-26, -10), AT(-24, -16), AT(-17, -16), AT(-16, -9)); // the bridge on its tower
  POLY(light, AT(-28, -19), AT(-13, -18), AT(-14, -15), AT(-28, -15));
  box(x + dir * -20 - 6, cy - 17, 12, 1, CYAN);
  POLY(light, AT(-35, -6), AT(44, 1), AT(-35, 1));
  POLY(dark, AT(-35, 1), AT(44, 1), AT(-22, 8), AT(-35, 6));
#undef AT
  for (int k = 0; k < 9; k++) box(x + dir * (k * 6 - 30), cy - 1 - (k & 1) * 2, 2, 1, k % 3 ? dark : GOLD); // windows
  for (int k = 0; k < 2; k++) {
    float fx = x + dir * fighters[k][0], fy = cy + fighters[k][1] + sinf(now * 2.3f + fighters[k][0]) * 1.5f;
    POLY(light, fx + dir * 8, fy, fx - dir * 5, fy - 2, fx - dir * 5, fy + 2);
    BOTH(e) POLY(steel, fx, fy, fx - dir * 6, fy + e * 5, fx - dir * 3, fy + e * 5);
    box(fx - dir * 7 - 1, fy - 1, 3, 2, RGB(255, 136, 64));
  }
}

static void lightning(float now) {
  float t;
  uint32_t h;
  if (!flight_at(now, 1.7f, 0.28f, &t, &h) || h % 3 || (t > 0.36f && t < 0.57f)) return;
  float x = 30 + (h >> 5) % 200;
  for (int y = 20, k = 0; y < HORIZON; y += 9, k++) {
    float to = x + (int)(hash(h + k) % 19) - 9;
    POLY(k & 1 ? WHITE : RGB(216, 232, 255), x - 1.5f, y, x + 1.5f, y, to + 1.5f, y + 9, to - 1.5f, y + 9);
    x = to;
  }
}

static void creatures(float now) { flock(now, RGB(128, 248, 232)); }
static void thunderstorm(float now) {
  flock(now, RGB(24, 34, 52));
  lightning(now);
}

// ---- Start lights, each about 34 px wide and high around x, y ----

static void signal_crystals(float x, float y, uint16_t lit, float now) {
  (void)now;
  uint16_t color = lit ? lit : RGB(88, 72, 144);
  if (lit) oval(x, y + 2, 18, 18, mix(lit, INK, 16));
  shard(x - 9, y + 17, 5, 20, -5, color);
  shard(x + 9, y + 17, 5, 17, 5, color);
  shard(x, y + 17, 8, 35, 0, color);
}

// Eight rays: `out` px long from `in`, `w` px wide on each side.
static void rays(float x, float y, float in, float out, float w, float turned, uint16_t color) {
  for (int k = 0; k < 8; k++) {
    float a = k * PI / 4 + turned, c = cosf(a), s = sinf(a);
    POLY(color, x + c * out, y + s * out, x - s * w + c * in, y + c * w + s * in, x + s * w + c * in, y - c * w + s * in);
  }
}

// Dark moons that turn into suns.
static void signal_eclipses(float x, float y, uint16_t lit, float now) {
  if (lit) rays(x, y, 10, 18, 5, now, lit);
  oval(x, y, 13, 13, lit ? lit : RGB(168, 184, 200));
  if (lit) oval(x, y, 9, 9, WHITE);
  else oval(x + 2, y + 1, 12, 12, RGB(28, 32, 52));
}

static void signal_lanterns(float x, float y, uint16_t lit, float now) {
  uint16_t paper = lit ? lit : RGB(128, 52, 80);
  box(x, y - 20, 1, 7, INK);
  x += sinf(now * 2 + x) * 1.5f;
  if (lit) oval(x, y, 18, 16, mix(lit, RGB(255, 204, 184), 16));
  oval(x, y, 14, 12, mix(paper, INK, 8));
  oval(x, y, 10, 12, paper);
  oval(x, y, 4, 12, lit ? WHITE : mix(paper, WHITE, 6));
  box(x - 7, y - 13, 14, 3, GOLD);
  box(x - 7, y + 10, 14, 3, GOLD);
  box(x - 1, y + 13, 2, 6, RGB(232, 72, 88));
}

// Stone discs with an eye.
static void signal_discs(float x, float y, uint16_t lit, float now) {
  (void)now;
  uint16_t stone = lit ? mix(RGB(176, 124, 92), lit, 14) : RGB(176, 124, 92);
  rays(x, y, 12, 18, 4, 0, lit ? lit : mix(stone, INK, 10));
  oval(x, y, 14, 14, mix(stone, INK, 14));
  oval(x + 1, y - 1, 12, 12, stone);
  POLY(lit ? lit : mix(stone, INK, 18), x - 10, y, x, y - 6, x + 10, y, x, y + 6);
  oval(x, y, 3, 3, lit ? WHITE : INK);
}

static void signal_neon(float x, float y, uint16_t lit, float now) {
  (void)now;
  uint16_t tube = lit ? lit : RGB(64, 56, 112);
  pill(x - 18, y - 18, 36, 36, 9, tube);
  pill(x - 16, y - 16, 32, 32, 7, lit ? WHITE : tube);
  pill(x - 15, y - 15, 30, 30, 6, tube);
  pill(x - 13, y - 13, 26, 26, 4, RGB(16, 14, 48));
  for (int up = -7; up <= 2; up += 9)
    BOTH(e) POLY(tube, x, y + up - 3, x + e * 9, y + up + 4, x + e * 9, y + up + 8, x, y + up + 1);
}

static int jitter(float now, int k) { return (int)(hash(below(now * 14) * 8 + k) % 13) - 6; }

// Lightning strikes the ball of a coil.
static void signal_coils(float x, float y, uint16_t lit, float now) {
  static const int8_t windings[][2] = {{14, 9}, {9, 7}, {4, 5}};
  uint16_t steel = RGB(136, 152, 176);
  POLY(mix(steel, INK, 12), x - 9, y + 18, x + 9, y + 18, x + 2, y, x - 2, y);
  for (int k = 0; k < 3; k++) box(x - windings[k][1], y + windings[k][0], windings[k][1] * 2, 2, steel);
  if (lit) {
    BOTH(e) {
      float a = x + e * 9, b = y - 8 + jitter(now, e + (int)x), c = x + e * 19, d = y - 6 + jitter(now, e * 2 + (int)x);
      POLY(lit, x, y - 8, a, b - 2, c, d, a, b + 2);
    }
    oval(x, y - 6, 12, 12, mix(lit, INK, 12));
  }
  oval(x, y - 6, 9, 9, lit ? lit : mix(steel, INK, 14));
  oval(x + 2, y - 8, 5, 5, lit ? WHITE : steel);
}

// How many of the three glow; 4 = GO, all green.
static void draw_signal(int on, float now) {
  for (int k = 0; k < 3; k++) look->signal(112 + k * 48, 40, on > 3 ? RGB(112, 255, 128) : k < on ? look->signal_color : 0, now);
}

// ---- Skies: painted once into bg. They stand still, so they cost no LCD time. ----

static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

typedef struct { float x, y, size; } cloud_t;

static void clouds(const cloud_t *c, int count, uint16_t top, uint16_t base) {
  static const int8_t puffs[][2] = {{-15, 6}, {-4, 10}, {9, 8}, {18, 5}};
  for (; count--; c++) {
    float s = c->size;
    for (int k = 0; k < 4; k++) dome(c->x + puffs[k][0] * s, c->y, puffs[k][1] * s * 1.5f, puffs[k][1] * s * 0.6f, top);
    box(c->x - 24 * s, c->y, 50 * s, 2 * s, base);
  }
}

static void small_stars(int count, int seed, int high, uint16_t dim) {
  for (int k = 0; k < count; k++) {
    uint32_t h = hash(k + seed);
    box(h % LCD_W, (h >> 10) % high, 1, 1, h & 1 << 20 ? WHITE : dim);
  }
}

static void planet_ring(float from) {
  for (int a = 0; a < 200; a++) {
    float t = a * PI / 200 + from, x = cosf(t) * 30;
    box(64 + x, 36 + sinf(t) * 6 - x * 0.25f, 2, 2, RGB(255, 216, 200));
  }
}

static void meadow_sky(void) {
  static const cloud_t c[] = {{138, 26, 1}, {190, 58, 0.7f}, {14, 64, 0.8f}, {300, 20, 0.7f}};
  // Two suns
  oval(236, 34, 21, 21, RGB(255, 208, 168));
  oval(236, 34, 17, 17, RGB(255, 244, 176));
  oval(268, 52, 10, 10, RGB(255, 176, 176));
  oval(268, 52, 7, 7, RGB(255, 224, 200));
  // Ringed planet: the ring's far half, the ball, then the near half
  planet_ring(PI);
  oval(64, 36, 17, 17, RGB(136, 64, 176));
  oval(61, 33, 13, 13, RGB(192, 88, 200));
  oval(57, 29, 5, 4, RGB(232, 136, 216));
  planet_ring(0);
  clouds(c, COUNT(c), RGB(255, 192, 224), RGB(216, 144, 232));
}

static int veil(int x, int y, float dense) {
  int glow = below(dense * 8 + bayer[y & 3][x & 3] / 16.0f);
  return glow > 0 ? glow * 3 : 0;
}

static void nebula_sky(void) {
  static const float craters[][3] = {{72, 42, 4}, {84, 50, 5}, {72, 55, 3}, {81, 39, 2}};
  small_stars(110, 300, 80, RGB(136, 176, 200));
  // The nebula: a green and an orange veil across the sky, thinned out by waves
  for (int y = 0; y < HORIZON; y++)
    for (int x = 0; x < LCD_W; x++) {
      float wave = sinf(x * 0.045f + y * 0.03f) + sinf(x * 0.021f - y * 0.09f + 2) + sinf(x * 0.083f + y * 0.061f + 4) * 0.6f, thin = 0.55f + wave * 0.17f;
      float a = (y - 60 + x * 0.12f - wave * 7) / 26, b = (y - 40 - x * 0.04f - wave * 7) / 16, c = (x - 190) / 80.0f;
      fb[y][x] = mix(fb[y][x], RGB(40, 216, 160), veil(x, y, expf(-a * a) * thin));
      fb[y][x] = mix(fb[y][x], RGB(255, 120, 72), veil(x, y, expf(-b * b - c * c) * thin));
    }
  // The far side of the ring, wider towards the horizon
  for (int y = 8; y < HORIZON; y++)
    for (int x = 0; x < LCD_W; x++) {
      float from = hypotf((x - 150) / 178.0f, (y - 128) / 116.0f), to = hypotf((x - 150) / 164.0f, (y - 128) / 110.0f);
      if (from >= 1 || to <= 1) continue;
      fb[y][x] = to < 1.02f ? RGB(255, 176, 96) : below(atan2f(y - 128, x - 150) * 40) & 3 ? RGB(176, 192, 208) : RGB(120, 136, 160);
    }
  // A cratered moon
  oval(74, 50, 19, 19, RGB(112, 124, 148));
  oval(77, 48, 15, 15, RGB(200, 208, 216));
  for (int k = 0; k < 4; k++) oval(craters[k][0], craters[k][1], craters[k][2], craters[k][2] * 0.8f, RGB(152, 164, 184));
}

static void serpent_sky(void) { // one huge sun, thin bands of cloud
  static const int16_t bands[][3] = {{88, 58, 70}, {128, 70, 60}, {30, 34, 54}, {204, 26, 70}, {236, 32, 44}, {226, 64, 56}};
  oval(110, 62, 33, 33, RGB(255, 216, 192));
  oval(110, 62, 28, 28, RGB(255, 246, 220));
  for (int k = 0; k < COUNT(bands); k++) pill(bands[k][0] - bands[k][2] / 2, bands[k][1], bands[k][2], 4, 2, RGB(255, 226, 226));
}

static void ion_sky(void) { // a banded giant and a small white sun
  static const uint8_t bands[][2] = {{14, 9}, {31, 6}, {45, 11}, {64, 6}};
  static const cloud_t c[] = {{160, 24, 0.7f}, {246, 70, 0.8f}};
  oval(76, 48, 40, 40, RGB(120, 176, 176));
  for (int k = 0; k < 4; k++)
    for (int row = bands[k][0]; row < bands[k][0] + bands[k][1]; row++) {
      float w = sqrtf(1600 - (row + 0.5f - 48) * (row + 0.5f - 48));
      span(76 - w, 76 + w, row, k & 1 ? RGB(232, 208, 152) : RGB(168, 208, 184));
    }
  oval(212, 40, 15, 15, RGB(255, 236, 160));
  oval(212, 40, 11, 11, RGB(255, 252, 228));
  clouds(c, COUNT(c), RGB(255, 244, 208), RGB(232, 208, 152));
}

static void harbour_sky(void) { // stars, a crescent and a small moon
  small_stars(90, 900, 62, RGB(152, 152, 232));
  for (int y = 20; y < 53; y++) { // a disc without the part another disc covers
    float w = sqrtf(289 - (y - 36) * (y - 36)), d = 225 - (y - 32) * (y - 32);
    span(72 - w, d > 0 ? fminf(72 + w, 80 - sqrtf(d)) : 72 + w, y, RGB(255, 232, 200));
  }
  oval(232, 28, 6, 6, RGB(168, 136, 224));
}

static void storm_sky(void) {
  static const cloud_t high[] = {{40, 20, 2}, {130, 14, 2.2f}, {226, 18, 1.9f}, {306, 24, 2}}, deep[] = {{82, 40, 1.3f}, {180, 44, 1.2f}, {270, 48, 1.4f}, {10, 50, 1.2f}};
  oval(214, 36, 14, 14, RGB(152, 172, 172)); // the moon behind the clouds
  oval(214, 36, 10, 10, RGB(208, 220, 208));
  clouds(high, COUNT(high), RGB(36, 50, 68), RGB(26, 38, 54));
  clouds(deep, COUNT(deep), RGB(66, 88, 100), RGB(48, 68, 82));
}

// ---- What each track looks like, in the order of tracks[] ----

static const look_t looks[TRACK_COUNT] = {
  { // Glow Meadow: sunset
    .sky = {RGB(48, 56, 160), RGB(88, 80, 208), RGB(152, 96, 224), RGB(224, 112, 208), RGB(255, 144, 168), RGB(255, 200, 152)},
    .haze = RGB(232, 144, 200), .grass = {RGB(56, 188, 164), RGB(44, 164, 150)}, .tar = {RGB(80, 64, 140), RGB(70, 54, 124)},
    .edge = {CYAN, PINK}, .glow = {CYAN, PINK, GOLD, RGB(176, 128, 255)},
    .layers = {{11, 6, 50, PEAKS, 90, 60, RGB(112, 72, 176), RGB(156, 100, 208), RGB(255, 200, 224), 13, 0},
               {9, 3, 19, HILLS, 40, 130, RGB(64, 128, 168), RGB(64, 128, 168), RGB(120, 208, 208), 2, 0}},
    .heavens = meadow_sky, .passing = creatures, .signal = signal_crystals, .signal_color = PINK, .signal_led = {120, 16, 60},
  },
  { // Nebula Ring: open space, on a giant ring of moon dust
    .sky = {RGB(4, 6, 20), RGB(6, 10, 28), RGB(8, 18, 40), RGB(12, 36, 58), RGB(20, 72, 88), RGB(56, 136, 136)},
    .haze = RGB(88, 144, 152), .grass = {RGB(184, 192, 204), RGB(166, 174, 190)}, .tar = {RGB(50, 54, 76), RGB(42, 46, 66)},
    .edge = {RGB(255, 136, 56), RGB(240, 244, 248)}, .glow = {RGB(96, 255, 184), RGB(255, 152, 64), CYAN, RGB(255, 112, 120)},
    .layers = {{10, 5, 42, PEAKS, 203, 60, RGB(60, 68, 92), RGB(128, 140, 160), RGB(224, 232, 236), 3, 0},
               {9, 3, 13, MESAS, 118, 130, RGB(92, 104, 124), RGB(148, 160, 176), RGB(208, 216, 224), 2, 0}},
    .heavens = nebula_sky, .passing = shooting_star, .signal = signal_eclipses, .signal_color = RGB(255, 144, 56), .signal_led = {130, 45, 0},
  },
  { // Twin Serpent: rose dawn
    .sky = {RGB(104, 88, 176), RGB(160, 112, 192), RGB(216, 136, 192), RGB(248, 168, 184), RGB(255, 204, 184), RGB(255, 236, 208)},
    .haze = RGB(255, 208, 204), .grass = {RGB(152, 196, 124), RGB(134, 180, 114)}, .tar = {RGB(104, 80, 120), RGB(92, 70, 108)},
    .edge = {RGB(255, 244, 236), RGB(232, 72, 88)}, .glow = {RGB(255, 152, 192), GOLD, RGB(255, 112, 88), WHITE},
    .layers = {{7, 4, 62, PEAKS, 21, 60, RGB(148, 108, 172), RGB(192, 144, 196), RGB(255, 244, 240), 13, 0},
               {11, 4, 16, HILLS, 66, 130, RGB(104, 140, 140), RGB(104, 140, 140), RGB(168, 196, 160), 2, 0}},
    .heavens = serpent_sky, .passing = sky_serpent, .signal = signal_lanterns, .signal_color = RGB(255, 160, 64), .signal_led = {130, 50, 8},
  },
  { // Ion Temple: golden afternoon
    .sky = {RGB(32, 104, 144), RGB(56, 144, 168), RGB(112, 184, 176), RGB(192, 208, 152), RGB(255, 212, 120), RGB(255, 236, 176)},
    .haze = RGB(255, 220, 152), .grass = {RGB(224, 172, 84), RGB(208, 154, 74)}, .tar = {RGB(112, 80, 92), RGB(98, 69, 82)},
    .edge = {RGB(255, 244, 208), RGB(40, 184, 200)}, .glow = {RGB(64, 216, 208), RGB(255, 236, 128), RGB(255, 136, 64), RGB(152, 240, 224)},
    .layers = {{8, 5, 40, MESAS, 12, 60, RGB(176, 96, 76), RGB(212, 128, 88), RGB(255, 204, 140), 3, 0},
               {12, 3, 15, HILLS, 77, 130, RGB(168, 124, 64), RGB(168, 124, 64), RGB(240, 200, 112), 2, 0}},
    .heavens = ion_sky, .passing = cruiser, .signal = signal_discs, .signal_color = RGB(255, 232, 96), .signal_led = {110, 85, 0},
  },
  { // Neon Harbour: night, a city on the water
    .sky = {RGB(8, 10, 44), RGB(16, 18, 68), RGB(36, 26, 100), RGB(76, 34, 132), RGB(136, 44, 148), RGB(208, 72, 156)},
    .haze = RGB(84, 44, 132), .grass = {RGB(18, 48, 112), RGB(22, 58, 126)}, .tar = {RGB(58, 54, 88), RGB(50, 46, 78)},
    .edge = {CYAN, PINK}, .glow = {CYAN, PINK, GOLD, RGB(176, 128, 255)},
    .layers = {{38, 6, 46, CITY, 3, 30, RGB(44, 32, 96), RGB(44, 32, 96), RGB(136, 72, 184), 1, RGB(255, 208, 120)},
               {30, 3, 22, CITY, 140, 60, RGB(20, 20, 64), RGB(20, 20, 64), RGB(48, 160, 200), 1, RGB(96, 200, 232)}},
    .heavens = harbour_sky, .passing = shooting_star, .signal = signal_neon, .signal_color = PINK, .signal_led = {120, 0, 80},
  },
  { // Storm Peaks: dark forest under heavy clouds
    .sky = {RGB(28, 40, 60), RGB(40, 60, 78), RGB(60, 86, 98), RGB(88, 116, 122), RGB(128, 152, 150), RGB(176, 192, 180)},
    .haze = RGB(148, 170, 166), .grass = {RGB(52, 112, 92), RGB(43, 98, 82)}, .tar = {RGB(76, 84, 106), RGB(66, 74, 95)},
    .edge = {RGB(232, 240, 240), RGB(255, 200, 64)}, .glow = {CYAN, RGB(160, 255, 200), GOLD, RGB(176, 160, 255)},
    .layers = {{9, 8, 52, PEAKS, 57, 60, RGB(50, 74, 92), RGB(74, 102, 116), RGB(208, 224, 224), 13, 0},
               {8, 3, 14, PINES, 31, 130, RGB(26, 62, 64), RGB(34, 76, 74), RGB(26, 62, 64), 1, 0}},
    .heavens = storm_sky, .passing = thunderstorm, .signal = signal_coils, .signal_color = CYAN, .signal_led = {0, 70, 120},
  },
};

// Call it after select_track(): everything drawn afterwards has the look of that track.
static void paint_sky(void) {
  look = &looks[track];
  haze = 0;
  clip_y = LCD_H;
  for (int y = 0; y < LCD_H; y++)
    for (int x = 0; x < LCD_W; x++) {
      float t = (y < HORIZON ? y : HORIZON - 1) * 5 / (float)HORIZON;
      int i = t;
      fb[y][x] = y > HORIZON ? look->grass[0] : look->sky[(t - i) * 16 > bayer[y & 3][x & 3] ? i + 1 : i];
    }
  look->heavens();
  memcpy(bg, fb, sizeof bg);
  for (int n = 0; n < 2; n++) raise_mountains(&look->layers[n], tops[n]);
}

// ---- The hover cars: small 3D models, so they really turn ----

// Solid between two trapezoids at z1 (rear) and z2; each is half width below, above, y below, above.
typedef struct { float cx, z1, a[4], z2, b[4]; uint16_t color; } part_t;
// The parts are in drawing order: nothing hides a later one when seen from behind and above. Those of the side are drawn left and right.
typedef struct {
  uint16_t color;
  int middle_count, side_count, engine_count;
  part_t middle[4], side[4];
  float engines[4][3];
} model_t;

static const model_t player_models[VEHICLE_COUNT] = {
  {TEAL, 4, 2, 2, { // drifter: broad and round, with a big canopy
    {0, 0.3f, {0.92f, 0.62f, 0.2f, 0.74f}, 1.5f, {0.46f, 0.3f, 0.26f, 0.42f}, SHELL},
    {0, -1.2f, {0.8f, 0.56f, 0.22f, 0.76f}, 0.3f, {0.92f, 0.62f, 0.2f, 0.74f}, SHELL},
    {0, 0.2f, {0.52f, 0.32f, 0.72f, 1.16f}, 1, {0.4f, 0.16f, 0.52f, 0.6f}, GLASS},
    {0, -0.9f, {0.44f, 0.24f, 0.74f, 0.96f}, 0.2f, {0.52f, 0.32f, 0.72f, 1.16f}, GLASS},
  }, {
    {1.12f, -0.2f, {0.34f, 0.26f, 0.14f, 0.62f}, 1.1f, {0.18f, 0.12f, 0.22f, 0.42f}, TEAL},
    {1.12f, -1.3f, {0.3f, 0.22f, 0.18f, 0.62f}, -0.2f, {0.34f, 0.26f, 0.14f, 0.62f}, TEAL},
  }, {{-1.12f, 0.42f, -1.32f}, {1.12f, 0.42f, -1.32f}}},
  {HULL, 4, 4, 2, { // nova: two pods
    {0, 0, {0.72f, 0.5f, 0.2f, 0.7f}, 1.9f, {0.16f, 0.1f, 0.28f, 0.4f}, HULL},
    {0, -1.3f, {0.55f, 0.42f, 0.26f, 0.74f}, 0, {0.72f, 0.5f, 0.2f, 0.7f}, HULL},
    {0, 0.1f, {0.36f, 0.2f, 0.68f, 1.08f}, 1, {0.26f, 0.08f, 0.5f, 0.56f}, GLASS},
    {0, -0.9f, {0.3f, 0.12f, 0.7f, 0.84f}, 0.1f, {0.36f, 0.2f, 0.68f, 1.08f}, GLASS},
  }, {
    {0.75f, -0.9f, {0.3f, 0.3f, 0.38f, 0.52f}, 0.3f, {0.25f, 0.25f, 0.38f, 0.5f}, WING},
    {1.08f, -0.2f, {0.27f, 0.19f, 0.16f, 0.68f}, 1.35f, {0.07f, 0.05f, 0.3f, 0.4f}, SHELL},
    {1.08f, -1.4f, {0.23f, 0.17f, 0.2f, 0.68f}, -0.2f, {0.27f, 0.19f, 0.16f, 0.68f}, SHELL},
    {1.08f, -1.5f, {0.04f, 0.03f, 0.66f, 1.3f}, -0.5f, {0.04f, 0.03f, 0.66f, 0.74f}, HULL}, // fin
  }, {{-1.08f, 0.44f, -1.42f}, {1.08f, 0.44f, -1.42f}}},
  {MAGENTA, 3, 3, 2, { // wraith: a low dart with forward blades and one big engine
    {0, 0, {0.5f, 0.26f, 0.2f, 0.6f}, 2.3f, {0.06f, 0.04f, 0.26f, 0.32f}, MAGENTA},
    {0, -1.4f, {0.42f, 0.3f, 0.22f, 0.7f}, 0, {0.5f, 0.26f, 0.2f, 0.6f}, MAGENTA},
    {0, -0.5f, {0.2f, 0.08f, 0.62f, 0.88f}, 0.9f, {0.16f, 0.05f, 0.48f, 0.52f}, GOLDEN},
  }, {
    {0.78f, -1, {0.4f, 0.36f, 0.3f, 0.42f}, 0.3f, {0.34f, 0.3f, 0.3f, 0.38f}, WING},
    {1.2f, -1.2f, {0.14f, 0.1f, 0.18f, 0.5f}, 1.7f, {0.03f, 0.02f, 0.26f, 0.32f}, SHELL},
    {0.62f, -1.5f, {0.04f, 0.03f, 0.44f, 1.35f}, -0.5f, {0.04f, 0.03f, 0.44f, 0.56f}, MAGENTA},
  }, {{-0.2f, 0.46f, -1.42f}, {0.2f, 0.46f, -1.42f}}},
};
static const model_t rival_models[RIVALS] = {
  {GOLDEN, 3, 2, 3, { // needle: long and thin, small pods on struts
    {0, 0, {0.36f, 0.24f, 0.2f, 0.72f}, 2.3f, {0.06f, 0.04f, 0.3f, 0.38f}, GOLDEN},
    {0, -1.5f, {0.3f, 0.22f, 0.24f, 0.76f}, 0, {0.36f, 0.24f, 0.2f, 0.72f}, GOLDEN},
    {0, -0.8f, {0.2f, 0.1f, 0.72f, 0.9f}, 0.6f, {0.2f, 0.08f, 0.62f, 0.7f}, DARK},
  }, {
    {0.62f, -1, {0.4f, 0.4f, 0.4f, 0.5f}, -0.5f, {0.4f, 0.4f, 0.4f, 0.5f}, DARK},
    {1.1f, -1.3f, {0.18f, 0.13f, 0.24f, 0.6f}, 0.5f, {0.05f, 0.04f, 0.34f, 0.44f}, GOLDEN},
  }, {{-1.1f, 0.42f, -1.32f}, {0, 0.5f, -1.52f}, {1.1f, 0.42f, -1.32f}}},
  {VIOLET, 2, 2, 1, { // manta: one wide wing
    {0, -1, {0.5f, 0.34f, 0.2f, 0.66f}, 1.7f, {0.12f, 0.08f, 0.26f, 0.36f}, VIOLET},
    {0, -0.5f, {0.26f, 0.12f, 0.64f, 0.86f}, 0.7f, {0.2f, 0.08f, 0.48f, 0.54f}, DARK},
  }, {
    {0.95f, -1.2f, {0.55f, 0.52f, 0.28f, 0.42f}, 0.7f, {0.55f, 0.3f, 0.3f, 0.38f}, VIOLET},
    {1.48f, -1.4f, {0.05f, 0.04f, 0.26f, 1.05f}, -0.4f, {0.05f, 0.04f, 0.3f, 0.5f}, SHELL},
  }, {{0, 0.44f, -1.04f}}},
  {LIME, 3, 1, 4, { // hauler: a brick with four engines
    {0, 0.4f, {0.85f, 0.6f, 0.2f, 0.92f}, 1.4f, {0.6f, 0.44f, 0.24f, 0.5f}, LIME},
    {0, -1.2f, {0.85f, 0.62f, 0.2f, 1}, 0.4f, {0.85f, 0.6f, 0.2f, 0.92f}, LIME},
    {0, -0.6f, {0.5f, 0.36f, 0.96f, 1.26f}, 0.5f, {0.5f, 0.3f, 0.9f, 0.98f}, DARK},
  }, {
    {1.05f, -1.3f, {0.22f, 0.18f, 0.22f, 0.7f}, 0.3f, {0.2f, 0.14f, 0.24f, 0.6f}, SHELL},
  }, {{-1.05f, 0.46f, -1.32f}, {-0.4f, 0.5f, -1.22f}, {0.4f, 0.5f, -1.22f}, {1.05f, 0.46f, -1.32f}}},
  {BLUE, 4, 1, 2, { // shark: one tall fin
    {0, 0, {0.75f, 0.4f, 0.2f, 0.62f}, 1.7f, {0.14f, 0.1f, 0.26f, 0.38f}, BLUE},
    {0, -1.2f, {0.6f, 0.36f, 0.22f, 0.64f}, 0, {0.75f, 0.4f, 0.2f, 0.62f}, BLUE},
    {0, 0, {0.26f, 0.1f, 0.6f, 0.86f}, 0.8f, {0.2f, 0.08f, 0.46f, 0.52f}, DARK},
    {0, -1.4f, {0.07f, 0.05f, 0.62f, 1.7f}, -0.3f, {0.07f, 0.05f, 0.62f, 0.8f}, PINK},
  }, {
    {0.95f, -1, {0.22f, 0.16f, 0.16f, 0.42f}, 0.9f, {0.1f, 0.08f, 0.2f, 0.3f}, SHELL},
  }, {{-0.36f, 0.44f, -1.22f}, {0.36f, 0.44f, -1.22f}}},
};

// It rises half as fast as the car, and as fast once the car is near the middle of the screen, so no jump leaves the frame.
static float camera_height(void) {
  float road = ground(g.z), up = g.y - road;
  return road + CAM_H + fmaxf(up * 0.5f, up - 2.2f);
}

typedef struct { float x, y, z; } vec_t;
// How a car sits: metres relative to the camera, y of the road below it; angles in radians.
typedef struct { float x, y, z, up, yaw, roll, pitch, power; bool turbo, braking, weak; } pose_t;
typedef struct { vec_t at; float cy, sy, cr, sr, cp, sp; } turned_t;

// Model point to camera space: roll, pitch, yaw.
static vec_t turn(const turned_t *t, float px, float py, float pz) {
  float x1 = px * t->cr + (py - 0.5f) * t->sr, y1 = (py - 0.5f) * t->cr - px * t->sr;
  float y2 = y1 * t->cp + pz * t->sp, z2 = pz * t->cp - y1 * t->sp;
  return (vec_t){t->at.x + (x1 * t->cy + z2 * t->sy) * CAR_SIZE, t->at.y + (0.5f + y2) * CAR_SIZE, t->at.z + (z2 * t->cy - x1 * t->sy) * CAR_SIZE};
}
static float screen_x(vec_t p) { return 160 + p.x * FOCAL / p.z; }
static float screen_y(vec_t p) { return HORIZON - p.y * FOCAL / p.z; }
static vec_t minus(vec_t a, vec_t b) { return (vec_t){a.x - b.x, a.y - b.y, a.z - b.z}; }
static float dot(vec_t a, vec_t b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

typedef struct { vec_t p[8]; float depth; uint16_t color; } solid_t;

static solid_t turn_part(const turned_t *t, const part_t *part, int side) {
  solid_t s = {.color = part->color};
  for (int i = 0; i < 8; i++) {
    const float *e = i < 4 ? part->a : part->b;
    int k = i & 3, up = k > 1; // around the trapezoid, from below on the left
    s.p[i] = turn(t, part->cx * side + (k == 0 || k == 3 ? -e[up] : e[up]), e[2 + up], i < 4 ? part->z1 : part->z2);
    s.depth += s.p[i].z;
  }
  return s;
}

static void draw_solid(const solid_t *s) {
  static const uint8_t faces[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
  static const vec_t sun = {0.5f, 0.8f, -0.33f}; // towards the light, length 1
  vec_t middle = {0};
  for (int i = 0; i < 8; i++) middle.x += s->p[i].x / 8, middle.y += s->p[i].y / 8, middle.z += s->p[i].z / 8;
  for (int f = 0; f < 6; f++) {
    vec_t a = s->p[faces[f][0]], u = minus(s->p[faces[f][1]], a), v = minus(s->p[faces[f][2]], a);
    vec_t n = {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
    int out = dot(n, minus(a, middle)) > 0 ? 1 : -1;
    if (dot(n, a) * out >= 0) continue; // seen from behind
    float light = dot(n, sun) * out / sqrtf(dot(n, n)), corners[8];
    for (int k = 0; k < 4; k++) {
      corners[k * 2] = screen_x(s->p[faces[f][k]]);
      corners[k * 2 + 1] = screen_y(s->p[faces[f][k]]);
    }
    fill_poly(light > 0.75f ? mix(s->color, WHITE, (light - 0.75f) * 48) : mix(s->color, INK, (0.75f - light) * 18), corners, 8);
  }
}

static void draw_model(const model_t *m, const pose_t *c, float now) {
  float px_m = FOCAL / c->z, s = px_m * CAR_SIZE, gx = 160 + c->x * px_m, gy = HORIZON - c->y * px_m, near = fmaxf(0.5f, 1 - c->up * 0.12f);
  oval(gx, gy, s * 1.45f * near, fmaxf(1, s * 0.24f * near), SHADOW); // the shadow stays on the road
  if (c->up < 1 && s > 6) oval(gx, gy, s * 0.95f, s * 0.12f, c->weak ? GOLD : RGB(64, 152, 200)); // so does the glow of the hover field
  float lift = c->y + c->up + 0.32f;
  if (s < 4) { // too far away for a model
    box(gx - s * 1.1f, HORIZON - (lift + 0.5f) * px_m, s * 2.2f, s * 0.6f, m->color);
    return;
  }
  turned_t t = {{c->x, lift, c->z}, cosf(c->yaw), sinf(c->yaw), cosf(c->roll), sinf(c->roll), cosf(c->pitch), sinf(c->pitch)};
  solid_t solids[COUNT(m->middle) + 2 * COUNT(m->side)];
  int count = 0, raised = c->roll < 0 ? 1 : -1; // that side first
  for (int i = 0; i < m->middle_count; i++) solids[count++] = turn_part(&t, &m->middle[i], 1);
  for (int i = 0; i < m->side_count; i++) solids[count++] = turn_part(&t, &m->side[i], raised);
  for (int i = 0; i < m->side_count; i++) solids[count++] = turn_part(&t, &m->side[i], -raised);
  if (fabsf(c->yaw) > 0.9f) // spinning: the drawing order holds only from behind
    for (int i = 1; i < count; i++) {
      solid_t moved = solids[i];
      int k = i;
      for (; k && solids[k - 1].depth < moved.depth; k--) solids[k] = solids[k - 1];
      solids[k] = moved;
    }
  for (int i = 0; i < count; i++) draw_solid(&solids[i]);
  if (fabsf(c->yaw) >= 1.4f) return;
  for (int i = 0; i < m->engine_count; i++) {
    const float *e = m->engines[i];
    vec_t p = turn(&t, e[0], e[1], e[2]);
    float px = screen_x(p), py = screen_y(p), flick = 1 + sinf(now * 60 + i * 2) * 0.12f;
    if (!c->braking && !c->weak)
      for (int k = 6; k > 0; k--) { // the flame points back at the viewer
        vec_t q = turn(&t, e[0], e[1], e[2] - k * 0.15f * c->power * flick);
        uint16_t color = c->turbo ? (k > 3 ? PINK : GOLD) : k > 3 ? RGB(64, 128, 255) : k > 1 ? RGB(64, 184, 255) : CYAN;
        oval(screen_x(q), screen_y(q), s * 0.17f * (1 - k * 0.13f), s * 0.17f * (1 - k * 0.13f), color);
      }
    oval(px, py, s * 0.2f, s * 0.2f, INK);
    oval(px, py, s * 0.16f, s * 0.16f, c->braking ? RED : c->weak ? GOLD : CYAN);
    oval(px, py, s * 0.08f, s * 0.08f, WHITE);
  }
}

static void draw_blast(float x, float y, float r, float t) {
  static const uint16_t colors[] = {WHITE, GOLD, RED};
  for (int k = 0; k < 9; k++) {
    float a = k * 0.7f + 0.3f, far = r * (0.2f + t * (0.7f + k % 3 * 0.2f)), size = r * 0.32f * (1 - t);
    oval(x + cosf(a) * far, y + sinf(a) * far * 0.7f, size, size, colors[k % 3]);
  }
}

// x, y = position relative to the camera in metres, y of the road.
static void draw_player(float x, float y, float now) {
  float up = g.y - ground(g.z), landed = g.time - g.landed_at, bumped = g.time - g.bumped_at, hit = g.time - g.hit_at, whirl = 0;
  float dip = landed < 0.35f ? sinf(landed / 0.35f * PI) * 0.25f : 0;
  bool rough = g.grass && g.speed > 5;
  float shake = rough ? sinf(now * 70) * 0.07f : 0, spin = bumped < 0.6f ? sinf(bumped * 16) * 0.4f : 0;
  if (hit < 0.9f) whirl = 2 * PI * (1 - (1 - hit / 0.9f) * (1 - hit / 0.9f));
  draw_model(&player_models[vehicle], &(pose_t){
    .x = x, .y = y, .z = CAR_Z, .up = up - dip + shake + sinf(now * 5) * 0.04f,
    .yaw = whirl > PI ? whirl - 2 * PI : whirl > 0 ? whirl : g.steer * 0.4f + spin, .roll = g.steer * 0.34f + shake,
    .pitch = g.air ? clamp(g.vy * 0.025f, -0.25f, 0.3f) : g.finished > 0 && g.speed > 1 ? -0.1f : g.boost > 0 ? 0.08f : 0.02f,
    .power = g.speed / vehicles[vehicle].top * (g.boost > 0 ? 2 : 1), .turbo = g.boost > 0, .braking = g.finished > 0, .weak = g.choke > 0,
  }, now);
  float s = FOCAL * CAR_SIZE / CAR_Z, gx = 160 + x * FOCAL / CAR_Z, gy = HORIZON - y * FOCAL / CAR_Z;
  for (int k = 0; rough && k < 8; k++) { // torn up ground
    float t = fmodf(now * 3 + k / 8.0f, 1);
    box(gx + (k & 1 ? 1 : -1) * s * (0.8f + t * 1.1f), gy - sinf(t * PI) * s * 0.9f, 4 - t * 2, 4 - t * 2, k & 2 ? look->grass[0] : GOLD);
  }
  for (int k = 0; g.time - g.scraped_at < 0.15f && k < 8; k++) { // sparks off the wall
    float t = fmodf(now * 4 + k / 8.0f, 1);
    box(gx + sign(g.x) * s * (1.3f - t * 0.9f), gy - s * (0.3f + t * 1.3f) + k, 4 - t * 2, 4 - t * 2, k & 1 ? WHITE : GOLD);
  }
  for (int k = 0; g.boost > 0 && k < 14; k++) { // wind
    float t = fmodf(now * 2.5f + k * 0.37f, 1), a = k * PI / 7, r = 60 + t * t * 130, far = r + 14 + t * 30, c = cosf(a), d = sinf(a) * 0.75f;
    POLY(k & 1 ? WHITE : CYAN, 160 + c * r, 110 + d * r, 160 + c * far - d * 1.5f, 110 + d * far + c * 1.5f, 160 + c * far + d * 1.5f, 110 + d * far - c * 1.5f);
  }
  if (hit < 0.5f) draw_blast(gx, gy - s * 0.7f, s * 2, hit / 0.5f);
  if (g.shield > 0 && (g.shield > 1.2f || fmodf(g.time, 0.2f) < 0.12f)) // a bubble, blinking before it ends
    for (int k = 0; k < 44; k++) {
      float a = k * PI / 22;
      box(gx + cosf(a) * s * 1.75f, gy - s * (0.8f + up) + sinf(a) * s * 1.25f, 3, 3, (k + (int)(now * 20)) % 6 ? CYAN : WHITE);
    }
  float pulse = (g.time - g.pulse_at) / 0.45f;
  for (int k = 0; pulse < 1 && k < 72; k++) { // a ring runs over the ground
    float a = k * PI / 36, r = 2 + pulse * 16, z = CAR_Z + cosf(a) * r;
    if (z > 2) box(160 + (x + sinf(a) * r * 0.6f) * FOCAL / z, HORIZON - (y + 0.3f) * FOCAL / z - 3, 5, 6 * (1 - pulse) + 2, k & 1 ? WHITE : VIOLET);
  }
  float caught = (g.time - g.coin_at) / 0.25f;
  for (int k = 0; caught < 1 && k < 6; k++) { // a coin bursts
    float a = k * 1.05f, r = s * (0.5f + caught);
    box(gx + cosf(a) * r, gy - s * (0.6f + up) + sinf(a) * r * 0.7f, 3, 3, k & 1 ? WHITE : GOLD);
  }
  float told = g.time - g.news_at;
  int wide = strlen(g.news) * 9;
  if (told < 1) text(clamp(gx - wide / 2.0f, 2, 318 - wide), fmaxf(60, gy - s * (up / CAR_SIZE + 2.2f) - told * 24), 1, g.news[0] == 'C' && g.chain == 0 ? RED : GOLD, g.news);
}

static const uint16_t power_colors[] = {WHITE, GOLD, RED, VIOLET, RGB(255, 136, 48), RGB(64, 176, 255)};

// A round badge with the sign of a power-up.
static void draw_power(int power, float x, float y, float r) {
  uint16_t color = power_colors[power];
  oval(x, y, r * 1.2f, r * 1.2f, INK);
  oval(x, y, r * 1.05f, r * 1.05f, color);
  oval(x, y, r * 0.86f, r * 0.86f, INK);
  if (r < 3) oval(x, y, r * 0.5f, r * 0.5f, color);
  else if (power == NITRO) {
    for (int k = 0; k < 2; k++) {
      float e = k ? 0.4f : -0.1f;
      POLY(k ? color : WHITE, x - r * 0.5f, y + r * (e + 0.15f), x, y + r * (e - 0.45f), x + r * 0.5f, y + r * (e + 0.15f));
    }
  } else if (power == COMET) {
    POLY(GOLD, x - r * 0.65f, y + r * 0.55f, x - r * 0.1f, y - r * 0.35f, x + r * 0.4f, y + r * 0.15f);
    oval(x + r * 0.2f, y - r * 0.15f, r * 0.36f, r * 0.36f, color);
  } else if (power == PULSE) {
    oval(x, y, r * 0.65f, r * 0.65f, color);
    oval(x, y, r * 0.48f, r * 0.48f, INK);
    oval(x, y, r * 0.24f, r * 0.24f, WHITE);
  } else if (power == MINE) {
    for (int k = 0; k < 4; k++) { // spikes: up, right, down, left
      static const int8_t to[] = {0, 1, 0, -1, 0};
      float dx = to[k], dy = -to[k + 1];
      POLY(color, x + dx * 0.7f * r, y + dy * 0.7f * r, x - dy * 0.2f * r, y + dx * 0.2f * r, x + dy * 0.2f * r, y - dx * 0.2f * r);
    }
    oval(x, y, r * 0.42f, r * 0.42f, color);
    oval(x, y, r * 0.18f, r * 0.18f, WHITE);
  } else {
    pill(x - r * 0.5f, y - r * 0.55f, r, r * 0.55f, r * 0.1f, color);
    oval_part(x, y - r * 0.05f, r * 0.5f, r * 0.65f, color, 0, 1);
    POLY(WHITE, x, y - r * 0.4f, x + r * 0.32f, y - r * 0.4f, x + r * 0.32f, y, x, y + r * 0.45f);
  }
}

// x, y = the ground below it on the screen.
static void draw_shot(const shot_t *shot, float x, float y, float s, float now) {
  if (shot->kind == COMET) {
    uint16_t color = shot->target == PLAYER ? RED : shot->owner == PLAYER ? CYAN : VIOLET;
    oval(x, y, s * 0.7f, s * 0.14f, SHADOW);
    for (int k = 5; k >= 0; k--) oval(x + sinf(now * 30 + k) * s * 0.08f * k, y - s * (0.7f - k * 0.05f), s * (0.55f - k * 0.06f), s * (0.5f - k * 0.05f), k & 1 ? GOLD : color);
    oval(x, y - s * 0.72f, s * 0.26f, s * 0.24f, WHITE);
    return;
  }
  bool blink = fmodf(now, 0.3f) < 0.15f;
  oval(x, y, s * 1.5f, s * 0.3f, blink ? RED : RGB(120, 24, 72)); // how far it reaches
  for (int e = -1; e <= 1; e++) POLY(RGB(168, 144, 224), x + e * s * 0.6f - s * 0.16f, y - s * 0.5f, x + e * s * 0.6f + s * 0.16f, y - s * 0.5f, x + e * s * 0.95f, y - s * (e ? 1.05f : 1.35f));
  oval(x, y - s * 0.5f, s * 0.62f, s * 0.52f, INK);
  oval(x, y - s * 0.52f, s * 0.52f, s * 0.42f, RGB(96, 72, 160));
  oval(x, y - s * 0.55f, s * 0.24f, s * 0.22f, blink ? WHITE : RED);
}

static void draw_coin(int i, float x, float y, float s, float now) {
  if (g.taken[i] & 1 || isnan(coin_x[i])) return;
  float cx = x + coin_x[i] * s, cy = y - (coin_up[i] + 0.65f) * s, wide = fabsf(cosf(now * 4 + i * 0.4f)) * 0.85f + 0.15f;
  if (s > 4) oval(cx, y, s * 0.35f, s * 0.07f, SHADOW);
  oval(cx, cy, s * 0.48f * wide + 0.5f, s * 0.48f + 0.5f, RGB(192, 104, 24));
  oval(cx, cy, s * 0.38f * wide, s * 0.38f, GOLD);
  if (s > 6) oval(cx - s * 0.08f * wide, cy - s * 0.08f, s * 0.16f * wide, s * 0.2f, RGB(255, 244, 176));
}

// ---- The scene ----

// The road at the end of a segment: on the screen, then its middle in metres from the camera and its direction. s = 0: not seen.
typedef struct { float x, y, s; int clip; float dist, middle, turn; } seen_t;

// Between two ends of a segment: from x1 to x2 metres beside the middle, y1 and y2 above the road.
static void panel(const seen_t *a, const seen_t *b, float x1, float y1, float x2, float y2, uint16_t color) {
  POLY(color, a->x + x1 * a->s, a->y - y1 * a->s, b->x + x1 * b->s, b->y - y1 * b->s, b->x + x2 * b->s, b->y - y2 * b->s, a->x + x2 * a->s, a->y - y2 * a->s);
}

// The walls between two ends of a segment, in the tunnel also its ceiling.
static void draw_walls(const seen_t *a, const seen_t *b, int i) {
  bool inside = in_tunnel(i);
  float high = inside ? 5.6f : 0.9f;
  if (inside) panel(a, b, -WALL, high, WALL, high, RGB(33, 25, 71));
  BOTH(e) {
    panel(a, b, e * WALL, 0, e * WALL, high, e < 0 ? RGB(52, 43, 102) : RGB(79, 66, 141));
    if (b->s > 3) panel(a, b, e * WALL, inside ? 2.4f : high - 0.16f, e * WALL, inside ? 2.8f : high, i >> 1 & 1 ? CYAN : PINK);
  }
  if (inside && i % 6 == 0) panel(a, b, -1, high, 1, high, RGB(255, 232, 176)); // lights on the ceiling
  if (!inside || i != tunnel[0]) return;
  float x = a->x, y = a->y, s = a->s, w = s * WALL, top = y - s * 8; // the front
  uint16_t stone = RGB(64, 52, 120);
  BOTH(e) box(e < 0 ? x - w - s * 26 : x + w, top, s * 26, y - top, stone);
  box(x - w, top, w * 2, s * 2.4f, stone);
  box(x - w - s * 26, top, s * 52 + w * 2, s * 0.3f, PINK);
  box(x - w - s * 0.3f, y - s * 5.9f, w * 2 + s * 0.6f, s * 0.3f, CYAN);
  BOTH(e) box(x + e * (w + s * 0.15f) - s * 0.15f, y - s * 5.9f, s * 0.3f, s * 5.9f, CYAN);
}

static struct { // the picture being drawn
  float cam_z, cam_y;
  int first; // segment
  seen_t seen[VIEW + 1];
} view;

static int haze_at(int n) { return clamp((n - 8) * 0.55f, 0, 20); }

// Near to far: each strip fills only what nearer ones left free. Returns the rows above the road.
static int draw_road(float cam_x) {
  int free = LCD_H, start = below((view.cam_z + NEAR) / SEG);
  float middle = 0, turned = 0, z = NEAR, s = FOCAL / z, x = 160 - cam_x * s, y = HORIZON + (view.cam_y - ground(view.cam_z + z)) * s;
  memset(view.seen, 0, sizeof view.seen);
  view.seen[start - view.first] = (seen_t){x, y, s, LCD_H, z, -cam_x, turned};
  for (int i = start; i < view.first + VIEW; i++) {
    float far = (i + 1) * SEG - view.cam_z, length = far - z;
    middle += turned * length + curve[i] * length * length / 2;
    turned += curve[i] * length;
    float s2 = FOCAL / far, x2 = 160 + (middle - cam_x) * s2, y2 = HORIZON + (view.cam_y - height[i + 1]) * s2;
    if (y2 < free) {
      int top = nearest(fmaxf(0, y2)), band = i >> 1 & 1;
      haze = haze_at(i - view.first);
      uint16_t grass = fade(look->grass[band]), tar = fade(look->tar[band]), edge = fade(look->edge[band]), line = fade(RGB(224, 208, 255));
      for (int r = top; r < free; r++) {
        float t = y > y2 ? clamp((r + 0.5f - y2) / (y - y2), 0, 1) : 0, cx = x2 + (x - x2) * t, w = (s2 + (s - s2) * t) * ROAD;
        span(0, cx - w * 1.12f, r, grass);
        span(cx + w * 1.12f, LCD_W, r, grass);
        span(cx - w * 1.12f, cx - w, r, edge);
        span(cx + w, cx + w * 1.12f, r, edge);
        span(cx - w, cx + w, r, tar);
        if (i == finish || i == LINE)
          for (int k = t > 0.5f; k < 10; k += 2) span(cx - w + k * w / 5, cx - w + (k + 1) * w / 5, r, line); // chequered
        else if (band)
          BOTH(lane) span(cx + (lane / 3.0f - 0.018f) * w, cx + (lane / 3.0f + 0.018f) * w, r, line);
      }
      if (top < free) free = top;
    }
    view.seen[i + 1 - view.first] = (seen_t){x2, y2, s2, free, far, middle - cam_x, turned};
    z = far, s = s2, x = x2, y = y2;
  }
  haze = 0;
  return free;
}

typedef struct { float dist; int i; } moving_t; // -1 = the player, 0..3 = rivals, from 10 on: comets and mines

static void draw_moving(moving_t c, float now) {
  // The road at this distance, between the two ends of its segment.
  int n = below((view.cam_z + c.dist) / SEG) + 1 - view.first;
  const seen_t *far = &view.seen[n], *near = &view.seen[n - 1]; // dist, middle and turn are 0 if it is not seen
  float t = (c.dist - near->dist) / (far->dist - near->dist), px_m = FOCAL / c.dist;
  float middle = near->middle + (far->middle - near->middle) * t, turned = near->turn + (far->turn - near->turn) * t;
  haze = 0;
  clip_y = c.i >= 0 && n > 1 && view.seen[n - 2].s > 0 ? view.seen[n - 2].clip : LCD_H;
  if (c.i < 0) {
    draw_player(middle + g.x, ground(g.z) - view.cam_y, now);
  } else if (c.i >= 10) {
    const shot_t *s = &g.shots[c.i - 10];
    float fly = flight(s), high = s->kind == MINE ? sinf(fly * PI) * 5 : 0;
    draw_shot(s, 160 + (middle + s->from_x * (1 - fly) + s->x * fly) * px_m, HORIZON + (view.cam_y - ground(view.cam_z + c.dist) - high) * px_m, px_m, now);
  } else {
    const rival_t *r = &g.rivals[c.i];
    float lean = clamp(r->vx / 8 + curve[(int)(r->z / SEG)] * 50, -1, 1);
    haze = clamp((n - 8) * 0.4f, 0, 12);
    draw_model(&rival_models[c.i], &(pose_t){
      .x = middle + r->x, .y = ground(r->z) - view.cam_y, .z = c.dist, .up = sinf(now * 5 + c.i) * 0.04f,
      .yaw = r->stun > 0 ? remainderf(r->stun * 9, 2 * PI) : turned + lean * 0.35f, .roll = lean * 0.3f, .pitch = 0.02f,
      .power = r->speed / MAX_SPEED * (r->turbo ? 2 : 1), .turbo = r->turbo, .weak = r->stun > 0,
    }, now);
    if (r->stun > 0.8f) draw_blast(160 + (middle + r->x) * px_m, HORIZON + (view.cam_y - ground(r->z) - 0.6f) * px_m, px_m * 1.8f, (STUN - r->stun) / 0.5f);
  }
}

// now in seconds runs the animations, also while the car waits.
static void draw_scene(float now) {
  view.cam_z = g.z - CAR_Z;
  view.cam_y = camera_height();
  view.first = below(view.cam_z / SEG);
  haze = 0;
  clip_y = LCD_H;
  int free = draw_road(g.x * 0.8f);
  lcd_restore(0, 0, LCD_W, free);
  clip_y = free < HORIZON ? free : HORIZON;
  look->passing(now);
  draw_mountains(free);

  moving_t moving[1 + RIVALS + MAX_SHOTS];
  int count = 0, next = 0;
  for (int k = -1; k < g.rival_count + g.shot_count; k++) {
    int shot = k - g.rival_count;
    moving_t m = {CAR_Z, k};
    if (shot >= 0) {
      const shot_t *s = &g.shots[shot];
      m = (moving_t){s->from_z + (s->z - s->from_z) * flight(s) - view.cam_z, 10 + shot};
      if (s->kind == COMET) m.dist = s->z - view.cam_z;
    } else if (k >= 0) m.dist = g.rivals[k].z - view.cam_z;
    if (m.dist <= (shot >= 0 ? 2.5f : 3.5f) || m.dist >= (VIEW - 2) * SEG) continue;
    int at = count++;
    for (; at && moving[at - 1].dist < m.dist; at--) moving[at] = moving[at - 1]; // far to near
    moving[at] = m;
  }

  // Things, far to near, with the cars between them.
  for (int n = VIEW; n > 0; n--) {
    const seen_t *p = &view.seen[n], *nearer = &view.seen[n - 1];
    int i = view.first + n;
    if (p->s == 0) continue;
    while (next < count && moving[next].dist > p->dist) draw_moving(moving[next++], now);
    haze = haze_at(n);
    if (tracks[track].walls && nearer->s > 0) {
      clip_y = nearer->clip;
      draw_walls(nearer, p, i - 1);
    }
    if (p->dist < 2.5f) continue;
    clip_y = p->clip; // nearer road hides what is behind a crest
    draw_coin(i, p->x, p->y, p->s, now);
    for (int side = 0; side < 2; side++) {
      float x = p->x + (side ? PICKUP_X : -PICKUP_X) * p->s;
      if (!pickups[i][side] || g.taken[i] & (side ? 4 : 2)) continue;
      oval(x, p->y, p->s * 0.7f, p->s * 0.13f, SHADOW);
      draw_power(pickups[i][side], x, p->y - p->s * (1.15f + sinf(now * 4 + side * 2) * 0.12f), p->s * 0.75f);
    }
    thing_t things[MAX_THINGS];
    int thing_count = things_at(i, things);
    for (int k = 0; k < thing_count; k++) draw_thing(&things[k], p->x, p->y, p->s, i, now);
  }
  while (next < count) draw_moving(moving[next++], now);
  clip_y = LCD_H;
  haze = 0;
}

static const char *const places[] = {"1st", "2nd", "3rd", "4th", "5th"};

static void draw_hud(void) {
  static const uint16_t levels[MAX_COMBO] = {WHITE, CYAN, RGB(120, 255, 144), GOLD, PINK};
  char s[16];
  int level = combo();
  uint16_t back = track == HARBOUR || track == NEBULA ? DARK : INK; // to be seen at night
  snprintf(s, sizeof s, "%d", g.score);
  text(6, 4, 1, WHITE, s);
  snprintf(s, sizeof s, "x%d", level);
  text(6, 22, 1, levels[level - 1], s);
  pill(28, 27, 44, 7, 3, back); // how far to the next level
  float part = level == MAX_COMBO ? 1 : g.chain % CHAIN / (float)CHAIN;
  if (part > 0) pill(30, 29, 40 * part, 3, 1, levels[level - 1]);
  centered(4, 1, position() == 1 ? GOLD : WHITE, places[position() - 1]);

  if (g.finished == 0) { // the held power-up right above its button, below it the meter that earns a nitro
    if (g.power != NONE) {
      const char *name = power_names[g.power];
      draw_power(g.power, 284, 196, g.time - g.picked_at < 0.5f ? 15 : 12);
      text(285 - (int)strlen(name) * 9 / 2, 212, 1, power_colors[g.power], name);
    }
    pill(256, 230, 60, 8, 3, back);
    float left = g.boost > 0 ? g.boost / BOOST_TIME : g.shield > 0 ? g.shield / SHIELD_TIME : g.charge / (float)FULL;
    if (left > 0) pill(258, 232, 56 * left, 4, 1, g.boost > 0 ? PINK : g.shield > 0 ? CYAN : GOLD);
    float soon = danger(); // a comet from behind
    if (soon < 3 && fmodf(g.time, 0.2f) < 0.13f) centered(204, 1, RED, soon < 0.65f && g.shield == 0 ? "JUMP NOW!" : "! COMET !");
  }
  float done = 56 * progress(g.z); // how much of the track is behind the car
  pill(256, 8, 60, 6, 3, back);
  box(258, 10, done, 2, WHITE);
  box(256 + done, 8, 4, 6, HULL);
}

// Bronze, silver, gold: the ones won so far, and what the next one takes.
static void draw_medals(int y, int score) {
  static const char *const names[] = {"BRONZE", "SILVER", "GOLD"};
  static const uint16_t metals[] = {RGB(224, 136, 72), RGB(208, 216, 232), GOLD};
  int won = medal(score);
  char next[24] = "GOLD MEDAL!";
  if (won < 3) snprintf(next, sizeof next, "%s AT %d", names[won], tracks[track].medals[won]);
  int left = 160 - (66 + (int)strlen(next) * 9) / 2;
  for (int k = 0; k < 3; k++) {
    float x = left + 8 + k * 19;
    uint16_t color = k < won ? metals[k] : DARK;
    oval(x, y + 8, 8, 8, INK);
    oval(x, y + 8, 6.5f, 6.5f, mix(color, INK, 8));
    oval(x + 0.5f, y + 7.5f, 4.5f, 4.5f, color);
    if (k < won) box(x - 2, y + 4, 2, 3, WHITE);
  }
  text(left + 66, y, 1, won ? metals[won - 1] : WHITE, next);
}

// ---- Flow ----

static bool cup;         // Grand Prix instead of a single race
static int cup_round, total; // of the Grand Prix

static float seconds(void) { return play_ms() % 1000000 / 1000.0f; } // small enough for a float to stay exact
static save_t race_save(void) { return SAVE_HOVER + track * VEHICLE_COUNT + vehicle; } // a best score per track and vehicle
static save_t cup_save(void) { return SAVE_HOVER_CUP + vehicle; }

// What the buttons do, written right above them.
static void hints(const char *menu, const char *up, const char *down, const char *left, const char *right) {
  lcd_fill(0, 220, LCD_W, LCD_H - 220, INK);
  button_hints((const char *const[5]){menu, up, down, left, right}, WHITE);
}
static void driving_hints(void) { hints(0, "JUMP", 0, 0, "POWER"); }

// The sandbox's levels are far too bright for the real LEDs.
static led_rgb_t led(int r, int green, int b) { return (led_rgb_t){(r * 2 + 6) / 7, (green * 2 + 6) / 7, (b * 2 + 6) / 7}; }

// Lights run down both sides with the road; the side being steered to is brighter.
static void draw_leds(void) {
  led_rgb_t leds[LED_COUNT];
  float soon = danger(); // flashes faster as the comet comes closer
  bool comet = soon < 3 && fmodf(g.time, 0.1f + soon * 0.15f) < 0.05f + soon * 0.07f;
  for (int i = 0; i < LED_COUNT; i++) {
    int up = i < 7 ? 6 - i : i - 7, power = 12 + 50 * fmaxf(0, i < 7 ? -g.steer : g.steer);
    if (g.time - g.hit_at < 0.5f) leds[i] = led(140, 0, 0);
    else if (comet) leds[i] = led(130, 0, 0);
    else if (g.shield > 0) leds[i] = led(0, 40, 100);
    else if (g.boost > 0) leds[i] = (up + (int)(g.time * 20)) % 3 ? led(110, 20, 50) : led(120, 90, 0);
    else if (g.time - g.bumped_at < 0.4f || g.time - g.scraped_at < 0.1f) leds[i] = led(90, 70, 0);
    else if (g.time - g.coin_at < 0.12f) leds[i] = led(80, 60, 0);
    else if (g.time - g.news_at < 0.5f) leds[i] = led(0, 80, 60); // overtaken somebody
    else if (g.grass) leds[i] = led(50, 20, 0);
    else if (g.air) leds[i] = led(0, 40, 70);
    else leds[i] = (up + (int)(g.z / 5)) % 3 == 0 ? led(power, 0, power / 2) : led(0, power / 4, 0);
  }
  badge_leds(leds);
}

// Another track, with its sky.
static void go_to(int which) {
  select_track(which);
  paint_sky();
}

// Shows the waiting car until a button; true to play, false to leave.
static bool title(void) {
  static const uint16_t colors[VEHICLE_COUNT] = {CYAN, GOLD, PINK};
  char s[48];
  go_to(cup ? cup_order[0] : track);
  while (1) {
    new_game(1);
    int best = save_load(cup ? cup_save() : race_save());
    uint8_t pressed = 0;
    while (!pressed) {
      draw_scene(seconds());
      centered(10, 2, GOLD, "HOVER HAVOC");
      if (cup) {
        centered(48, 1, GOLD, "GRAND PRIX");
        snprintf(s, sizeof s, "%d RACES, FASTER AND FASTER", TRACK_COUNT);
        centered(68, 1, WHITE, s);
        snprintf(s, sizeof s, "ONLY THE TOP %d GOES ON", PODIUM);
        centered(86, 1, WHITE, s);
      } else {
        draw_map();
        centered(48, 1, WHITE, tracks[track].name);
        draw_medals(66, best);
      }
      int n = snprintf(s, sizeof s, "%s - %s", vehicles[vehicle].name, vehicles[vehicle].level);
      if (best) snprintf(s + n, sizeof s - n, "   BEST %d", best);
      centered(198, 1, colors[vehicle], s);
      hints("EXIT", cup ? 0 : "TRACK", "CAR", cup ? "SINGLE" : "CUP", "START");
      leds_rainbow(badge_ms() / 12);
      pressed = badge_frame();
    }
    if (pressed & BTN_MENU) return false;
    if (pressed & BTN_UP && !cup) go_to((track + 1) % TRACK_COUNT);
    if (pressed & BTN_DOWN) vehicle = (vehicle + 1) % VEHICLE_COUNT;
    if (pressed & BTN_LEFT) {
      cup = !cup;
      go_to(cup_order[0]);
    }
    if (pressed & BTN_RIGHT) {
      cup_round = total = 0;
      return true;
    }
  }
}

#define LIGHT 800 // ms from one start light to the next

// Three lights, one after the other, then GO. The LEDs climb with them. False when the player leaves.
static bool countdown(void) {
  char s[40];
  new_game(cup ? cup_heat(cup_round) : 1);
  uint32_t start = play_ms();
  for (int t = 0; t < 3 * LIGHT; t = play_ms() - start) {
    static const uint8_t lit[] = {2, 4, 7};
    const uint8_t *c = look->signal_led;
    led_rgb_t leds[LED_COUNT];
    draw_scene(seconds());
    draw_signal(1 + t / LIGHT, seconds());
    driving_hints();
    snprintf(s, sizeof s, "RACE %d OF %d: %s", cup_round + 1, TRACK_COUNT, tracks[track].name);
    if (cup) centered(180, 1, GOLD, s);
    centered(198, 1, CYAN, "TILT TO STEER");
    for (int i = 0; i < LED_COUNT; i++) leds[i] = (i < 7 ? 6 - i : i - 7) < lit[t / LIGHT] ? led(c[0], c[1], c[2]) : (led_rgb_t){0};
    badge_leds(leds);
    uint8_t pressed = play_frame();
    if (pressed & BTN_EXIT) return false;
    if (pressed & BTN_RIGHT) launch((3 * LIGHT - (int)(play_ms() - start)) / 1000.0f);
  }
  return true;
}

// What the race was worth, over the parked car.
static void draw_result(int best, int best_total, bool out) {
  char s[48];
  int score = cup ? total : g.score, before = cup ? best_total : best, tenths = nearest(g.finished * 10);
  snprintf(s, sizeof s, "%d", score);
  centered(94, 3, GOLD, s);
  snprintf(s, sizeof s, "BEST %d", before);
  centered(146, 1, score > before ? GOLD : WHITE, score > before ? "NEW BEST!" : s);
  if (out) snprintf(s, sizeof s, "ONLY THE TOP %d GOES ON", PODIUM);
  else snprintf(s, sizeof s, "RACE %d OF %d: %d", cup_round + 1, TRACK_COUNT, g.score);
  if (cup) centered(170, 1, WHITE, s);
  else draw_medals(170, g.score);
  snprintf(s, sizeof s, "%s +%d   %d coins   %d.%d s", places[g.place - 1], prize[g.place - 1], g.coins, tenths / 10, tenths % 10);
  centered(198, 1, WHITE, s);
}

typedef enum { AGAIN, TITLE, LEAVE } next_t;

static next_t race(void) {
  int best = save_load(race_save()), best_total = save_load(cup_save());
  uint32_t last = play_ms(), owed = 0;
  bool jump = false, use = false, saved = false;
  while (1) {
    uint32_t now = play_ms();
    owed += now - last < 100 ? now - last : 100;
    last = now;
    float right, down;
    if (!badge_tilt(&right, &down)) right = 0;
    for (; owed >= STEP_MS; owed -= STEP_MS) {
      step(right, jump, use);
      jump = use = false;
    }
    bool finished = g.finished > 0;
    if (finished && !saved) {
      saved = true;
      if (g.score > best) save_store(race_save(), g.score);
      if (cup && (total += g.score) > best_total) save_store(cup_save(), total); // after every race, so that leaving early loses nothing
    }
    draw_scene(seconds());
    draw_hud();
    bool over = finished && g.speed == 0, out = cup && g.place > PODIUM, won = cup && !out && cup_round == TRACK_COUNT - 1, next = cup && !out && !won;
    if (!finished && g.time < 4) driving_hints();
    if (!finished && g.time < 0.9f) {
      draw_signal(4, seconds());
      centered(66, 2, GOLD, "GO!");
    }
    if (finished) {
      centered(44, 3, out ? RED : PINK, out ? "OUT!" : won ? "CHAMPION!" : "FINISH!");
      if (out) leds_all(17, 0, 0);
      else leds_rainbow(now / 4);
    } else if (g.time < 0.5f) leds_all(0, 26, 6);
    else draw_leds();
    if (over) {
      draw_result(best, best_total, out);
      hints("EXIT", 0, next ? 0 : "CHANGE", 0, next ? "NEXT" : "AGAIN");
    }
    bool resting = over && !next; // nothing left to lose: a click leaves, else MENU must be held
    uint8_t pressed = resting ? badge_frame() : play_frame();
    if (pressed & (resting ? BTN_MENU : BTN_EXIT)) return LEAVE;
    if (over && pressed & BTN_RIGHT) {
      if (next) cup_round++;
      else cup_round = total = 0;
      if (cup) go_to(cup_order[cup_round]);
      return AGAIN;
    }
    if (resting && pressed & BTN_DOWN) return TITLE; // to choose another track or car
    if (pressed & BTN_UP) jump = true;
    if (pressed & BTN_RIGHT) use = true;
  }
}

void hover_run(void) {
  while (title()) {
    next_t next = AGAIN;
    while (next == AGAIN) next = countdown() ? race() : LEAVE;
    if (next == LEAVE) return;
  }
}
