// Owlwell: a stone owl shoots glowing seeds into a chain that rolls towards a dark well.
// OWLWELL.md explains the rules and the numbers, owlwell_tuning.h sets the feel, owlwell_levels.txt has the levels.
// Units: pixels and seconds. Angles are in degrees for the owl and in 256ths of a turn for the tracks, clockwise from the right.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include "owlwell_font.h"
#include "owlwell_tuning.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define TOP 18 // the strip above the playfield
#define CHAPTERS 4
#define LEVELS 24 // six per chapter
#define COLOURS 6
#define TRACKS 2
#define MAX_LENGTH 1420 // px per track
#define MAX_SEEDS 128   // per chain
#define MAX_TUNNELS 4
#define SHOTS 4
#define R (SEED / 2)

#define GOLD RGB(255, 208, 96)
#define PALE RGB(232, 238, 250)
#define GREY RGB(136, 150, 184)
#define DIM RGB(72, 82, 110)
#define NIGHT RGB(12, 16, 28)
#define SKY RGB(120, 206, 236)
#define ORANGE RGB(255, 112, 64)
#define LILAC RGB(190, 150, 255)

static float clamp(float v, float a, float b) { return fmaxf(a, fminf(b, v)); }
static int nearest(float v) { return floorf(v + 0.5f); }
static float sine[256];
static float sin_of(int a) { return sine[a & 255]; }
static float cos_of(int a) { return sine[(a + 64) & 255]; }
static uint32_t hash(uint32_t n) {
  n = (n ^ n >> 15) * 0x2C1B3C6D;
  n = (n ^ n >> 12) * 0x297A2D39;
  return n ^ n >> 15;
}
static float chance(void) { return rnd(10000) / 10000.0f; }

// ---- Levels ----

static const char level_text[] = {
#embed "owlwell_levels.txt"
  , 0
};

enum { UNDER = 1, DECK = 2 }; // something may cover this spot; it covers another track
typedef struct { int16_t x, y; uint8_t heading, flags; } spot_t; // position in 16ths of a pixel
typedef struct { spot_t spot[MAX_LENGTH + 1]; int length; } track_t;

static struct {
  int number; // from 1; 0 is the title screen
  char name[20], chapter[20];
  int colours, goal, seconds;
  float speed;
  int owl_x, owl_y;
  int tracks, tunnels;
  struct { uint8_t track; int16_t from, to; } tunnel[MAX_TUNNELS];
} level;
static track_t track[TRACKS];

// One bit per pixel: a tunnel or a bridge covers it, a tunnel stops shots there.
enum { COVER, SLAB, MASKS };
static uint8_t masks[MASKS][LCD_H][LCD_W / 8];
static bool masked(int mask, int x, int y) {
  return x >= 0 && x < LCD_W && y >= 0 && y < LCD_H && masks[mask][y][x / 8] >> x % 8 & 1;
}
static void set_mask(int mask, int x, int y) { masks[mask][y][x / 8] |= 1 << x % 8; }

static bool in_groove(float x, float y, float margin) {
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i <= track[k].length; i += 4)
      if (fabsf(track[k].spot[i].x / 16.0f - x) < margin && hypotf(track[k].spot[i].x / 16.0f - x, track[k].spot[i].y / 16.0f - y) < margin) return true;
  return false;
}

// Joins the points with a centripetal Catmull-Rom curve and stores a spot per pixel of its length.
static void build_track(track_t *t, float p[][2], int count) {
  float done = 0, last_x = p[1][0], last_y = p[1][1];
  t->length = 0;
  t->spot[0] = (spot_t){.x = nearest(last_x * 16), .y = nearest(last_y * 16)};
  for (int i = 0; i < 2; i++) { // the curve needs a point before the first and after the last
    p[0][i] = 2 * p[1][i] - p[2][i];
    p[count + 1][i] = 2 * p[count][i] - p[count - 1][i];
  }
  for (int i = 1; i < count; i++) {
    float k[4] = {0};
    for (int j = 1; j < 4; j++) k[j] = k[j - 1] + sqrtf(hypotf(p[i + j - 1][0] - p[i + j - 2][0], p[i + j - 1][1] - p[i + j - 2][1])) + 1e-3f;
    int steps = 3 * hypotf(p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1]) + 3;
    for (int s = 1; s <= steps; s++) {
      float at = k[1] + (k[2] - k[1]) * s / steps, q[4][2];
      memcpy(q, p[i - 1], sizeof q);
      for (int n = 1; n < 4; n++) // Neville's scheme, whose middle step keeps to the inner two points
        for (int j = 0; j < 4 - n; j++) {
          int a = n == 3 ? 1 : j, b = n == 3 ? 2 : j + n;
          float f = (at - k[a]) / (k[b] - k[a]);
          for (int c = 0; c < 2; c++) q[j][c] += (q[j + 1][c] - q[j][c]) * f;
        }
      float x = q[0][0], y = q[0][1], step = hypotf(x - last_x, y - last_y);
      while (done + step >= 1 && t->length < MAX_LENGTH) {
        float f = (1 - done) / step;
        last_x += (x - last_x) * f, last_y += (y - last_y) * f;
        t->spot[++t->length] = (spot_t){.x = nearest(last_x * 16), .y = nearest(last_y * 16)};
        step = hypotf(x - last_x, y - last_y);
        done = 0;
      }
      done += step;
      last_x = x, last_y = y;
    }
  }
  for (int i = 0; i <= t->length; i++) {
    const spot_t *a = &t->spot[i > 3 ? i - 3 : 0], *b = &t->spot[i + 3 < t->length ? i + 3 : t->length];
    t->spot[i].heading = nearest(atan2f(b->y - a->y, b->x - a->x) * 128 / PI);
  }
}

// Where tracks cross, the later part leads over the earlier one.
static void find_bridges(void) {
  for (int a = 0; a < level.tracks; a++)
    for (int b = a; b < level.tracks; b++)
      for (int i = 0; i <= track[a].length; i += 2)
        for (int j = a == b ? i + 40 : 0, skip; j <= track[b].length; j += skip) {
          const spot_t *p = &track[a].spot[i], *q = &track[b].spot[j];
          int dx = p->x - q->x, dy = p->y - q->y;
          int far = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) / 16 - 18; // a pixel along the track is at most a pixel nearer
          skip = far > 2 ? far & ~1 : 2;
          if (dx * dx + dy * dy > 17 * 17 * 256) continue;
          for (int k = 0; k < 2; k++) {
            if (i + k <= track[a].length) track[a].spot[i + k].flags |= UNDER;
            if (j + k <= track[b].length) track[b].spot[j + k].flags |= DECK;
          }
        }
}

static const char *copy_line(const char *p, char *to, int size) {
  while (*p == ' ') p++;
  while (*p && *p != '\n') {
    if (size > 1) *to++ = *p, size--;
    p++;
  }
  *to = 0;
  return p;
}

// Level 0 is the title screen's track. The file's last line is "end".
static void load_level(int number) {
  static float points[96][2]; // with room for one before the first and one after the last
  int count = 0, at = -1;
  memset(&level, 0, sizeof level);
  level.number = number;
  for (const char *p = level_text; at <= number;) {
    char word[12];
    int n = 0, v[8] = {0};
    while (*p == ' ') p++;
    for (; *p > ' '; p++)
      if (n < 11) word[n++] = *p;
    word[n] = 0;
    if (!strcmp(word, "level") || !strcmp(word, "end")) at++;
    if (count && (at > number || !strcmp(word, "track"))) {
      build_track(&track[level.tracks++], points, count);
      count = 0;
    }
    if (!strcmp(word, "chapter") && at < number) p = copy_line(p, level.chapter, sizeof level.chapter);
    else if (!strcmp(word, "level") && at == number) p = copy_line(p, level.name, sizeof level.name);
    else if (at == number && *word != '#')
      for (int i = 0; i < 8; i++) {
        while (*p == ' ') p++;
        if (*p != '-' && (*p < '0' || *p > '9')) break;
        v[i] = strtol(p, (char **)&p, 10);
      }
    while (*p++ != '\n') {}
    if (at != number) continue;
    if (!strcmp(word, "rules")) level.colours = v[0], level.speed = v[1], level.goal = v[2], level.seconds = v[3];
    if (!strcmp(word, "owl")) level.owl_x = v[0], level.owl_y = v[1];
    if (!strcmp(word, "at")) count++, points[count][0] = v[0], points[count][1] = v[1];
    if (!strcmp(word, "tunnel")) {
      level.tunnel[level.tunnels].track = level.tracks;
      level.tunnel[level.tunnels].from = v[0];
      level.tunnel[level.tunnels++].to = v[1];
    }
    if (!strcmp(word, "spiral")) { // centre; radii and angle at the start; radii and angle at the end
      int steps = abs(v[7] - v[4]) / 25 + 1;
      for (int i = 0; i <= steps; i++) {
        float f = (float)i / steps, a = (v[4] + (v[7] - v[4]) * f) * PI / 180;
        count++;
        points[count][0] = v[0] + (v[2] + (v[5] - v[2]) * f) * cosf(a);
        points[count][1] = v[1] + (v[3] + (v[6] - v[3]) * f) * sinf(a);
      }
    }
  }
  for (int i = 0; i < level.tunnels; i++)
    for (int d = level.tunnel[i].from - 10; d <= level.tunnel[i].to + 10; d++) track[level.tunnel[i].track].spot[d].flags |= UNDER;
  find_bridges();
}

// ---- Rules ----

enum { REWIND = 1, SLOW, FOCUS, BLAST, POWERS };
typedef struct {
  float d;      // of its centre along the track
  float width;  // grows from 0 to SEED while the neighbours make room
  float ox, oy; // where a shot landed, from its place on the track; fades meanwhile
  float pull;   // speed towards the seed behind, kept in the last seed of a segment
  float marked; // seconds left for the power
  float x, y;   // on the screen
  uint8_t colour, power, combo; // combo: how many bursts led to the gap behind it
  bool linked;  // touches the seed behind. A segment is a run of linked seeds
  bool fresh, met, dead, hidden;
} seed_t;
typedef struct {
  seed_t seed[MAX_SEEDS]; // the first is the one nearest to the well
  int count, last, repeats; // colour of the newest seed
  bool rush;
  float knock;
} chain_t;
typedef struct { bool on, coin; float x, y, dx, dy; int colour, gap; } shot_t;
typedef enum { PLAYING, WON, LOST } fate_t;

static chain_t chains[TRACKS];
static struct {
  bool endless, full; // full: the bar is, so no new seeds enter
  fate_t fate;
  int number, wave, lives, score, wave_score, streak, best_step, next_life;
  int seed_points, combo_points, extra_points;
  float speed, time, angle, turn_time, reload, swapped;
  int colours, current, next;
  int turn;          // -1, 0 or 1: the arrows
  float power[POWERS], roll_back, mark_in, coin_in, coin, coin_x, coin_y;
  shot_t shot[SHOTS];
} g;
static struct { int cleared, level, lives, banked; } saved; // what survives power off, except for the tables

// Pictures of what happened. Only drawing reads them.
#define MAX_SPARKS 64
#define POPUPS 5
enum { BURST, BOOM, LOSS };
static struct { float x, y, t; uint8_t kind, colour; } sparks[MAX_SPARKS];
static struct { char text[24], more[16]; float x, y, t; uint16_t colour; bool big; } popups[POPUPS];
static int spark_next, popup_next;
static float flash; // the LEDs, in the colour of the last burst
static uint16_t flash_colour;

static void spark(int kind, float x, float y, int colour) {
  sparks[spark_next].kind = kind;
  sparks[spark_next].x = x, sparks[spark_next].y = y, sparks[spark_next].t = 0;
  sparks[spark_next].colour = colour;
  spark_next = (spark_next + 1) % MAX_SPARKS;
}

// Beside the place it is about, on the owl's side.
static void popup(float x, float y, uint16_t colour, bool big, const char *text, const char *more) {
  float dx = level.owl_x - x, dy = level.owl_y - y, d = hypotf(dx, dy) + 1;
  if (d < 60) dx = dy = 0; // already next to the owl
  x = clamp(x + dx / d * 36, 40, LCD_W - 40);
  y = clamp(y + dy / d * 26, TOP + 14, LCD_H - 24);
  for (int k = 0; k < POPUPS; k++)
    for (int i = 0; i < POPUPS; i++)
      if (popups[i].t > 0 && fabsf(popups[i].x - x) < 60 && fabsf(popups[i].y - y) < 22) y = popups[i].y + (y > 200 ? -24 : 24);
  popups[popup_next].x = x, popups[popup_next].y = y, popups[popup_next].t = big ? 1.3f : 0.9f;
  popups[popup_next].colour = colour, popups[popup_next].big = big;
  snprintf(popups[popup_next].text, sizeof popups->text, "%s", text);
  snprintf(popups[popup_next].more, sizeof popups->more, "%s", more);
  popup_next = (popup_next + 1) % POPUPS;
}

static void add_points(int points, int *kind) {
  g.score += points;
  g.wave_score += points;
  *kind += points;
}

// Before the start and behind the well the track goes on straight.
static uint8_t place(const track_t *t, float d, float *x, float *y) {
  float in = clamp(d, 0, t->length);
  int i = in < t->length ? (int)in : t->length - 1;
  const spot_t *a = &t->spot[i], *b = a + 1;
  *x = (a->x + (b->x - a->x) * (in - i)) / 16 + cos_of(a->heading) * (d - in);
  *y = (a->y + (b->y - a->y) * (in - i)) / 16 + sin_of(a->heading) * (d - in);
  return a->heading;
}

static float gap_of(const seed_t *s) { return (s[0].width + s[1].width) / 2; } // between centres when it touches the one behind

static void place_seeds(void) {
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i < chains[k].count; i++) {
      seed_t *s = &chains[k].seed[i];
      float left = 1 - s->width / SEED;
      place(&track[k], s->d, &s->x, &s->y);
      s->hidden = s->d < 0 || (track[k].spot[(int)fminf(s->d, track[k].length)].flags & UNDER && masked(COVER, s->x, s->y));
      s->x += s->ox * left, s->y += s->oy * left;
    }
}

static int colour_seen(void) { // bit mask
  int seen = 0;
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i < chains[k].count; i++)
      if (chains[k].seed[i].d > 0) seen |= 1 << chains[k].seed[i].colour;
  return seen;
}

// Only colours on the track; before the first seed arrives, any of the level's.
static int pick_colour(int seen) {
  if (!seen) return rnd(g.colours);
  int skip = rnd(__builtin_popcount(seen)), c = 0;
  while (!(seen >> c & 1) || skip--) c++;
  return c;
}

static void add_seeds(int k) {
  chain_t *c = &chains[k];
  if (!c->count) c->rush = true; // never let the player wait
  while (!g.full && c->count < MAX_SEEDS - 20) {
    seed_t *rear = c->count ? &c->seed[c->count - 1] : 0;
    float d = rear ? rear->d - (rear->width + SEED) / 2 : -R;
    if (d < -R) return;
    bool touches = rear && d < SEED;
    int colour = c->last;
    if (c->repeats || rnd(100) >= SAME_AGAIN) {
      colour = (c->last + 1 + rnd(g.colours - 1)) % g.colours; // any other one
      c->repeats = 0;
    } else c->repeats = 1;
    c->last = colour;
    if (touches) rear->linked = true;
    c->seed[c->count++] = (seed_t){.d = touches ? d : -R, .width = SEED, .colour = colour};
  }
}

// The run of touching seeds of one colour around seed i. Returns its length.
static int group_at(const chain_t *c, int i, int *from) {
  int a = i, b = i;
  const seed_t *s = c->seed;
  while (a > 0 && s[a - 1].linked && s[a - 1].colour == s[i].colour && !s[a - 1].dead) a--;
  while (b < c->count - 1 && s[b].linked && s[b + 1].colour == s[i].colour && !s[b + 1].dead) b++;
  *from = a;
  return b - a + 1;
}

static void kill(seed_t *s, int step) {
  if (s->dead) return;
  s->dead = true;
  s->combo = step;
  spark(BURST, s->x, s->y, s->colour);
  add_points(SEED_POINTS, &g.seed_points);
  if (!s->power) return;
  int power = s->power;
  s->power = 0;
  if (power == REWIND) g.power[REWIND] = REWIND_TIME;
  if (power == SLOW) g.power[SLOW] = SLOW_TIME;
  if (power == FOCUS) g.power[FOCUS] = FOCUS_TIME;
  if (power == BLAST) {
    int before = g.score;
    char more[16];
    float x = s->x, y = s->y;
    spark(BOOM, x, y, 0);
    for (int k = 0; k < level.tracks; k++)
      for (int i = 0; i < chains[k].count; i++) {
        seed_t *o = &chains[k].seed[i];
        if (o->d > 0 && hypotf(o->x - x, o->y - y) <= BLAST_RADIUS) kill(o, step);
      }
    snprintf(more, sizeof more, "+%d", g.score - before);
    popup(x, y, ORANGE, true, "BLAST", more);
  } else if (power < BLAST) {
    static const char *const names[] = {[REWIND] = "REWIND", [SLOW] = "SLOW", [FOCUS] = "FOCUS"};
    popup(s->x, s->y, power == REWIND ? LILAC : SKY, true, names[power], "");
  }
}

static const uint16_t seed_colours[COLOURS]; // below

// Step 0 is the shot itself, every further one a combo.
static void burst(chain_t *c, int from, int count, int step) {
  seed_t *s = &c->seed[from];
  float x = s[count / 2].x, y = s[count / 2].y;
  uint16_t colour = seed_colours[s->colour];
  char text[24], more[16];
  int points = count * SEED_POINTS + step * COMBO_POINTS;
  add_points(step * COMBO_POINTS, &g.combo_points);
  if (step) c->knock = KNOCK_TIME;
  if (step > g.best_step) g.best_step = step;
  snprintf(text, sizeof text, "COMBO %d", step);
  snprintf(more, sizeof more, "+%d", points);
  if (step) popup(x, y, colour, true, text, more);
  else popup(x, y, GOLD, false, more, "");
  flash = 1;
  flash_colour = colour;
  for (int i = 0; i < count; i++) kill(&s[i], step);
}

static void sweep_dead(chain_t *c) {
  int to = 0;
  for (int i = 0; i < c->count; i++) {
    seed_t *s = &c->seed[i];
    if (s->dead) continue;
    if (i + 1 < c->count && s[1].dead) {
      int next = i + 1, step = 0;
      while (next < c->count && c->seed[next].dead) step = c->seed[next++].combo;
      s->linked = false;
      s->pull = 0;
      s->combo = step;
    }
    c->seed[to++] = *s;
  }
  c->count = to;
}

static bool attracted(const chain_t *c, int i) { // the seed ends a segment, and the next segment starts with the same colour
  return i + 1 < c->count && !c->seed[i].linked && c->seed[i].colour == c->seed[i + 1].colour;
}

static float chain_speed(int k) {
  chain_t *c = &chains[k];
  float front = c->count ? c->seed[0].d : 0, length = track[k].length, speed = g.speed;
  if (front > END_ZONE * length) speed *= END_SPEED;
  if (g.power[SLOW] > 0) speed *= SLOW_SPEED;
  if (front >= RUSH_TO * length) c->rush = false;
  if (c->rush) speed = clamp((RUSH_TO * length - front) * RUSH_EASE, speed, RUSH_SPEED);
  return speed;
}

static void move_chain(int k) {
  chain_t *c = &chains[k];
  seed_t *s = c->seed;
  float back = g.power[REWIND] > 0 ? REWIND_SPEED : g.roll_back > 0 ? ROLL_BACK_SPEED : c->knock > 0 ? KNOCK_SPEED : 0;
  c->knock -= STEP;
  float speed = chain_speed(k);
  for (int i = c->count - 1; i >= 0; i--) {
    float grow = fminf(SEED * STEP / SLIDE_TIME, SEED - s[i].width);
    s[i].width += grow;
    if (back > 0) s[i].d -= back * STEP;
    else if (i == c->count - 1) s[i].d += speed * STEP;
    if (i > 0 && !s[i].linked && s[i - 1].linked) s[i].d -= grow / 2; // at the end of a segment it slides back into the gap
    if (i == c->count - 1) continue;
    if (!s[i].linked) {
      if (attracted(c, i)) {
        s[i].pull = fminf(s[i].pull + PULL_ACCEL * STEP, PULL_SPEED);
        s[i].d -= s[i].pull * STEP;
      } else s[i].pull = 0;
      if (s[i].d - s[i + 1].d > gap_of(&s[i])) continue;
      s[i].linked = s[i].met = true;
    }
    s[i].d = s[i + 1].d + gap_of(&s[i]);
  }
  place_seeds(); // bursts and blasts show where the seeds are now
  for (int i = 0; i < c->count; i++) {
    int from, count, step = s[i].combo + 1;
    if (s[i].met) {
      s[i].met = false;
      s[i].pull = s[i].combo = 0;
      if (!s[i].dead && s[i].colour == s[i + 1].colour && (count = group_at(c, i, &from)) >= GROUP) burst(c, from, count, step);
    }
    if (s[i].fresh && s[i].width >= SEED) {
      s[i].fresh = false;
      if (s[i].dead || (count = group_at(c, i, &from)) < GROUP) {
        if (!s[i].dead && !attracted(c, i) && !(i && attracted(c, i - 1))) g.streak = 0; // it may still become a combo
        continue;
      }
      float x = s[i].x, y = s[i].y;
      burst(c, from, count, 0);
      if (++g.streak >= STREAK_FROM) {
        char text[24], more[16];
        int points = STREAK_POINTS + STREAK_EACH * g.streak;
        add_points(points, &g.extra_points);
        snprintf(text, sizeof text, "STREAK %d", g.streak);
        snprintf(more, sizeof more, "+%d", points);
        popup(x, y, SKY, false, text, more);
      }
    }
  }
}

// How far a shot gets before it touches a seed, at most `far`.
static float cast(float x, float y, float dx, float dy, float far, int *chain, int *seed) {
  *seed = -1;
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i < chains[k].count; i++) {
      const seed_t *s = &chains[k].seed[i];
      if (s->hidden || s->dead) continue;
      float ox = s->x - x, oy = s->y - y, along = ox * dx + oy * dy, off = ox * ox + oy * oy - along * along;
      if (off >= HIT * HIT || along < 0) continue;
      float at = fmaxf(0, along - sqrtf(HIT * HIT - off));
      if (at < far || (at == far && *seed < 0)) far = at, *chain = k, *seed = i;
    }
  return far;
}

// The shot settles before or behind the seed that it touched, whichever is nearer.
static bool insert(int k, int i, float x, float y, int colour) {
  chain_t *c = &chains[k];
  seed_t *s = &c->seed[i];
  if (c->count == MAX_SEEDS) return false;
  float sx, sy;
  uint8_t heading = place(&track[k], s->d, &sx, &sy);
  bool front = (x - sx) * cos_of(heading) + (y - sy) * sin_of(heading) > 0;
  seed_t new = {.colour = colour, .fresh = true};
  new.d = s->d + (front ? s->width : -s->width) / 2;
  new.linked = front || s->linked;
  if (!front) {
    s->linked = true;
    s->pull = s->combo = 0;
    s++;
  }
  memmove(s + 1, s, (&c->seed[c->count] - s) * sizeof *s);
  c->count++;
  place(&track[k], new.d, &sx, &sy);
  new.ox = x - sx, new.oy = y - sy;
  new.x = x, new.y = y;
  *s = new;
  return true;
}

// Points for flying through a break in a chain here, 0 if there is none.
static int gap_points(float x, float y) {
  int points = 0;
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i + 1 < chains[k].count; i++) {
      const seed_t *s = &chains[k].seed[i];
      float width = s[0].d - s[1].d - SEED;
      if (s->linked || width < 1 || width > 2 * GAP_WIDE) continue;
      for (float d = fmaxf(0, s[1].d + R); d < s[0].d - R && d < track[k].length; d += 3) {
        const spot_t *p = &track[k].spot[(int)d];
        if (p->flags & UNDER || fabsf(p->x / 16.0f - x) > 4 || fabsf(p->y / 16.0f - y) > 4) continue;
        int worth = nearest((GAP_MAX - (GAP_MAX - GAP_MIN) * clamp((width - SEED) / (GAP_WIDE - SEED), 0, 1)) / 10) * 10;
        if (worth > points) points = worth;
        break;
      }
    }
  return points;
}

static void lose_shot(shot_t *s) {
  s->on = false;
  if (!s->coin) g.streak = 0;
}

static void move_shot(shot_t *s) {
  float far = (g.power[FOCUS] > 0 ? FOCUS_SPEED : SHOT_SPEED) * STEP;
  int k = 0, i;
  far = cast(s->x, s->y, s->dx, s->dy, far, &k, &i);
  for (float at = 0; at < far; at += 2) { // in small steps, so that nothing is jumped over
    float x = s->x + s->dx * at, y = s->y + s->dy * at;
    int points = gap_points(x, y);
    if (points > s->gap) s->gap = points;
    if (g.coin > 0 && hypotf(x - g.coin_x, y - g.coin_y) < COIN_RADIUS + R) {
      g.coin = 0;
      s->coin = true;
      add_points(COIN_POINTS, &g.extra_points);
      spark(BURST, g.coin_x, g.coin_y, 0);
      char more[16];
      snprintf(more, sizeof more, "+%d", COIN_POINTS);
      popup(g.coin_x, g.coin_y, GOLD, true, "COIN", more);
      flash = 1;
      flash_colour = GOLD;
    }
    if (masked(SLAB, x, y)) {
      spark(LOSS, x, y, s->colour);
      lose_shot(s);
      return;
    }
  }
  s->x += s->dx * far, s->y += s->dy * far;
  if (i >= 0) {
    s->on = false;
    if (!insert(k, i, s->x, s->y, s->colour) || !s->gap) return;
    char more[16];
    add_points(s->gap, &g.extra_points);
    snprintf(more, sizeof more, "+%d", s->gap);
    popup(s->x, s->y, GOLD, true, "GAP", more);
  } else if (s->x < -R || s->x > LCD_W + R || s->y < TOP - R || s->y > LCD_H + R) lose_shot(s);
}

#define REACH 21 // from the owl's middle to the seed in its beak

static void aim(float *dx, float *dy) {
  *dx = cosf(g.angle * PI / 180);
  *dy = sinf(g.angle * PI / 180);
}

static bool fire(void) {
  if (g.reload > 0) return false;
  for (int i = 0; i < SHOTS; i++) {
    shot_t *s = &g.shot[i];
    if (s->on) continue;
    *s = (shot_t){.on = true, .colour = g.current};
    aim(&s->dx, &s->dy);
    s->x = level.owl_x + s->dx * REACH, s->y = level.owl_y + s->dy * REACH;
    g.current = g.next;
    g.next = pick_colour(colour_seen());
    g.reload = RELOAD;
    return true;
  }
  return false;
}

static void swap(void) {
  int c = g.current;
  g.current = g.next;
  g.next = c;
  g.swapped = 1;
}

static void turn_owl(void) {
  g.turn_time = g.turn ? g.turn_time + STEP : 0;
  float speed = TURN_SLOW + (TURN_FAST - TURN_SLOW) * clamp(g.turn_time / TURN_RAMP, 0, 1);
  g.angle += g.turn * speed * STEP;
  if (g.angle < 0) g.angle += 360;
  if (g.angle >= 360) g.angle -= 360;
}

// A power appears on a seed in sight, not too near to either end.
static void mark_seed(void) {
  g.mark_in = MARK_EVERY * (0.7f + 0.6f * chance());
  for (int tries = 0; tries < 30; tries++) {
    int k = rnd(level.tracks), i = chains[k].count ? rnd(chains[k].count) : -1;
    if (i < 0) continue;
    seed_t *s = &chains[k].seed[i];
    if (s->hidden || s->power || s->fresh || s->d < 40 || s->d > END_ZONE * track[k].length) continue;
    s->power = 1 + rnd(POWERS - 1);
    s->marked = MARK_TIME;
    return;
  }
}

static void drop_coin(void) {
  g.coin_in = COIN_EVERY * (0.7f + 0.6f * chance());
  for (int tries = 0; tries < 60; tries++) { // beside a track, in the open, and now in the owl's line of fire
    int k = rnd(level.tracks), side = rnd(2) * 128 + 64, seed;
    const spot_t *p = &track[k].spot[rnd(track[k].length)];
    float x = p->x / 16.0f + cos_of(p->heading + side) * 21, y = p->y / 16.0f + sin_of(p->heading + side) * 21;
    float dx = x - level.owl_x, dy = y - level.owl_y, far = hypotf(dx, dy);
    if (x < 14 || x > LCD_W - 14 || y < TOP + 14 || y > LCD_H - 14 || far < 48) continue;
    bool open = !in_groove(x, y, 19);
    for (float at = 0; at < far; at += 4) open &= !masked(SLAB, level.owl_x + dx * at / far, level.owl_y + dy * at / far);
    if (!open || cast(level.owl_x, level.owl_y, dx / far, dy / far, far, &k, &seed) < far) continue;
    g.coin = COIN_TIME;
    g.coin_x = x, g.coin_y = y;
    return;
  }
}

static float danger(int k) { return chains[k].count ? chains[k].seed[0].d / track[k].length : 0; }

static void bar_full(void) {
  g.roll_back = ROLL_BACK_TIME;
  if (!g.endless) {
    g.full = true;
    popup(level.owl_x, level.owl_y - 42, GOLD, true, "LAST SEEDS", "");
    return;
  }
  char text[24];
  g.wave++;
  g.wave_score = 0;
  g.speed = fmaxf(g.speed, fminf(g.speed * WAVE_FASTER, WAVE_TOP_SPEED));
  if (g.colours < COLOURS) g.colours++;
  snprintf(text, sizeof text, "WAVE %d", g.wave);
  popup(level.owl_x, level.owl_y - 42, GOLD, true, text, "FASTER");
}

static void step(void) {
  if (g.fate != PLAYING) return;
  g.time += STEP;
  g.reload -= STEP;
  turn_owl();
  for (int i = 0; i < SHOTS; i++)
    if (g.shot[i].on) move_shot(&g.shot[i]);
  for (int k = 0; k < level.tracks; k++) move_chain(k);
  for (int k = 0; k < level.tracks; k++) { // a blast reaches both chains
    sweep_dead(&chains[k]);
    add_seeds(k);
    for (int i = 0; i < chains[k].count; i++) {
      seed_t *s = &chains[k].seed[i];
      if (s->power && (s->marked -= STEP) <= 0) s->power = 0;
    }
  }
  place_seeds();
  for (int i = 1; i < POWERS; i++) g.power[i] -= STEP;
  g.roll_back -= STEP;
  g.coin -= STEP;
  if ((g.mark_in -= STEP) <= 0) mark_seed();
  if ((g.coin_in -= STEP) <= 0) drop_coin();
  if (!g.full && g.wave_score >= level.goal) bar_full();
  if (g.endless && g.score >= g.next_life) {
    g.next_life += LIFE_EVERY;
    if (g.lives < MAX_LIVES) g.lives++;
    popup(level.owl_x, level.owl_y + 44, SKY, true, "EXTRA LIFE", "");
  }
  int seen = colour_seen(), left = 0; // a colour that is gone would only make the chain longer
  if (seen && !(seen >> g.current & 1)) g.current = pick_colour(seen);
  if (seen && !(seen >> g.next & 1)) g.next = pick_colour(seen);
  for (int k = 0; k < level.tracks; k++) left += chains[k].count;
  if (g.full && !left) g.fate = WON; // before looking at the wells: winning goes first
  else
    for (int k = 0; k < level.tracks; k++)
      if (danger(k) >= 1) g.fate = LOST;
}

// Starts the loaded level. In Endless the score and the wave survive a lost life.
static void start_level(void) {
  bool endless = g.endless;
  int number = g.number, lives = g.lives, score = g.score, wave = g.wave, next_life = g.next_life;
  memset(&g, 0, sizeof g);
  memset(chains, 0, sizeof chains);
  memset(sparks, 0, sizeof sparks);
  memset(popups, 0, sizeof popups);
  flash = 0;
  for (int i = 0; i < MAX_SPARKS; i++) sparks[i].t = 9;
  g.endless = endless, g.number = number, g.lives = lives;
  g.speed = level.speed;
  g.colours = level.colours;
  if (endless) {
    g.score = score, g.wave = wave, g.next_life = next_life;
    for (int i = 1; i < wave; i++) {
      g.speed = fmaxf(g.speed, fminf(g.speed * WAVE_FASTER, WAVE_TOP_SPEED));
      if (g.colours < COLOURS) g.colours++;
    }
  }
  g.angle = 270;
  g.mark_in = MARK_EVERY;
  g.coin_in = COIN_EVERY;
  for (int k = 0; k < level.tracks; k++) {
    chains[k].rush = true;
    chains[k].last = rnd(g.colours);
    add_seeds(k);
  }
  g.current = rnd(g.colours);
  g.next = rnd(g.colours);
  place_seeds();
}

// ---- Drawing: basics ----

static const uint16_t seed_colours[COLOURS] = { // star, ring, bar, leaf, cross, dot
  RGB(255, 190, 40), RGB(240, 72, 60), RGB(56, 176, 248), RGB(84, 208, 76), RGB(172, 96, 240), RGB(232, 230, 216)};

// Like mix(), but all three channels at once: this runs tens of thousands of times per frame.
static inline uint16_t quick_mix(uint32_t a, uint32_t b, int t) {
  a = (a | a << 16) & 0x07E0F81F;
  b = (b | b << 16) & 0x07E0F81F;
  a = (a + ((b - a) * t >> 5)) & 0x07E0F81F;
  return a | a >> 16;
}

static inline void blend(int x, int y, uint16_t color, int alpha) { // 0 to 32
  if (x >= 0 && x < LCD_W && y >= 0 && y < LCD_H && alpha > 0) fb[y][x] = quick_mix(fb[y][x], color, alpha > 32 ? 32 : alpha);
}

static uint16_t scale(uint16_t c, float k) { return mix(0, c, clamp(k, 0, 1) * 32); }

static void line(float x0, float y0, float x1, float y1, uint16_t color, int alpha) {
  int steps = fmaxf(fabsf(x1 - x0), fabsf(y1 - y0)) + 1;
  for (int i = 0; i <= steps; i++) blend(nearest(x0 + (x1 - x0) * i / steps), nearest(y0 + (y1 - y0) * i / steps), color, alpha);
}

// Part of a ring one pixel wide and soft, from an angle over `turn`, both in 256ths.
static void arc(float cx, float cy, float r, int from, int turn, uint16_t color, int alpha) {
  int steps = r * 5 * turn / 256 + 1;
  for (int i = 0; i < steps; i++) {
    float a = from + (float)turn * i / steps;
    int k = floorf(a);
    float x = cx + r * (cos_of(k) + (cos_of(k + 1) - cos_of(k)) * (a - k)), y = cy + r * (sin_of(k) + (sin_of(k + 1) - sin_of(k)) * (a - k));
    int ix = floorf(x), iy = floorf(y);
    float u = x - ix, v = y - iy;
    blend(ix, iy, color, alpha * (1 - u) * (1 - v)), blend(ix + 1, iy, color, alpha * u * (1 - v));
    blend(ix, iy + 1, color, alpha * (1 - u) * v), blend(ix + 1, iy + 1, color, alpha * u * v);
  }
}

static void ellipse(float cx, float cy, float rx, float ry, float degrees, uint16_t color) {
  float c = cosf(degrees * PI / 180), s = sinf(degrees * PI / 180), r = fmaxf(rx, ry) + 1, small = fminf(rx, ry);
  for (int y = cy - r; y <= cy + r; y++)
    for (int x = cx - r; x <= cx + r; x++) {
      float dx = x - cx, dy = y - cy, u = (dx * c + dy * s) / rx, v = (dy * c - dx * s) / ry;
      blend(x, y, color, (1 - sqrtf(u * u + v * v)) * small * 32 + 16);
    }
}

enum { LIGHT, BOLD };
static int glyph(char c) {
  for (int i = 0; i < (int)(sizeof glyphs / sizeof *glyphs); i++)
    if (glyphs[i].c == c) return i;
  return -1; // a space
}
static int text_width(const char *s, int size) { // bold letters are wider by the pixel they are drawn twice with
  int w = 0;
  for (; *s; s++) {
    int g = glyph(*s);
    w += (g < 0 ? 2 : glyphs[g].width) + 1 + (size > 0);
  }
  return (w - 1) * (size > 1 ? size : 1);
}
// LIGHT and BOLD are 9 px high; higher numbers are bold and that many times larger.
static void text(int x, int y, int size, uint16_t color, const char *s) {
  int k = size > 1 ? size : 1;
  for (; *s; s++) {
    int g = glyph(*s);
    if (g >= 0)
      for (int r = 0; r < 9; r++)
        for (int c = 0; c < 5; c++)
          if (glyphs[g].rows[r] & 16 >> c) lcd_fill(x + c * k, y + r * k, k + !!size, k, color);
    x += ((g < 0 ? 2 : glyphs[g].width) + 1 + (size > 0)) * k;
  }
}
static void text_mid(int x, int y, int size, uint16_t color, const char *s) { text(x - text_width(s, size) / 2, y, size, color, s); }
static void text_right(int x, int y, int size, uint16_t color, const char *s) { text(x - text_width(s, size), y, size, color, s); }
static void text_outlined(int x, int y, int size, uint16_t color, const char *s) {
  for (int i = 0; i < 9; i++)
    if (i != 4) text_mid(x + i % 3 - 1, y + i / 3 - 1, size, RGB(8, 8, 16), s);
  text_mid(x, y, size, color, s);
}

// ---- Drawing: seeds ----

#define SIZE 14 // pixels, like SEED
// Per heading and pixel: how far round the seed and across it, for the symbol. The other half of the headings is
// the same upside down.
static uint8_t globe[32][SIZE * SIZE][2];
static uint8_t light[SIZE * SIZE], solid[SIZE * SIZE]; // brightness 0 to 15, and cover 0 to 32
static uint8_t margin[SIZE]; // empty pixels at both ends of a row
static uint8_t symbol[COLOURS][32][32];   // ink 0 to 3; across it, then along; four of them go round a seed
static uint16_t ramp[COLOURS][4][16];     // colour by ink and light

static float symbol_edge(int kind, float x, float y) { // px from the symbol's edge, positive inside. x along the track
  float r = hypotf(x, y);
  if (kind == 0) { // star
    float a = fabsf(remainderf(atan2f(x, -y), 2 * PI / 5)), tip = 4.8f, bx = 2.1f * cosf(PI / 5) - tip, by = 2.1f * sinf(PI / 5);
    return (bx * r * sinf(a) - by * (r * cosf(a) - tip)) / hypotf(bx, by);
  }
  if (kind == 1) return 1.15f - fabsf(r - 3);
  if (kind == 2) return fminf(1.3f - fabsf(x), 4.8f - fabsf(y));
  if (kind == 3) return fminf(5.2f - hypotf(fabsf(x) + 2.6f, y), fabsf(x) + 0.1f);
  if (kind == 4) return fmaxf(fminf(1.3f - fabsf(x), 4.4f - fabsf(y)), fminf(1.3f - fabsf(y), 4.4f - fabsf(x)));
  return 2.7f - r;
}

static void make_seeds(void) {
  for (int i = 0; i < SIZE * SIZE; i++) {
    float x = (i % SIZE - 6.5f) / R, y = (i / SIZE - 6.5f) / R, r = hypotf(x, y), z = sqrtf(fmaxf(0, 1 - r * r));
    solid[i] = clamp((1 - r) * R + 0.5f, 0, 1) * 32;
    if (i % SIZE < R && !solid[i]) margin[i / SIZE] = i % SIZE + 1;
    float shine = fmaxf(0, -0.5f * x - 0.6f * y + 0.62f * z);
    float bright = 2.5f + 9.5f * shine + (hypotf(x + 0.36f, y + 0.42f) < 0.24f ? 5 : 0) - (r > 0.88f ? 2 : 0);
    light[i] = clamp(bright, 0, 15);
    for (int h = 0; h < 32; h++) {
      float c = cos_of(h * 4), s = sin_of(h * 4), along = x * c + y * s, across = y * c - x * s;
      globe[h][i][0] = clamp((asinf(clamp(across, -1, 1)) / PI + 0.5f) * 32, 0, 31);
      globe[h][i][1] = (int)floorf(atan2f(along, z) * 128 / PI) & 255;
    }
  }
  for (int k = 0; k < COLOURS; k++) {
    for (int i = 0; i < 32 * 32; i++) { // a quarter of the way round is 11 px, half round across it 22
      float edge = symbol_edge(k, ((i % 32) - 15.5f) * SEED * PI / 4 / 32, ((i / 32) - 15.5f) * SEED * PI / 2 / 32);
      symbol[k][i / 32][i % 32] = clamp(edge + 0.5f, 0, 1) * 3.99f;
    }
    for (int i = 0; i < 64; i++) {
      int l = i % 16;
      uint16_t c = l < 12 ? scale(seed_colours[k], 0.32f + l * 0.062f) : mix(seed_colours[k], RGB(255, 255, 255), (l - 11) * 7);
      ramp[k][i / 16][l] = mix(c, scale(RGB(44, 36, 60), 0.4f + l * 0.05f), i / 16 * 9);
    }
  }
}

static void draw_seed(float x, float y, int heading, float rolled, int colour, bool covered) {
  int x0 = nearest(x - 6.5f), y0 = nearest(y - 6.5f), turn = (int)(rolled * 128 / PI / R) & 255, h = (heading + 2) >> 2 & 63;
  if (x0 <= -SIZE || x0 >= LCD_W || y0 <= -SIZE || y0 >= LCD_H) return;
  covered |= x0 < 0 || x0 > LCD_W - SIZE || y0 < 0 || y0 > LCD_H - SIZE; // look at every pixel's place
  const uint8_t (*m)[2] = &globe[h & 31][h < 32 ? 0 : SIZE * SIZE - 1];
  const uint8_t (*ink)[32] = symbol[colour];
  const uint16_t (*shades)[16] = (const uint16_t (*)[16])ramp[colour];
  int way = h < 32 ? 1 : -1;
  bool frost = g.power[SLOW] > 0;
  turn -= 32;
  for (int row = 0; row < SIZE; row++) {
    int first = row * SIZE + margin[row], last = row * SIZE + SIZE - 1 - margin[row], py = y0 + row;
    if (covered && (py < 0 || py >= LCD_H)) continue;
    uint16_t *to = &fb[0][0] + py * LCD_W + x0 - row * SIZE; // indexed like the tables
    if (!covered) { // the usual case, without looking at places
      const uint8_t *at = m[way * first], *bright = &light[first], *cover = &solid[first];
      for (uint16_t *p = &to[first], *end = &to[last]; p <= end; p++, at += 2 * way) {
        uint32_t c = shades[ink[at[0]][(at[1] - turn) >> 1 & 31]][*bright++];
        int k = *cover++;
        *p = k == 32 ? c : quick_mix(*p, frost ? RGB(200, 232, 250) : c, k);
      }
      continue;
    }
    for (int i = first; i <= last; i++) {
      const uint8_t *at = m[way * i];
      uint16_t c = shades[ink[at[0]][(at[1] - turn) >> 1 & 31]][light[i]];
      int px = x0 + i - row * SIZE;
      if (covered && (px < 0 || px >= LCD_W || masked(COVER, px, py))) continue;
      to[i] = solid[i] == 32 ? c : quick_mix(to[i], frost ? RGB(200, 232, 250) : c, solid[i]);
    }
  }
}

static bool may_be_covered(int k, float d) { return d >= 0 && d <= track[k].length && track[k].spot[(int)d].flags & UNDER; }

static void draw_chain_seed(int k, const seed_t *s) {
  float x, y;
  if (s->d < -SIZE) return;
  uint8_t heading = place(&track[k], s->d, &x, &y);
  draw_seed(s->x, s->y, heading, s->d, s->colour, may_be_covered(k, s->d));
}

// The seed's light on the groove's edges; the lower one catches more of it.
static void draw_glow(int k, const seed_t *s) {
  int d = s->d;
  if (s->d < 0 || s->hidden) return;
  uint16_t colour = seed_colours[s->colour];
  bool inside = s->x > 20 && s->x < LCD_W - 20 && s->y > 20 && s->y < LCD_H - 20; // no need to check every pixel
  for (int i = d - 7 > 0 ? d - 7 : 0; i < d + 7 && i <= track[k].length; i++) {
    const spot_t *p = &track[k].spot[i];
    bool covered = p->flags & UNDER;
    int c = cos_of(p->heading) * 256, n = sin_of(p->heading) * 256, x = p->x * 16 + 128, y = p->y * 16 + 128; // 256ths of a pixel
    for (int side = -1; side <= 1; side += 2) {
      int strength = c * side > -77 ? 4 : 2;
      for (int out = 9; out <= 10; out++) { // a third row looks softer but costs time
        int px = (x - n * side * out) >> 8, py = (y + c * side * out) >> 8;
        if (inside && !covered) fb[py][px] = quick_mix(fb[py][px], colour, (13 - out) * strength);
        else if (!masked(COVER, px, py)) blend(px, py, colour, (13 - out) * strength);
      }
    }
  }
}

// ---- Drawing: pictures ----

static const char *const owl_icon[11] = {"X.........X", "XX.......XX", "XXXXXXXXXXX", "XooXXXXXooX", "oOOoXXXoOOo", "oOOoXXXoOOo",
                                         "XooXXoXXooX", "XXXXooXXXXX", ".XXXXXXXXX.", ".XXXXXXXXX.", "...XXXXX..."};
static const char *const power_icons[POWERS][9] = {
  [REWIND] = {".........", "...X...X.", "..XX..XX.", ".XXX.XXX.", "XXXXXXXX.", ".XXX.XXX.", "..XX..XX.", "...X...X.", "........."},
  [SLOW] = {".........", ".XXXXXXX.", "..XXXXX..", "...XXX...", "....X....", "...X.X...", "..X.X.X..", ".XXXXXXX.", "........."},
  [FOCUS] = {"....X....", "...XXX...", "..X...X..", ".X.....X.", "XX..X..XX", ".X.....X.", "..X...X..", "...XXX...", "....X...."},
  [BLAST] = {"....X....", ".X..X..X.", "..X.X.X..", "...XXX...", "XXXX.XXXX", "...XXX...", "..X.X.X..", ".X..X..X.", "....X...."}};
static const uint16_t power_colours[POWERS] = {0, LILAC, SKY, RGB(150, 240, 255), RGB(255, 150, 80)};

static void draw_icon(int cx, int cy, int power) {
  ellipse(cx, cy, 8, 8, 0, RGB(12, 14, 26));
  arc(cx, cy, 7.5f, 0, 256, power_colours[power], 32);
  for (int i = 0; i < 81; i++)
    if (power_icons[power][i / 9][i % 9] == 'X') lcd_pixel(cx - 4 + i % 9, cy - 4 + i / 9, PALE);
}

static void draw_life(int x, int y, bool on) {
  for (int i = 0; i < 121; i++) {
    char c = owl_icon[i / 11][i % 11];
    if (c != '.') lcd_pixel(x + i % 11, y + i / 11, c == 'X' ? on ? RGB(150, 160, 184) : RGB(40, 46, 64) : !on ? RGB(24, 28, 42) : c == 'O' ? RGB(60, 40, 10) : GOLD);
  }
}

#define BRASS RGB(226, 168, 76)
#define CARVED RGB(20, 24, 38)
#define OWL_STONE RGB(130, 146, 176)
static void soften(uint16_t *c, uint16_t over, float inside) { *c = mix(*c, over, clamp(inside + 0.5f, 0, 1) * 32); } // inside: px from the edge

// The owl to aim with: the title's stone face, its beak to the right and its ears to the left, at twice its size; 0 = nothing
// there. It is turned while drawing. The next seed lies between the ears.
#define OWL 80
static uint16_t owl[OWL / 2 - 14][OWL]; // its right half; the left one is the same

static void make_owl(void) { // drawn into the corner of fb, which the first picture replaces anyway
  static const uint8_t steps[5][3] = {{6, 26, 24}, {14, 48, 18}, {22, 34, 24}, {56, 8, 19}, {64, 5, 12}}; // from the back, length, half the width
  lcd_fill(0, 0, OWL, OWL, 0);
  for (int edge = 2; edge >= 0; edge -= 2)
    for (int i = 0; i < 5; i++) lcd_fill(steps[i][0] - edge, 40 - steps[i][2] - edge, steps[i][1] + 2 * edge, 2 * (steps[i][2] + edge), edge ? CARVED : OWL_STONE);
  lcd_fill(4, 32, 20, 16, 0); // the gap between the ears
  lcd_fill(24, 34, 18, 12, BRASS);
  for (int side = -1; side <= 1; side += 2) {
    float y = 39.5f + side * 13;
    lcd_fill(9, side < 0 ? 19 : 55, 20, 6, BRASS);
    ellipse(47, y, 12.5f, 12.5f, 0, CARVED);
    ellipse(47, y, 11, 11, 0, RGB(204, 214, 236));
    ellipse(47, y, 8.8f, 8.8f, 0, CARVED);
    ellipse(47, y, 8, 8, 0, RGB(255, 192, 72));
    ellipse(48, y, 4.2f, 4.2f, 0, RGB(16, 18, 30));
    ellipse(46, y - 1.5f, 1.3f, 1.3f, 0, RGB(255, 255, 255));
  }
  for (int i = -2; i < 24; i++) { // the beak
    int half = i < 8 ? (i + 3) / 2 : (24 - i) / 3;
    lcd_fill(46 + i, 40 - half - 2, 1, 2 * half + 4, CARVED);
    lcd_fill(46 + i, 40 - half, 1, 2 * half, BRASS);
  }
  for (int y = 0; y < (int)(sizeof owl / sizeof *owl); y++) memcpy(owl[y], fb[OWL / 2 + y], sizeof owl[y]);
}

static void draw_owl(int cx, int cy, float degrees) {
  int c = cosf(degrees * PI / 180) * 512, s = sinf(degrees * PI / 180) * 512; // the picture has two pixels per pixel, in 256ths
  for (int y = -20; y <= 20; y++)
    for (int x = -20; x <= 20; x++) {
      if (x * x + y * y > 400) continue;
      int r = 0, gr = 0, b = 0, n = 0;
      for (int i = 0; i < 4; i++) { // four samples per pixel
        int px = x * 4 + (i & 1) * 2 - 1, py = y * 4 + (i & 2) - 1;
        int u = ((px * c + py * s) >> 10) + OWL / 2, v = abs(py * c - px * s) >> 10;
        if (u < 0 || u >= OWL || v >= (int)(sizeof owl / sizeof *owl) || !owl[v][u]) continue;
        uint16_t o = owl[v][u];
        r += o >> 11, gr += o >> 5 & 63, b += o & 31, n++;
      }
      if (n == 4) lcd_pixel(cx + x, cy + y, r / 4 << 11 | gr / 4 << 5 | b / 4);
      else if (n) blend(cx + x, cy + y, r / n << 11 | gr / n << 5 | b / n, n * 8);
    }
}

// ---- Drawing: the observatory ----

static void put(int x, int y, float r, float gr, float b) { // dithered, because dark colours have few steps
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  float d = bayer[y & 3][x & 3] / 16.0f;
  fb[y][x] = (int)clamp(r / 8 + d, 0, 31) << 11 | (int)clamp(gr / 4 + d, 0, 63) << 5 | (int)clamp(b / 8 + d, 0, 31);
}

static float noise(float x, float y) { // 0 to 1
  int ix = floorf(x), iy = floorf(y);
  float u = x - ix, v = y - iy, c[4];
  for (int i = 0; i < 4; i++) c[i] = (hash((ix + i % 2) * 7919 + (iy + i / 2) * 104729) & 1023) / 1023.0f;
  u *= u * (3 - 2 * u), v *= v * (3 - 2 * v);
  return (c[0] + (c[1] - c[0]) * u) * (1 - v) + (c[2] + (c[3] - c[2]) * u) * v;
}

// Irregular slabs: how far the nearest joint is. Returns which slab.
static uint32_t slab_at(float x, float y, float size, float *joint) {
  int cx = floorf(x / size), cy = floorf(y / size);
  float best = 1e9f, second = 1e9f;
  uint32_t which = 0;
  for (int i = 0; i < 9; i++) {
    int gx = cx + i % 3 - 1, gy = cy + i / 3 - 1;
    uint32_t h = hash(gx * 8191 + gy * 131071 + 77);
    float dx = (gx + 0.15f + (h & 255) * 0.7f / 255) * size - x, dy = (gy + 0.15f + (h >> 8 & 255) * 0.7f / 255) * size - y, d = sqrtf(dx * dx + dy * dy);
    if (d < best) second = best, best = d, which = h;
    else if (d < second) second = d;
  }
  *joint = second - best;
  return which;
}

static void draw_floor(int chapter) {
  static const uint8_t near[CHAPTERS][3] = {{70, 90, 132}, {52, 92, 104}, {92, 78, 118}, {62, 62, 112}};
  static const uint8_t far[CHAPTERS][3] = {{30, 36, 48}, {22, 36, 42}, {38, 32, 48}, {24, 24, 42}};
  float ox = level.owl_x, oy = level.owl_y;
  for (int y = 0; y < LCD_H; y++)
    for (int x = 0; x < LCD_W; x++) {
      float dx = x - ox, dy = y - oy, r = sqrtf(dx * dx + dy * dy), joint;
      uint32_t tint;
      if (chapter == 0) { // rings of slabs
        int ring = r / 27;
        float edge = r - ring * 27, a = (atan2f(dy, dx) / (2 * PI) + 0.5f) * (6 + ring * 4) + (ring & 1) * 0.5f, part = a - floorf(a);
        tint = hash(ring * 97 + (int)a % (6 + ring * 4));
        joint = fminf(fminf(edge, 27 - edge), fminf(part, 1 - part) * r * 6.3f / (6 + ring * 4)) * 1.6f;
      } else if (chapter == 1) { // bricks
        int row = y / 20, column = (x + (row & 1) * 22) / 44;
        tint = hash(row * 131 + column);
        joint = fminf(fminf(y % 20, 20 - y % 20), fminf((x + (row & 1) * 22) % 44, 44 - (x + (row & 1) * 22) % 44)) * 1.6f;
      } else tint = slab_at(x, y, chapter == 2 ? 42 : 66, &joint);
      float grain = noise(x / 14.0f, y / 14.0f) * 0.6f + noise(x / 4.0f, y / 4.0f) * 0.4f;
      float bright = (0.82f + (tint >> 16 & 255) * 0.16f / 255) * (0.75f + grain * 0.45f);
      bright *= joint < 1.5f ? 0.55f : joint < 3 ? 1.12f : 1; // a dark joint with a worn edge
      float f = clamp(1.15f - r / 170, 0, 1);
      f *= f;
      float c[3];
      for (int i = 0; i < 3; i++) c[i] = (far[chapter][i] + (near[chapter][i] - far[chapter][i]) * f) * bright;
      if (chapter == 2 && noise(x / 9.0f + 50, y / 6.0f) > 0.8f) c[0] *= 0.7f, c[1] *= 1.3f, c[2] *= 1.05f; // moss
      put(x, y, c[0], c[1], c[2]);
    }
  if (chapter == 1) // brass rings of the orrery
    for (int i = 0; i < 4; i++) {
      float r = 48 + i * 34;
      arc(ox, oy, r, 0, 256, RGB(190, 150, 84), 18);
      for (int t = 0; t < 256; t += 16) {
        float c = cos_of(t + i * 5), s = sin_of(t + i * 5);
        line(ox + c * r, oy + s * r, ox + c * (r - 4), oy + s * (r - 4), RGB(190, 150, 84), 18);
      }
    }
  uint32_t h = hash(level.number + 5);
  for (int i = 0; i < (chapter == 1 || chapter == 2 ? 0 : 7); i++) { // constellations inlaid in the floor
    float x = h % LCD_W, y = TOP + (h >> 10) % (LCD_H - TOP);
    for (int k = 0; k < 3; k++) {
      h = hash(h + 1);
      float nx = x + (int)(h % 61) - 30, ny = y + (int)(h >> 8 & 31) - 16;
      if (k) line(x, y, nx, ny, RGB(110, 140, 190), 9);
      ellipse(nx, ny, 1.2f, 1.2f, 0, RGB(176, 206, 244));
      x = nx, y = ny;
    }
    h = hash(h + 2);
  }
}

// Notes in bg which spot of the tracks is nearest to each pixel, within 14 px. With a flag, only of the spots that have it.
static void stamp(int flag) {
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i <= track[k].length; i += 2) {
      const spot_t *p = &track[k].spot[i];
      bool near = false;
      for (int j = i - 14; j <= i + 14 && flag; j++) near |= j >= 0 && j <= track[k].length && track[k].spot[j].flags & flag;
      if (flag && !near) continue;
      int cx = p->x / 16, cy = p->y / 16;
      for (int y = cy - 14 > TOP ? cy - 14 : TOP; y <= cy + 14 && y < LCD_H; y++)
        for (int x = cx - 14 > 0 ? cx - 14 : 0; x <= cx + 14 && x < LCD_W; x++) {
          int dx = x * 16 - p->x, dy = y * 16 - p->y, d = dx * dx + dy * dy, was = bg[y][x] - 1;
          if (d > 14 * 14 * 256) continue;
          if (was >= 0) {
            const spot_t *o = &track[was / 2048].spot[was % 2048];
            int ox = x * 16 - o->x, oy = y * 16 - o->y;
            if (ox * ox + oy * oy <= d) continue;
          }
          bg[y][x] = k * 2048 + i + 1;
        }
    }
}

static void draw_grooves(int flag) {
  memset(bg, 0, sizeof bg);
  stamp(flag);
  for (int y = TOP; y < LCD_H; y++)
    for (int x = 0; x < LCD_W; x++) {
      int at = bg[y][x] - 1;
      if (at < 0) continue;
      const spot_t *p = &track[at / 2048].spot[at % 2048];
      if (flag && !(p->flags & flag)) continue;
      float dx = x - p->x / 16.0f, dy = y - p->y / 16.0f, r = sqrtf(dx * dx + dy * dy), down = r > 0 ? dy / r : 0; // light falls from above
      if (flag && r < 11) set_mask(COVER, x, y);
      if (r < 9) {
        float k = 1 + down * r * 0.045f; // the upper edge throws a shadow
        put(x, y, 27 * k, 31 * k, 46 * k);
      } else if (r < 10) fb[y][x] = mix(RGB(10, 12, 20), RGB(112, 128, 168), clamp(down * 1.2f + 0.1f, 0, 1) * 32);
      else if (r < 11) fb[y][x] = mix(fb[y][x], down > 0 ? RGB(84, 98, 134) : RGB(8, 10, 16), clamp(fabsf(down), 0.3f, 1) * 26);
      else fb[y][x] = mix(fb[y][x], down > 0 && !flag ? RGB(84, 98, 134) : 0, (14 - r) * (flag ? 5 : 3));
    }
}

static void draw_tunnels(void) { // slabs over the groove; bg still says which spot is the nearest
  for (int n = 0; n < level.tunnels; n++)
    for (int y = TOP; y < LCD_H; y++)
      for (int x = 0; x < LCD_W; x++) {
        int at = bg[y][x] - 1, from = level.tunnel[n].from, to = level.tunnel[n].to;
        if (at < 0 || at / 2048 != level.tunnel[n].track || at % 2048 < from || at % 2048 > to) continue;
        const spot_t *p = &track[at / 2048].spot[at % 2048];
        float dx = x - p->x / 16.0f, dy = y - p->y / 16.0f, r = sqrtf(dx * dx + dy * dy);
        int along = at % 2048 - from;
        bool end = along < 4 || at % 2048 > to - 4;
        if (r > (end ? 13.5f : 12.5f)) { fb[y][x] = mix(fb[y][x], 0, 12); continue; }
        set_mask(COVER, x, y);
        set_mask(SLAB, x, y);
        float k = 1 - dy * 0.018f + noise(x / 5.0f, y / 5.0f) * 0.12f;
        if (r > (end ? 12 : 11)) k = dy < 0 ? 1.35f : 0.55f;
        else if (end) k *= 1.2f;
        else if (along % 18 == 4) k *= 0.6f;
        put(x, y, 88 * k, 92 * k, 124 * k);
      }
}

static void draw_well(float x, float y) {
  for (int i = 0; i < 4; i++) ellipse(x + 1, y + 2 + i, 18, 18, 0, RGB(8, 10, 16));
  ellipse(x, y, 18, 18, 0, RGB(120, 134, 164));
  ellipse(x, y + 0.7f, 17, 16.6f, 0, RGB(74, 86, 112));
  for (int a = 0; a < 256; a += 16) line(x + cos_of(a) * 12, y + sin_of(a) * 12, x + cos_of(a) * 16, y + sin_of(a) * 16, RGB(38, 44, 62), 26);
  ellipse(x, y, 12, 12, 0, RGB(24, 28, 42));
}

static void draw_pedestal(int x, int y) {
  for (int i = 0; i < 4; i++) ellipse(x + 1, y + 1 + i, 26, 26, 0, RGB(8, 10, 16));
  for (int j = -27; j <= 27; j++) // a small sun wheel, like the title's
    for (int i = -27; i <= 27; i++) {
      float r = hypotf(i, j), turn = (atan2f(i, -j) / (2 * PI) + 1) * 20 + 0.5f, side = fabsf(turn - (int)turn - 0.5f) * r * 2 * PI / 20;
      uint16_t *c = &fb[y + j][x + i];
      soften(c, mix(RGB(98, 110, 134), 0, (i + j + 50) / 12), 26 - r);
      soften(c, RGB(144, 157, 184), 0.6f - fabsf(r - 25.5f));
      if (r > 19) soften(c, CARVED, (24.8f - r) * 0.55f - side + 0.6f), soften(c, (int)turn % 5 ? RGB(124, 137, 164) : BRASS, (24.8f - r) * 0.55f - side - 0.4f);
      soften(c, RGB(144, 157, 184), 20.3f - r);
      soften(c, mix(RGB(22, 26, 40), RGB(112, 88, 60), clamp(1 - r / 20, 0, 1) * 20), 19.3f - r);
    }
}

static void draw_background(void) {
  memset(masks, 0, sizeof masks);
  draw_floor(level.number ? (level.number - 1) / 6 : 0);
  draw_grooves(0);
  if (level.tunnels) draw_tunnels();
  draw_grooves(DECK);
  for (int k = 0; k < level.tracks && level.number; k++) {
    const spot_t *p = &track[k].spot[track[k].length];
    draw_well(p->x / 16.0f, p->y / 16.0f);
  }
}

static void keep_background(void) { memcpy(bg, fb, sizeof bg); }

// ---- Drawing: the scene ----

static int frames; // drives everything that blinks

static void draw_wells(void) {
  for (int k = 0; k < level.tracks; k++) {
    const spot_t *p = &track[k].spot[track[k].length];
    float x = p->x / 16.0f, y = p->y / 16.0f, d = danger(k);
    bool alarm = d >= DANGER;
    uint16_t rim = mix(RGB(56, 132, 128), ORANGE, clamp((d - 0.4f) / (DANGER - 0.4f), 0, 1) * 32);
    float glow = 0.45f + 0.55f * clamp(d / DANGER, 0, 1);
    for (int j = -10; j <= 10; j++)
      for (int i = -10; i <= 10; i++) {
        float r = sqrtf(i * i + j * j);
        if (r <= 10.5f) lcd_pixel(x + i, y + j, scale(rim, glow * clamp((r - 4) / 7, 0, 1)));
      }
    for (int i = 0; i < 2 && alarm; i++) arc(x, y, 20 + (frames / 2 + i * 7) % 14, 0, 256, ORANGE, 26 - (frames / 2 + i * 7) % 14);
  }
}

static void draw_seeds(void) {
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i < chains[k].count; i++) draw_glow(k, &chains[k].seed[i]);
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i < chains[k].count; i++) draw_chain_seed(k, &chains[k].seed[i]);
}

// Arrows along the chain while it rolls back, dashes ahead of it while it rushes in.
static void draw_motion(int k) {
  const chain_t *c = &chains[k];
  if (!c->count) return;
  bool back = g.power[REWIND] > 0 || g.roll_back > 0;
  uint16_t colour = g.power[REWIND] > 0 ? LILAC : GOLD;
  float x, y;
  for (int d = c->seed[0].d - 20; back && d > 20 && d > c->seed[c->count - 1].d; d -= 70) {
    uint8_t h = place(&track[k], d, &x, &y);
    if (may_be_covered(k, d)) continue;
    x += cos_of(h + 64) * 13, y += sin_of(h + 64) * 13;
    for (int i = 0; i < 2; i++, x -= cos_of(h) * 4, y -= sin_of(h) * 4)
      for (int side = -1; side <= 1; side += 2) line(x, y, x + cos_of(h + side * 28) * 5, y + sin_of(h + side * 28) * 5, colour, 26);
  }
  if (!c->rush && !back) return;
  for (int lane = -4; lane <= 4; lane += 4)
    for (int i = 0; i < 4; i++) {
      float d = c->seed[0].d + 12 + i * 9;
      if (d + 4 > track[k].length || may_be_covered(k, d)) continue;
      uint8_t h = place(&track[k], d, &x, &y);
      x -= sin_of(h) * lane, y += cos_of(h) * lane;
      line(x, y, x + cos_of(h) * 4, y + sin_of(h) * 4, back ? colour : PALE, 22 - i * 5);
    }
}

static void draw_marks(void) {
  for (int k = 0; k < level.tracks; k++)
    for (int i = 0; i < chains[k].count; i++) {
      const seed_t *s = &chains[k].seed[i];
      if (attracted(&chains[k], i) && s->pull > 0) { // the pair that pulls a gap shut
        if (!s->hidden) arc(s->x, s->y, 8, 0, 256, seed_colours[s->colour], 30);
        if (!s[1].hidden) arc(s[1].x, s[1].y, 8, 0, 256, seed_colours[s->colour], 30);
      }
      if (!s->power || s->hidden || (s->marked < MARK_FADE && frames / 5 % 2)) continue;
      arc(s->x, s->y, 7.5f, 0, 256, power_colours[s->power], 32);
      float x, y;
      int h = place(&track[k], s->d, &x, &y), side = cos_of(h) * (level.owl_y - y) - sin_of(h) * (level.owl_x - x) > 0 ? 64 : -64;
      if (y - sin_of(h + side) * 17 > TOP + 9 && in_groove(x + cos_of(h + side) * 17, y + sin_of(h + side) * 17, 13) && !in_groove(x + cos_of(h - side) * 17, y + sin_of(h - side) * 17, 13)) side = -side;
      draw_icon(x + cos_of(h + side) * 17, y + sin_of(h + side) * 17, s->power);
    }
}

static void draw_coin(void) {
  if (g.coin <= 0) return;
  ellipse(g.coin_x, g.coin_y, 7, 7, 0, RGB(200, 130, 30));
  ellipse(g.coin_x, g.coin_y, 6, 6, 0, RGB(255, 200, 80));
  ellipse(g.coin_x, g.coin_y, 4, 4, 0, RGB(200, 130, 30)); // a crescent
  ellipse(g.coin_x + 1.6f, g.coin_y - 1, 3.2f, 3.2f, 0, RGB(255, 200, 80));
  arc(g.coin_x, g.coin_y, 9.5f, -64, 256 * g.coin / COIN_TIME, RGB(255, 236, 170), 32);
}

static void draw_aim(void) {
  float dx, dy;
  int k, i;
  aim(&dx, &dy);
  float x = level.owl_x, y = level.owl_y, far = cast(x, y, dx, dy, 400, &k, &i), at = REACH + 11;
  bool focus = g.power[FOCUS] > 0;
  for (; at < far; at += focus ? 1 : 6) {
    int px = nearest(x + dx * at), py = nearest(y + dy * at);
    if (px < 0 || px >= LCD_W || py < TOP || py >= LCD_H || masked(SLAB, px, py)) break;
    blend(px, py, focus ? RGB(170, 245, 255) : PALE, focus ? 30 : 18);
    if (focus) blend(px + (fabsf(dy) > fabsf(dx)), py + (fabsf(dy) <= fabsf(dx)), RGB(170, 245, 255), 16);
  }
  if (!focus || i < 0 || at < far) return;
  x += dx * far, y += dy * far;
  arc(x, y, 6, 0, 256, PALE, 32);
  for (int a = 0; a < 256; a += 64) line(x + cos_of(a) * 4, y + sin_of(a) * 4, x + cos_of(a) * 9, y + sin_of(a) * 9, PALE, 32);
}

static void draw_player(void) {
  float dx, dy, back = -9 + 30 * g.swapped * g.swapped, front = REACH - 30 * g.swapped * g.swapped;
  int x = level.owl_x, y = level.owl_y, heading = nearest(g.angle * 256 / 360);
  aim(&dx, &dy);
  if (g.reload > 0) front -= 8 * g.reload / RELOAD; // the next seed moves up
  draw_owl(x, y, g.angle);
  draw_seed(x + dx * back, y + dy * back, heading, 0, g.next, false);
  draw_seed(x + dx * front, y + dy * front, heading, 0, g.current, false);
  static const float times[POWERS] = {0, REWIND_TIME, SLOW_TIME, FOCUS_TIME};
  int active = 0, shown = 0;
  for (int i = 1; i < BLAST; i++) active += g.power[i] > 0;
  for (int i = 1; i < BLAST; i++) {
    if (g.power[i] <= 0) continue;
    for (int w = 0; w < 2; w++) arc(x, y, 28 + shown * 3 + w * 0.8f, -64, 256 * g.power[i] / times[i], power_colours[i], 32);
    draw_icon(x + (shown * 2 - active + 1) * 10, y + (y > 190 ? -40 : 40), i);
    shown++;
  }
}

static void draw_sparks(void) {
  for (int i = 0; i < MAX_SPARKS; i++) {
    float t = sparks[i].t, x = sparks[i].x, y = sparks[i].y;
    if (sparks[i].kind == BOOM && t < 0.5f) { // the true radius
      int cx = x, cy = y, alpha = 14 * (1 - t * 2);
      for (int j = -BLAST_RADIUS; j <= BLAST_RADIUS; j++) {
        int half = sqrtf(BLAST_RADIUS * BLAST_RADIUS - j * j);
        int from = cx - half > 0 ? cx - half : 0, to = cx + half < LCD_W ? cx + half : LCD_W - 1;
        if (cy + j < TOP || cy + j >= LCD_H) continue;
        for (int k = from; k <= to; k++) fb[cy + j][k] = quick_mix(fb[cy + j][k], RGB(255, 170, 110), alpha);
      }
      arc(x, y, BLAST_RADIUS, 0, 256, RGB(255, 220, 170), 32 * (1 - t));
    }
    if (sparks[i].kind == LOSS && t < 0.25f) arc(x, y, 3 + t * 20, 0, 256, GREY, 32 * (1 - t * 4));
    if (sparks[i].kind != BURST || t >= 0.35f) continue;
    float k = t / 0.35f;
    uint16_t c = mix(seed_colours[sparks[i].colour], RGB(255, 255, 255), 14);
    arc(x, y, 5 + 4 * k, 0, 256, c, 32 * (1 - k * k));
    for (int a = 0; a < 256; a += 64) line(x, y, x + cos_of(a) * 5 * (1 - k), y + sin_of(a) * 5 * (1 - k), RGB(255, 255, 255), 32);
    for (int n = 0; n < 4; n++) {
      int a = hash(i * 4 + n);
      lcd_fill(x + cos_of(a) * (6 + 12 * k), y + sin_of(a) * (6 + 12 * k), 2, 2, seed_colours[sparks[i].colour]);
    }
  }
}

static void draw_popups(void) {
  for (int i = 0; i < POPUPS; i++) {
    if (popups[i].t <= 0) continue;
    int size = popups[i].big ? BOLD : LIGHT, y = popups[i].y - fminf(1, popups[i].t) * -4;
    text_outlined(popups[i].x, y - 5, size, popups[i].colour, popups[i].text);
    if (*popups[i].more) text_outlined(popups[i].x, y + 6, LIGHT, PALE, popups[i].more);
  }
}

static void draw_edges(void) { // of the screen, like a heartbeat
  bool alarm = false;
  for (int k = 0; k < level.tracks; k++) alarm |= danger(k) >= DANGER;
  if (!alarm) return;
  int beat = frames % 50, alpha = beat < 8 ? 26 : beat < 14 ? 14 : beat < 22 ? 22 : 10;
  for (int i = 0; i < 6; i++) {
    int a = alpha * (6 - i) / 6;
    for (int x = i; x < LCD_W - i; x++) blend(x, TOP + i, RGB(230, 40, 32), a), blend(x, LCD_H - 1 - i, RGB(230, 40, 32), a);
    for (int y = TOP + i + 1; y < LCD_H - 1 - i; y++) blend(i, y, RGB(230, 40, 32), a), blend(LCD_W - 1 - i, y, RGB(230, 40, 32), a);
  }
}

static void level_label(char *to, int size, int number) { snprintf(to, size, "%d-%d", (number - 1) / 6 + 1, (number - 1) % 6 + 1); }

static void draw_strip(void) {
  char s[16];
  lcd_fill(0, 0, LCD_W, TOP - 1, NIGHT);
  lcd_fill(0, TOP - 1, LCD_W, 1, DIM);
  for (int i = 0; i < (g.lives > 3 ? 1 : 3); i++) draw_life(5 + i * 13, 3, i < g.lives);
  if (g.lives > 3) snprintf(s, sizeof s, "%d", g.lives), text(20, 4, LIGHT, PALE, s);
  if (g.endless) snprintf(s, sizeof s, "E-%d", g.wave);
  else level_label(s, sizeof s, level.number);
  text(52, 4, LIGHT, GREY, s);
  int filled = g.full ? 134 : 134 * clamp((float)g.wave_score / level.goal, 0, 1);
  lcd_fill(92, 4, 138, 9, DIM);
  lcd_fill(93, 5, 136, 7, NIGHT);
  lcd_fill(94, 6, filled, 5, g.full ? RGB(255, 232, 170) : SKY);
  for (int i = 1; i < 4; i++) lcd_fill(92 + i * 138 / 4, 4, 1, 9, NIGHT);
  snprintf(s, sizeof s, "%06d", g.score);
  text_right(315, 4, LIGHT, PALE, s);
}

static void draw_leds(void) {
  led_rgb_t leds[LED_COUNT];
  float worst = 0;
  for (int k = 0; k < level.tracks; k++) worst = fmaxf(worst, danger(k));
  int beat = frames % 50, red = worst < DANGER ? 0 : beat < 8 || (beat >= 14 && beat < 22) ? 30 : 6;
  float k = LIGHTS;
  for (int i = 0; i < LED_COUNT; i++) {
    float r = red, gr = red ? 0 : 1, b = red ? 0 : 4;
    r += flash * (flash_colour >> 11), gr += flash * (flash_colour >> 6 & 31), b += flash * (flash_colour & 31);
    leds[i] = (led_rgb_t){r * k, gr * k, b * k};
  }
  badge_leds(leds);
}

static void draw(void) {
  frames++;
  lcd_restore(0, TOP, LCD_W, LCD_H - TOP);
  draw_wells();
  draw_seeds();
  for (int k = 0; k < level.tracks; k++) draw_motion(k);
  draw_marks();
  draw_coin();
  draw_aim();
  for (int i = 0; i < SHOTS; i++)
    if (g.shot[i].on) draw_seed(g.shot[i].x, g.shot[i].y, 0, 0, g.shot[i].colour, false);
  draw_player();
  draw_sparks();
  if (g.time < 2.6f && g.fate == PLAYING && !(g.endless && g.wave > 1)) {
    char s[16];
    int y = level.owl_y > 180 ? level.owl_y - 58 : level.owl_y + 32;
    snprintf(s, sizeof s, "GOAL %d", level.goal);
    text_outlined(level.owl_x, y, BOLD, PALE, level.name);
    text_outlined(level.owl_x, y + 13, LIGHT, GREY, s);
  }
  draw_popups();
  for (int k = 0; k < level.tracks; k++) // nothing may hide the front of a chain
    for (int i = chains[k].count < 3 ? chains[k].count - 1 : 2; i >= 0; i--) draw_chain_seed(k, &chains[k].seed[i]);
  draw_edges();
  draw_strip();
  draw_leds();
}

static void age_pictures(float dt) {
  for (int i = 0; i < MAX_SPARKS; i++) sparks[i].t += dt;
  for (int i = 0; i < POPUPS; i++) popups[i].t -= dt;
  flash = fmaxf(0, flash - dt * 4);
  g.swapped = fmaxf(0, g.swapped - dt * 8);
}

// ---- What survives power off ----

static int top_scores[4];

static void load_saved(void) {
  int run = save_load(SAVE_OWL_RUN);
  saved.cleared = save_load(SAVE_OWL);
  if (saved.cleared > LEVELS) saved.cleared = LEVELS;
  saved.lives = run ? run & 15 : LIVES;
  saved.level = run ? run >> 4 & 31 : 1;
  saved.banked = run >> 9;
  if (saved.level < 1 || saved.level > LEVELS) saved.level = 1;
  if (saved.lives < 1 || saved.lives > MAX_LIVES) saved.lives = LIVES;
}
static bool store_run(void) { return save_store(SAVE_OWL_RUN, saved.lives | saved.level << 4 | saved.banked << 9); }

static save_t top_save(int place) { return SAVE_OWL_TOP + g.endless * 4 + place; }
static void load_top(void) { for (int i = 0; i < 4; i++) top_scores[i] = save_load(top_save(i)); }

// Returns the run's place in the table, 4 if it is not good enough. Written from the bottom up: a power cut may
// repeat a score but never drops one.
static int enter_top(int score) {
  load_top();
  int place = 4;
  while (place && score > top_scores[place - 1]) place--;
  if (score <= 0) return 4;
  for (int i = 3; i >= place; i--) {
    top_scores[i] = i > place ? top_scores[i - 1] : score;
    save_store(top_save(i), top_scores[i]);
  }
  return place;
}

// ---- Screens. Each one returns the next. ----

typedef enum { LEAVE, TITLE, MAP, PLAY, CLEARED, LIFE_LOST, RUN_OVER } screen_t;
static screen_t screen;

// For pictures that stand still: sleeps until a button is pressed.
static uint8_t wait_button(void) {
  uint8_t pressed;
  lcd_flush();
  while (!(pressed = badge_idle(1000))) {}
  return pressed;
}

static void panel(int x, int y, int w, int h) {
  lcd_fill(x + 1, y, w - 2, h, GREY);
  lcd_fill(x, y + 1, w, h - 2, GREY);
  lcd_fill(x + 1, y + 1, w - 2, h - 2, NIGHT);
}

static void hints(const char *const labels[5]) { // each above its button
  for (int i = 0; i < 5; i++)
    if (labels[i]) text_outlined(36 + i * 62, 226, LIGHT, i == 1 ? GOLD : GREY, labels[i]);
}

static void dim(int keep) { // the whole picture, keep of 32
  for (int i = 0; i < LCD_W * LCD_H; i++) fb[i / LCD_W][i % LCD_W] = mix(NIGHT, fb[i / LCD_W][i % LCD_W], keep);
}

static void draw_sky(int chapter) {
  for (int y = 0; y < LCD_H; y++) {
    float k = noise(0, y / 40.0f + chapter * 9);
    for (int x = 0; x < LCD_W; x += 8) { // straight lines between every eighth pixel look the same
      float next = noise((x + 8) / 40.0f, y / 40.0f + chapter * 9), more = (next - k) / 16;
      k = 0.6f + 0.5f * k;
      for (int i = 0; i < 8; i++, k += more) put(x + i, y, 20 * k, 26 * k, 48 * k);
      k = next;
    }
  }
}

static void draw_name(void) { // OWLWELL in bronze blocks, 5 px each
  static const uint16_t letters[4][8] = { // O, W, L, E; the highest of 9 bits is the left block
    {0x0F8, 0x1FC, 0x18C, 0x1AC, 0x1AC, 0x18C, 0x1FC, 0x0F8},
    {0x183, 0x183, 0x193, 0x193, 0x1BB, 0x1BB, 0x1FF, 0x0EE},
    {0x180, 0x180, 0x180, 0x180, 0x188, 0x198, 0x1F8, 0x1F8},
    {0x1F8, 0x1F8, 0x188, 0x1F0, 0x1F0, 0x188, 0x1F8, 0x1F8}};
  static const uint8_t word[] = {0, 1, 2, 1, 3, 2, 2}, widths[] = {7, 9, 6, 6};
  for (int pass = 0; pass < 3; pass++) // a dark edge, the faces, the undersides
    for (int i = 0, left = 22; i < 7; left += (widths[word[i++]] + 1) * 5)
      for (int r = 0; r < 8; r++)
        for (int c = 0; c < 9; c++) {
          const uint16_t *rows = letters[word[i]];
          int bit = 256 >> c, x = left + c * 5, y = 7 + r * 5;
          if (!(rows[r] & bit)) continue;
          if (!pass) lcd_fill(x - 2, y - 2, 9, 12, RGB(12, 14, 24));
          for (int k = 0; k < 25 && pass == 1; k++) {
            uint16_t gold = mix(RGB(255, 222, 130), RGB(250, 170, 78), (y + k / 5 - 7) * 32 / 40);
            lcd_pixel(x + k % 5, y + k / 5, mix(gold, RGB(120, 70, 20), hash((x + k % 5) * 977 + y + k / 5) % 7));
          }
          if (pass == 1 && !(r && rows[r - 1] & bit)) lcd_fill(x, y, 5, 1, RGB(255, 240, 190));
          if (pass == 1 && !(rows[r] & bit << 1)) lcd_fill(x, y, 1, 5, RGB(255, 240, 190));
          if (pass == 2 && !(r < 7 && rows[r + 1] & bit)) lcd_fill(x, y + 4, 5, 1, RGB(148, 90, 41)), lcd_fill(x, y + 5, 5, 3, RGB(104, 58, 30));
        }
}

static int bg_level; // the level whose picture is in bg, 0 = another one

#define WHEEL_Y 150 // its middle, at x = 160; the title's track in the level file runs round it

// The title's stone wheel: teeth, the seeds' groove, twenty fields with signs, and a hole for the owl.
static void draw_wheel(void) {
  const uint16_t stone = RGB(98, 110, 134), rim = RGB(144, 157, 184), sign = RGB(178, 190, 216);
  for (int y = 48; y < LCD_H; y++)
    for (int x = 52; x < 268; x++) {
      float dx = x - 159.5f, dy = y - WHEEL_Y + 0.5f, r = hypotf(dx, dy), turn = atan2f(dx, -dy) / (2 * PI) + 1; // 1 = up
      if (r > 107) continue;
      uint16_t c = mix(fb[y][x], 0, r > 100 ? (107 - r) * 3 : 0); // its shadow
      soften(&c, mix(stone, 0, (hash(x * 613 + y) & 1) + (dx + dy + 140) / 40), 100 - r);
      soften(&c, rim, 0.6f - fabsf(r - 99.5f));

      int tooth = turn * 40 + 0.5f;
      float side = fabsf(turn * 40 + 0.5f - tooth - 0.5f) * r * 2 * PI / 40, edge = ((98 - r) * 0.5f - side) * 0.9f; // to the tooth's slope
      if (r > 89) soften(&c, CARVED, edge), soften(&c, tooth % 5 ? RGB(120, 133, 160) : BRASS, edge - 1.3f);
      soften(&c, rim, 90.5f - r);
      soften(&c, CARVED, 89.3f - r);
      soften(&c, RGB(74, 82, 102), 88 - r);
      soften(&c, mix(RGB(26, 29, 42), RGB(60, 66, 84), fabsf(r - 77) * 3), 87 - r); // the groove
      soften(&c, rim, 69.5f - r);
      soften(&c, CARVED, 68.3f - r);
      soften(&c, mix(stone, 0, (hash(x * 613 + y) & 1) + (dx + dy + 100) / 40), 67.3f - r);

      int field = turn * 20;
      float p = (turn * 20 - field - 0.5f) * r * 2 * PI / 20, q = r - 59, width = r * PI / 20; // p along the wheel, q outwards
      if (r > 50 && r < 68) {
        soften(&c, CARVED, fabsf(p) - width + 0.7f);
        float a = fabsf(p), b = fabsf(q);
        if (field % 5 == 0) soften(&c, BRASS, fminf(5 - b, (q < -2 ? 5.5f : q < 1.5f ? 3.5f : 1.5f) - a)); // a pyramid
        if (field % 5 == 1) soften(&c, sign, 1.7f - hypotf(a - 3, b - 3));
        if (field % 5 == 3) soften(&c, sign, fminf(5.5f - b, 1 - fminf(a, fabsf(a - 4))));
        if (field % 5 == 4) soften(&c, sign, (5.5f - a - b) * 0.7f), soften(&c, CARVED, (2.5f - a - b) * 0.7f);
      }
      soften(&c, rim, 50.5f - r);
      soften(&c, CARVED, 49.3f - r);
      soften(&c, RGB(58, 66, 86), 48.3f - r);
      soften(&c, mix(RGB(20, 24, 38), RGB(112, 88, 60), clamp(1 - hypotf(dx, dy + 22) / 30, 0, 1) * 26), 47 - r); // a warm glow behind the head
      float along = (fabsf(dx) + fabsf(dy)) * 0.7071f, ray = fminf((63 - along) * 0.5f - fabsf(fabsf(dx) - fabsf(dy)) * 0.7071f, along - 46); // four diagonal rays
      soften(&c, CARVED, ray + 1.3f), soften(&c, BRASS, ray);
      fb[y][x] = c;
    }
}

static void draw_title_owl(void) { // from the front, in steps; the eyes follow in every frame
  static const uint8_t steps[5][4] = {{24, 112, 9, 21}, {15, 121, 18, 12}, {0, 128, 33, 49}, {0, 132, 39, 33}, {0, 177, 21, 8}}; // from the middle, y, width, height
  for (int edge = 3; edge >= 0; edge -= 3)
    for (int i = 0; i < 5; i++)
      for (int side = 0; side < 2; side++) {
        const uint8_t *s = steps[i];
        lcd_fill((side ? 160 + s[0] : 160 - s[0] - s[2]) - edge, s[1] - edge, s[2] + 2 * edge, s[3] + 2 * edge, edge ? CARVED : OWL_STONE);
      }
  lcd_fill(152, 128, 16, 10, BRASS);
  for (int side = -1; side <= 1; side += 2) {
    lcd_fill(side < 0 ? 129 : 186, 114, 5, 18, BRASS);
    float x = 159.5f + side * 18;
    ellipse(x, 150, 18.5f, 18.5f, 0, CARVED);
    ellipse(x, 150, 17.2f, 17.2f, 0, RGB(204, 214, 236));
    for (int i = 0; i < 12; i++) ellipse(x + cosf(i * PI / 6) * 15, 150 + sinf(i * PI / 6) * 15, 1, 1, 0, CARVED);
    ellipse(x, 150, 13.4f, 13.4f, 0, CARVED);
  }
  for (int j = -2; j < 22; j++) // the beak
    for (int i = -7; i < 7; i++) {
      float x = fabsf(i + 0.5f), in = fminf((j + 1) * 0.6f + 0.5f, (20 - j) * 0.45f) - x;
      if (in > -1.4f) lcd_pixel(160 + i, 148 + j, in > 0 ? mix(BRASS, 0, x) : CARVED);
    }
  lcd_fill(145, 174, 30, 2, BRASS);
  lcd_fill(152, 179, 16, 2, BRASS);
}

static void draw_title_eyes(float t) {
  float look = sinf(t * 0.7f) * 3;
  for (int side = -1; side <= 1; side += 2) {
    float x = 159.5f + side * 18;
    if (fmodf(t, 4) > 3.85f) { // blinks
      ellipse(x, 150, 12.3f, 12.3f, 0, OWL_STONE);
      lcd_fill(x - 9, 151, 19, 2, CARVED);
      continue;
    }
    ellipse(x, 150, 12.3f, 12.3f, 0, RGB(255, 192, 72));
    ellipse(x + look, 150, 6.3f, 6.3f, 0, RGB(16, 18, 30));
    ellipse(x + look - 2.3f, 147.7f, 2, 2, 0, RGB(255, 255, 255));
  }
}

static screen_t title(void) {
  static bool ready;
  if (!ready) {
    for (int i = 0; i < 256; i++) sine[i] = sinf(i * PI / 128);
    make_seeds();
    make_owl();
    ready = true;
  }
  load_level(0);
  bg_level = 0;
  draw_sky(0);
  draw_wheel();
  draw_title_owl();
  draw_name();
  keep_background();
  memset(chains, 0, sizeof chains);
  chain_t *c = &chains[0];
  g.speed = level.speed;
  c->count = MAX_SEEDS;
  for (int i = 0; i < c->count; i++) c->seed[i] = (seed_t){.d = 900 - i * SEED, .width = SEED, .colour = rnd(COLOURS)};
  uint32_t start = badge_ms();
  leds_all(0, 0, 3 * LIGHTS);
  while (1) {
    float t = (badge_ms() - start) / 1000.0f, moved = fmodf(t * level.speed, SEED);
    if ((int)(t * level.speed / SEED) != frames) { // one seed further: the colours move up
      frames = t * level.speed / SEED;
      for (int i = 0; i < c->count - 1; i++) c->seed[i].colour = c->seed[i + 1].colour;
      c->seed[c->count - 1].colour = rnd(COLOURS);
    }
    lcd_restore(0, 0, LCD_W, LCD_H);
    for (int pass = 0; pass < 2; pass++) // the light they cast on the stone, then the seeds
      for (int i = 0; i < c->count; i++) {
        float d = track[0].length - 4 - i * SEED + moved - SEED, x, y;
        if (d < -R) break;
        int heading = place(&track[0], d, &x, &y);
        if (pass) draw_seed(x, y, heading, t * level.speed, c->seed[i].colour, false);
        for (int k = 0; k < 29 * 29 && !pass; k++) {
          int dx = k % 29 - 14, dy = k / 29 - 14, far = dx * dx + dy * dy;
          if (far < 196 && far > 25) blend(x + dx, y + dy, seed_colours[c->seed[i].colour], (196 - far) >> 4);
        }
      }
    draw_title_eyes(t);
    for (int i = 0; i < 36; i++) { // the sign, with stepped corners; it hides where the seeds come from and go to
      int end = i < 18 ? i : 35 - i, cut = end < 2 ? 6 - end : end < 4 ? 3 : end < 6 ? 1 : 0, wide = end < 1 ? 136 - 2 * cut : end < 2 ? 4 : end < 4 ? 3 : end < 6 ? 2 : 1;
      lcd_fill(92 + cut, 188 + i, 136 - 2 * cut, 1, NIGHT);
      lcd_fill(92 + cut, 188 + i, wide, 1, BRASS), lcd_fill(228 - cut - wide, 188 + i, wide, 1, BRASS);
    }
    text_mid(160, 198, 2, GOLD, "^ PLAY");
    uint8_t pressed = badge_frame();
    if (pressed & BTN_MENU) return LEAVE;
    if (pressed & (BTN_UP | BTN_RIGHT)) return MAP;
  }
}

static int unlocked(void) { return saved.cleared < LEVELS ? saved.cleared + 1 : LEVELS; }

static void find_stars(int chapter, int x[6], int y[6]) { // without loading the levels, which is slow
  const char *p = level_text;
  for (int i = 0; i < (chapter + 1) * 6; i++) {
    char *end;
    p = strstr(p, "\nstar ") + 6;
    x[i % 6] = strtol(p, &end, 10), y[i % 6] = strtol(end, 0, 10);
  }
}

// Drawn again for every press, so it has to be quick.
static void map_draw(int number) {
  int chapter = (number - 1) / 6, star_x[6], star_y[6];
  char s[48];
  find_stars(chapter, star_x, star_y);
  load_level(number);
  draw_sky(chapter);
  for (int i = 0; i < 90; i++) {
    uint32_t h = hash(i + chapter * 1000);
    blend(h % 216, 28 + (h >> 10) % 190, RGB(200, 216, 250), 8 + (h >> 20 & 15));
  }
  lcd_fill(0, 0, LCD_W, 24, NIGHT);
  lcd_fill(0, 24, LCD_W, 1, DIM);
  snprintf(s, sizeof s, "%d  %s", chapter + 1, level.chapter);
  text_mid(160, 8, BOLD, PALE, s);
  for (int i = 0; i < CHAPTERS; i++) ellipse(86 + i * 14, 212, 3, 3, 0, i == chapter ? GOLD : DIM);
  for (int i = 0; i < 5; i++) {
    float dx = star_x[i + 1] - star_x[i], dy = star_y[i + 1] - star_y[i], d = hypotf(dx, dy);
    line(star_x[i] + dx / d * 11, star_y[i] + dy / d * 11, star_x[i + 1] - dx / d * 11, star_y[i + 1] - dy / d * 11, RGB(120, 150, 210), chapter * 6 + i < saved.cleared ? 26 : 9);
  }
  for (int i = 0; i < 6; i++) {
    int n = chapter * 6 + i + 1, x = star_x[i], y = star_y[i];
    uint16_t c = n == number ? GOLD : n <= unlocked() ? RGB(180, 204, 246) : DIM;
    ellipse(x, y, 10, 10, 0, NIGHT);
    arc(x, y, 9.5f, 0, 256, c, 32);
    if (n == number) arc(x, y, 10.3f, 0, 256, c, 32);
    if (i == 5) arc(x, y, 12.5f, 0, 256, c, 22); // two tracks
    snprintf(s, sizeof s, "%d", i + 1);
    text_mid(x + 1, y - 4, LIGHT, c, s);
    if (n > saved.cleared) continue;
    ellipse(x + 7, y - 7, 5, 5, 0, NIGHT); // finished: a small star on the ring itself
    for (int j = -3; j <= 3; j++)
      for (int k = -3; k <= 3; k++)
        if (abs(j) + abs(k) < 3 || !j || !k) lcd_pixel(x + 7 + k, y - 7 + j, GOLD);
  }
  panel(222, 34, 92, 172);
  for (int k = 0; k < level.tracks; k++) // the tracks, small
    for (int pass = 0; pass < 2; pass++)
      for (int d = 0; d <= track[k].length; d += 3) {
        int x = 226 + track[k].spot[d].x * 84 / 320 / 16, y = 38 + (track[k].spot[d].y / 16 - TOP) * 58 / 222;
        if (x < 224 || x > 310 || y < 36) continue;
        if (pass) lcd_fill(x, y, 2, 2, k ? RGB(150, 120, 90) : RGB(96, 120, 170));
        else lcd_fill(x - 1, y - 1, 4, 4, RGB(34, 42, 66));
        if (pass && d + 3 > track[k].length) ellipse(x, y, 3, 3, 0, k ? ORANGE : RGB(80, 190, 180));
      }
  ellipse(226 + level.owl_x * 84 / 320, 38 + (level.owl_y - TOP) * 58 / 222, 3, 3, 0, GREY);
  char label[24];
  level_label(label, sizeof label, number);
  snprintf(s, sizeof s, "LEVEL %s", label);
  text_mid(268, 102, LIGHT, GOLD, s);
  text_mid(268, 116, LIGHT, PALE, level.name);
  text(229, 134, LIGHT, GREY, "GOAL");
  snprintf(s, sizeof s, "%d", level.goal);
  text_right(307, 134, LIGHT, PALE, s);
  int best = g.endless ? save_load(top_save(0)) : save_load(SAVE_OWL_BEST + number - 1);
  text(229, 149, LIGHT, GREY, g.endless ? "TOP" : "BEST");
  snprintf(s, sizeof s, best ? "%d" : "---", best);
  text_right(307, 149, LIGHT, PALE, s);
  lcd_fill(229, 165, 78, 1, DIM);
  text_mid(268, 172, BOLD, g.endless ? ORANGE : SKY, g.endless ? "ENDLESS" : "ADVENTURE");
  for (int i = 0, n = g.endless ? LIVES : saved.lives; i < (n < 5 ? n : 5); i++) draw_life(268 - (n < 5 ? n : 5) * 13 / 2 + i * 13, 188, true);
}

static screen_t map(void) {
  static const char *const labels[5] = {"BACK", "^ PLAY", "_ MODE", "<", ">"};
  g.number = g.number ? g.number : saved.level;
  leds_all(0, 0, 3 * LIGHTS);
  while (1) {
    map_draw(g.number);
    hints(labels);
    uint8_t pressed = wait_button();
    if (pressed & BTN_MENU) return TITLE;
    if (pressed & BTN_LEFT && g.number > 1) g.number--;
    if (pressed & BTN_RIGHT && g.number < unlocked()) g.number++;
    if (pressed & BTN_DOWN) g.endless = !g.endless;
    if (pressed & BTN_UP) {
      g.lives = g.endless ? LIVES : saved.lives;
      g.score = 0;
      g.wave = 1;
      g.next_life = LIFE_EVERY;
      return PLAY;
    }
  }
}

// Returns PLAY to restart, MAP or LEAVE; TITLE stands for going on.
static screen_t pause_menu(void) {
  static const char *const items[4] = {"RESUME", "RESTART LEVEL", "QUIT TO MAP", "LEAVE OWLWELL"};
  static const screen_t leads[4] = {TITLE, PLAY, MAP, LEAVE};
  int chosen = 0;
  dim(12);
  while (1) {
    panel(84, 56, 152, 140);
    text_mid(160, 64, 2, PALE, "PAUSED");
    for (int i = 0; i < 4; i++) {
      if (i == chosen) lcd_fill(90, 90 + i * 20, 140, 17, RGB(46, 60, 100)), text(97, 94 + i * 20, LIGHT, GOLD, ">");
      text(111, 94 + i * 20, LIGHT, i == chosen ? GOLD : PALE, items[i]);
    }
    text_mid(160, 178, LIGHT, GREY, "< QUICK RESTART");
    uint8_t pressed = wait_button();
    if (pressed & BTN_MENU) return TITLE;
    if (pressed & BTN_LEFT) return PLAY;
    if (pressed & BTN_RIGHT) return leads[chosen];
    if (pressed & BTN_UP) chosen = (chosen + 3) % 4;
    if (pressed & BTN_DOWN) chosen = (chosen + 1) % 4;
  }
}

static screen_t play(void) {
  bool wants_fire = false;
  if (level.number != g.number) load_level(g.number);
  if (bg_level != g.number) {
    draw_background();
    draw_pedestal(level.owl_x, level.owl_y);
    keep_background();
    bg_level = g.number;
  }
  start_level();
  g.wave_score = 0;
  uint32_t last = badge_ms(), owed = 0;
  float over = 0;
  while (1) {
    draw();
    uint8_t pressed = badge_frame(), held = badge_buttons();
    uint32_t now = badge_ms(), took = now - last;
    last = now;
    if ((pressed & BTN_MENU || took > SLEPT_MS) && g.fate == PLAYING) { // also when the console was asleep
      screen_t next = pause_menu();
      if (next == PLAY && g.endless) enter_top(g.score); // starting over ends that run
      if (next == PLAY) g.score = 0, g.wave = 1, g.next_life = LIFE_EVERY, g.lives = g.endless ? LIVES : g.lives;
      if (next != TITLE) return next;
      last = badge_ms();
      continue;
    }
    age_pictures(fminf(took, 100) / 1000);
    if (g.fate != PLAYING && (over += took / 1000.0f) > 0.7f) return g.fate == WON ? CLEARED : --g.lives > 0 ? LIFE_LOST : RUN_OVER;
    g.turn = !!(held & BTN_RIGHT) - !!(held & BTN_LEFT);
    if (pressed & BTN_DOWN) swap();
    if (pressed & BTN_UP && g.fate == PLAYING) wants_fire = true;
    owed += took < 100 ? took : 100;
    for (; owed >= STEP * 1000; owed -= STEP * 1000) {
      if (wants_fire && fire()) wants_fire = false; // pressed while reloading: fires as soon as it can
      step();
    }
  }
}

static void row(int y, uint16_t color, const char *name, int value) {
  char s[12];
  snprintf(s, sizeof s, "%d", value);
  text(78, y, LIGHT, color, name);
  text_right(242, y, LIGHT, PALE, s);
}

static screen_t cleared(void) {
  char s[48], label[24];
  int seconds = g.time, best = save_load(SAVE_OWL_BEST + g.number - 1);
  int bonus = seconds < level.seconds ? TIME_POINTS + TIME_EACH * (level.seconds - seconds) : 0;
  bool ok = true, run_done = false;
  g.score += bonus;
  if (g.score > best) ok &= save_store(SAVE_OWL_BEST + g.number - 1, g.score);
  if (g.number > saved.cleared) ok &= save_store(SAVE_OWL, saved.cleared = g.number);
  bool life = false;
  saved.lives = g.lives;
  if (g.number >= saved.level) { // not when an old level was played again
    int before = saved.banked / LIFE_EVERY;
    saved.banked += g.score;
    life = saved.banked / LIFE_EVERY > before && saved.lives < MAX_LIVES;
    saved.lives += life;
    saved.level = g.number + 1;
    run_done = saved.level > LEVELS;
  }
  int total = saved.banked;
  if (run_done) {
    enter_top(total);
    saved.level = 1, saved.banked = 0, saved.lives = LIVES;
  }
  ok &= store_run();
  dim(9);
  panel(66, 38, 188, 176);
  level_label(label, sizeof label, g.number);
  text_mid(160, 45, 2, GOLD, run_done ? "THE WELL SLEEPS" : "LEVEL CLEAR");
  snprintf(s, sizeof s, "%s  %s", label, level.name);
  text_mid(160, 68, LIGHT, GREY, s);
  row(86, GREY, "SEEDS", g.seed_points);
  row(100, GREY, "COMBOS", g.combo_points);
  row(114, GREY, "BONUS SHOTS", g.extra_points);
  snprintf(s, sizeof s, "TIME %d:%02d / %d:%02d", seconds / 60, seconds % 60, level.seconds / 60, level.seconds % 60);
  row(128, GREY, s, bonus);
  lcd_fill(78, 142, 164, 1, DIM);
  row(148, PALE, "TOTAL", g.score);
  row(162, GREY, "ALL LEVELS", total);
  text(78, 178, LIGHT, SKY, life ? "EXTRA LIFE" : g.score > best ? "NEW BEST" : "");
  text_right(242, 178, LIGHT, ok ? GREY : ORANGE, ok ? "SAVED" : "NOT SAVED");
  text_mid(160, 196, LIGHT, GOLD, run_done ? "^ MAP" : "^ NEXT LEVEL");
  leds_all(0, 16 * LIGHTS, 6 * LIGHTS);
  uint8_t pressed;
  while (!((pressed = wait_button()) & (BTN_UP | BTN_MENU))) {}
  if (pressed & BTN_MENU || run_done) return g.number = saved.level, MAP;
  g.number++;
  g.score = 0;
  g.lives = saved.lives;
  return PLAY;
}

static void drain_colours(void) {
  for (int i = TOP * LCD_W; i < LCD_W * LCD_H; i++) {
    uint16_t c = fb[i / LCD_W][i % LCD_W];
    int v = ((c >> 11) * 3 + (c >> 6 & 31) * 5 + (c & 31) * 2) * 8 / 10;
    fb[i / LCD_W][i % LCD_W] = mix(c, RGB(v, v, v), 22);
  }
}

static screen_t life_lost(void) {
  char s[16];
  if (!g.endless) {
    saved.lives = g.lives;
    store_run();
  }
  draw_strip();
  drain_colours();
  int y = level.owl_y > 130 ? 60 : 160;
  panel(98, y, 124, 50);
  text_mid(160, y + 7, LIGHT, ORANGE, "A LIFE IS LOST");
  snprintf(s, sizeof s, "%d LEFT", g.lives);
  text_mid(160, y + 21, LIGHT, PALE, s);
  text_mid(160, y + 35, LIGHT, GOLD, "^ TRY AGAIN");
  leds_all(16 * LIGHTS, 0, 0);
  uint8_t pressed;
  while (!((pressed = wait_button()) & (BTN_UP | BTN_MENU))) {}
  if (!g.endless) g.score = 0;
  return pressed & BTN_MENU ? MAP : PLAY;
}

static screen_t run_over(void) {
  char s[48];
  int total = g.endless ? g.score : saved.banked + g.score, place = enter_top(total);
  if (!g.endless) {
    saved.lives = LIVES;
    saved.banked = 0;
    store_run(); // the next run starts at the level that ended this one
  }
  draw_strip();
  drain_colours();
  dim(12);
  panel(66, 38, 188, 176);
  text_mid(160, 45, 2, ORANGE, "THE WELL WINS");
  if (g.endless) snprintf(s, sizeof s, "ENDLESS  WAVE %d", g.wave);
  else snprintf(s, sizeof s, "ADVENTURE  LEVEL %d-%d", (g.number - 1) / 6 + 1, (g.number - 1) % 6 + 1);
  text_mid(160, 68, LIGHT, GREY, s);
  for (int i = 0; i < 4; i++) {
    int y = 88 + i * 18;
    if (i == place) lcd_fill(73, y - 4, 174, 17, RGB(46, 60, 100)), text(102, y, LIGHT, GOLD, "THIS RUN");
    snprintf(s, sizeof s, "%d", i + 1);
    text(80, y, LIGHT, GREY, s);
    snprintf(s, sizeof s, top_scores[i] ? "%06d" : "---", top_scores[i]);
    text_right(240, y, LIGHT, i == place ? GOLD : PALE, s);
  }
  snprintf(s, sizeof s, "THIS RUN  %06d", total);
  if (place == 4) text_mid(160, 164, LIGHT, GOLD, s);
  text(80, 196, LIGHT, GOLD, "^ AGAIN");
  text_right(240, 196, LIGHT, GREY, "MENU: MAP");
  leds_all(16 * LIGHTS, 0, 0);
  uint8_t pressed;
  while (!((pressed = wait_button()) & (BTN_UP | BTN_MENU))) {}
  g.score = 0;
  g.wave = 1;
  g.next_life = LIFE_EVERY;
  g.lives = LIVES;
  return pressed & BTN_MENU ? MAP : PLAY;
}

void owlwell_run(void) {
  static screen_t (*const screens[])(void) = {
    [TITLE] = title, [MAP] = map, [PLAY] = play, [CLEARED] = cleared, [LIFE_LOST] = life_lost, [RUN_OVER] = run_over};
  rng = badge_ms() | 1; // 0 until some game sets it, and then rnd() gives only zeros
  load_saved();
  g.number = saved.level;
  g.endless = false;
  for (screen = TITLE; screen != LEAVE;) {
    screen_t next = screens[screen]();
    // Leaving an endless run in any way ends it, so its score counts.
    if (g.endless && (screen == LIFE_LOST || (screen == PLAY && g.fate == PLAYING)) && (next == LEAVE || next == MAP)) enter_top(g.score);
    screen = next;
  }
}
