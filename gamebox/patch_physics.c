// Patch Night: ball, flippers and table. Reports events; never touches the score.
#include "badge.h"
#include "games.h"
#include "patch.h"
#include "patch_table.h"
#include "patch_tuning.h"
#include <math.h>
#include <string.h>

#define DT (1.0f / STEPS)
#define DEG 0.01745329f
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

const tune_t tune_default = {GRAVITY, WALL_BOUNCE, FLIP_UP_MS, FAN_OUT};
tune_t tune = {GRAVITY, WALL_BOUNCE, FLIP_UP_MS, FAN_OUT};

static void emit(sim_t *s, int what, int which, const ball_t *b) {
  if (s->events < MAX_EVENTS) s->event[s->events++] = (event_t){what, which, b - s->ball, b->x, b->y};
}

void sim_reset(sim_t *s, bool room) {
  memset(s, 0, sizeof *s);
  s->room = room;
  s->samples = (1 << SAMPLES) - 1;
  s->angle[0] = s->angle[1] = -FLIP_REST * DEG;
}

int sim_balls(const sim_t *s) {
  int n = 0;
  for (int i = 0; i < 3; i++) n += s->ball[i].state != OFF;
  return n;
}

int sim_serve(sim_t *s, bool automatic) {
  int at = -1;
  for (int i = 0; i < 3; i++) {
    const ball_t *b = &s->ball[i];
    if (b->state == OFF) at = i;
    else if (b->state == WAITING || (b->state == LIVE && b->x > LANE_X)) return -1;
  }
  if (at >= 0) s->ball[at] = (ball_t){.x = START_X, .y = START_Y, .state = WAITING, .automatic = automatic};
  return at;
}

void sim_launch(ball_t *b, float meter) {
  float over = LAUNCH_MIN + (LAUNCH_MAX - LAUNCH_MIN) * meter;
  b->vy = -LAUNCH_LOSS * sqrtf(2 * tune.gravity * 203 + over * over);
  b->vx = 0;
  b->state = LIVE;
}

void sample_at(const sim_t *s, int i, float *x, float *y) {
  int row = i / 4;
  float drift = s->steps * DT * (row % 2 ? -22 : 16 + row * 4);
  *x = -6 + fmodf(3200 + i % 4 * 80 + row * 30 + drift, 320);
  *y = 62 + row * 32;
}

// A surface at (px, py) moving at (sx, sy): pushes the ball out and bounces it. Returns how fast the ball came in.
static float touch(ball_t *b, float px, float py, float reach, float bounce, float sx, float sy) {
  float nx = b->x - px, ny = b->y - py, d = sqrtf(nx * nx + ny * ny);
  if (d >= reach) return -1;
  if (d < 0.001f) nx = 0, ny = -1;
  else nx /= d, ny /= d;
  b->x = px + nx * reach;
  b->y = py + ny * reach;
  float in = (b->vx - sx) * nx + (b->vy - sy) * ny;
  if (in >= 0) return 0;
  float push = (1 + (in > -REST_SPEED ? 0 : bounce)) * in;
  b->vx -= push * nx;
  b->vy -= push * ny;
  return -in;
}

static void nearest(const ball_t *b, float x1, float y1, float x2, float y2, float *px, float *py) {
  float dx = x2 - x1, dy = y2 - y1, t = ((b->x - x1) * dx + (b->y - y1) * dy) / (dx * dx + dy * dy);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  *px = x1 + t * dx;
  *py = y1 + t * dy;
}

// Leaves the part at no less than `speed`, straight away from it.
static void kick(ball_t *b, float nx, float ny, float speed) {
  float out = b->vx * nx + b->vy * ny;
  if (out < speed) b->vx += (speed - out) * nx, b->vy += (speed - out) * ny;
}

static void hit_wall(sim_t *s, ball_t *b, const wall_t *w) {
  int k = w->kind;
  if (k >= PATCH_1 && k <= PATCH_3 && s->patches >> (k - PATCH_1) & 1) return;
  float px, py;
  // Most walls are far away; this costs far less than the division in nearest().
  if (fminf(w->x1, w->x2) > b->x + BALL_R || fmaxf(w->x1, w->x2) < b->x - BALL_R || fminf(w->y1, w->y2) > b->y + BALL_R || fmaxf(w->y1, w->y2) < b->y - BALL_R) return;
  float nx = w->y2 - w->y1, ny = w->x1 - w->x2; // the gate's upper side, the slings' face after the sign below
  if (k == GATE && (b->vx * nx + b->vy * ny >= 0 || (b->x - w->x1) * nx + (b->y - w->y1) * ny < 0)) return;
  nearest(b, w->x1, w->y1, w->x2, w->y2, &px, &py);
  float in = touch(b, px, py, BALL_R, k == WALL || k == GATE ? tune.bounce : LIVELY_BOUNCE, 0, 0);
  if (in < 0) return;
  if ((k == SLING_L || k == SLING_R) && in > SLING_FROM && !b->cool) {
    float length = sqrtf(nx * nx + ny * ny) * (k == SLING_L ? 1 : -1);
    nx /= length, ny /= length;
    if ((b->x - px) * nx + (b->y - py) * ny < BALL_R * 0.7f) return; // only the face, not its ends
    kick(b, nx, ny, SLING_KICK);
    b->cool = 30;
    emit(s, SLING, k == SLING_R, b);
  }
  if (in < REST_SPEED || b->cool) return;
  if (k >= PATCH_1 && k <= PATCH_3) {
    s->patches |= 1 << (k - PATCH_1);
    emit(s, PATCH, k - PATCH_1, b);
  } else if (k == HONEY_L || k == HONEY_R || k == CORE_FACE) {
    b->cool = 30;
    if (k != CORE_FACE) emit(s, HONEY, k == HONEY_R, b);
    else if (!s->core_open) emit(s, CORE, 0, b);
    else {
      for (int i = 0; i < 3; i++) if (s->ball[i].state == IN_CORE) return;
      *b = (ball_t){.x = CORE_X, .y = CORE_Y - 6, .state = IN_CORE, .hold = CORE_HOLD};
      emit(s, CORE_IN, 0, b);
    }
  }
}

static void hit_arcs(ball_t *b) {
  if (b->y > 64 + BALL_R) return;
  for (int i = 0; i < COUNT(table_arcs); i++) {
    float dx = (b->x - table_arcs[i].cx) * table_arcs[i].side, dy = table_arcs[i].cy - b->y, r = table_arcs[i].r;
    if (dx < 0 || dy < 0 || (table_arcs[i].half && dy > dx)) continue;
    float d = sqrtf(dx * dx + dy * dy);
    if (fabsf(d - r) >= BALL_R || d < 1) continue;
    touch(b, table_arcs[i].cx + (b->x - table_arcs[i].cx) * r / d, table_arcs[i].cy - dy * r / d, BALL_R, 0, 0, 0);
  }
}

static void hit_flipper(sim_t *s, ball_t *b, int f) {
  if (b->y < PIVOT_Y - 30) return;
  float side = f ? -1 : 1, px = f ? PIVOT_R : PIVOT_L, x, y;
  nearest(b, px, PIVOT_Y, px + side * FLIP_LENGTH * cosf(s->angle[f]), PIVOT_Y - FLIP_LENGTH * sinf(s->angle[f]), &x, &y);
  float dx = b->x - x, dy = b->y - y, d = sqrtf(dx * dx + dy * dy);
  if (d >= BALL_R + FLIP_R || d < 0.001f) return;
  x += dx / d * FLIP_R; // from the middle line to the surface
  y += dy / d * FLIP_R;
  float w = s->turn[f] * STEPS * side; // counter-clockwise on the screen
  bool rising = s->turn[f] > 0;
  float left = (FLIP_TOP * DEG - s->angle[f]) / ((FLIP_TOP + FLIP_REST) * DEG) * tune.flip_ms;
  touch(b, x, y, BALL_R, rising && left < CATCH_MS ? 0 : FLIP_BOUNCE, w * (y - PIVOT_Y), -w * (x - px));
  if (rising) b->flipped = 3, b->side = f;
}

// A short table needs wider shots than a real flipper gives: once the ball has left the flipper, widen its angle.
static void fan_out(sim_t *s, ball_t *b) {
  if (!b->flipped) return;
  if (s->turn[b->side] > 0 && --b->flipped) return;
  b->flipped = 0;
  float speed = sqrtf(b->vx * b->vx + b->vy * b->vy), angle = atan2f(b->vx, -b->vy) * tune.fan_out;
  if (b->vy >= 0 || speed < 100) return;
  angle = fmaxf(-1.3f, fminf(1.3f, angle));
  b->vx = speed * sinf(angle);
  b->vy = -speed * cosf(angle);
}

static float rail_length(void) {
  float sum = 0;
  for (int i = 1; i < RAMP_POINTS; i++) sum += hypotf(ramp_path[i][0] - ramp_path[i - 1][0], ramp_path[i][1] - ramp_path[i - 1][1]);
  return sum;
}

// Returns the slope: how much the rail goes down the table per pixel.
static float rail_at(float along, float *x, float *y) {
  for (int i = 1;; i++) {
    float dx = ramp_path[i][0] - ramp_path[i - 1][0], dy = ramp_path[i][1] - ramp_path[i - 1][1], d = sqrtf(dx * dx + dy * dy);
    if (along < d || i == RAMP_POINTS - 1) {
      *x = ramp_path[i - 1][0] + dx * along / d;
      *y = ramp_path[i - 1][1] + dy * along / d;
      return dy / d;
    }
    along -= d;
  }
}

void sim_rail(const ball_t *b, float *x, float *y, float *height) {
  rail_at(b->along, x, y);
  float left = rail_length() - b->along;
  *height = fminf(6, fminf(b->along * 0.11f, left * 0.3f));
  if (b->state == RAIL_R) *x = TWIN(*x);
}

static void ride(sim_t *s, ball_t *b) {
  float x, y, slope = rail_at(b->along, &x, &y), end = rail_length();
  b->speed += tune.gravity * slope * DT;
  if (b->along > 80 && b->speed > RAIL_TOP) b->speed = RAIL_TOP;
  b->along += b->speed * DT;
  bool back = b->along <= 0, over = b->along >= end;
  rail_at(back ? 0 : b->along, &x, &y);
  b->x = b->state == RAIL_R ? TWIN(x) : x;
  b->y = y;
  if (!back && !over) return;
  if (over) emit(s, RAMP, b->state == RAIL_R, b);
  b->vx = 0;
  b->vy = fabsf(b->speed) * (over ? 0.5f : 1);
  b->low = false;
  b->state = LIVE;
}

static bool crossed(float before, float now, float line) { return before > line && now <= line; } // upwards

static void table_parts(sim_t *s, ball_t *b, float was_y) {
  for (int i = 0; i < 3; i++) {
    float in = touch(b, bumpers[i][0], bumpers[i][1], BALL_R + BUMPER_R, LIVELY_BOUNCE, 0, 0);
    if (in < 0) continue;
    kick(b, (b->x - bumpers[i][0]) / (BALL_R + BUMPER_R), (b->y - bumpers[i][1]) / (BALL_R + BUMPER_R), BUMPER_KICK);
    emit(s, BUMPER, i, b);
  }
  int lane = floorf((b->x - LANE_FIRST) / LANE_W);
  if (was_y < 35 && b->y >= 35 && lane >= 0 && lane < 3) emit(s, LANE, lane, b);
  bool left = b->x < 78, right = b->x > TWIN(78) && b->x < LANE_X;
  if ((crossed(was_y, b->y, SPIN_Y) || crossed(-was_y, -b->y, -SPIN_Y)) && left) s->spin_speed = fabsf(b->vy) * SPIN_PER_SPEED;
  if (b->y > 104) b->low = true;
  if (b->low && b->y < 62 && (left || right)) {
    b->low = false;
    emit(s, ORBIT, right, b);
  }
  for (int i = 0; i < 2; i++)
    if (crossed(was_y, b->y, RAMP_Y) && b->vy < 0 && fabsf(b->x - (i ? TWIN(RAMP_L) : RAMP_L)) < RAMP_HALF) {
      b->state = i ? RAIL_R : RAIL_L;
      b->along = 0;
      b->speed = -b->vy;
      return;
    }
  if (hypotf(b->x - SCOOP_X, b->y - SCOOP_Y) < SCOOP_R && b->x < SCOOP_X) {
    bool taken = false;
    for (int i = 0; i < 3; i++) taken |= s->ball[i].state == IN_SCOOP;
    if (taken) b->vx = -60; // the one inside comes out first
    else {
      *b = (ball_t){.x = SCOOP_X - 3, .y = SCOOP_Y, .state = IN_SCOOP, .hold = SCOOP_HOLD};
      emit(s, SCOOP, 0, b);
      return;
    }
  }
  if (crossed(-was_y, -b->y, -190) && (b->x < 75 || (b->x > TWIN(75) && b->x < LANE_X))) emit(s, OUTLANE, b->x > CORE_X, b);
  if (b->x > LANE_X) {
    if (crossed(was_y, b->y, 60)) b->low = false, emit(s, LAUNCHED, 0, b);
    if (b->y >= START_Y && b->vy >= 0) *b = (ball_t){.x = START_X, .y = START_Y, .state = WAITING, .automatic = b->automatic};
  }
}

static void move_ball(sim_t *s, ball_t *b) {
  float was_y = b->y;
  b->vy += tune.gravity * DT;
  b->vx += s->lean * DT;
  float speed = sqrtf(b->vx * b->vx + b->vy * b->vy), keep = 1 - DRAG * DT;
  if (speed * keep > TOP_SPEED) keep = TOP_SPEED / speed;
  b->x += (b->vx *= keep) * DT;
  b->y += (b->vy *= keep) * DT;
  if (b->cool) b->cool--;
  const wall_t *w = s->room ? room_walls : table_walls;
  for (int n = s->room ? COUNT(room_walls) : COUNT(table_walls); n--; w++) {
    hit_wall(s, b, w);
    if (b->state != LIVE) return;
  }
  for (int f = 0; f < 2; f++) hit_flipper(s, b, f);
  fan_out(s, b);
  if (s->room) {
    for (int i = 0; i < SAMPLES; i++) {
      float x, y;
      if (!(s->samples >> i & 1)) continue;
      sample_at(s, i, &x, &y);
      if (touch(b, x, y, BALL_R + SAMPLE_R, LIVELY_BOUNCE, 0, 0) < 0) continue;
      s->samples &= ~(1 << i);
      emit(s, SAMPLE, i, b);
    }
  } else {
    hit_arcs(b);
    table_parts(s, b, was_y);
  }
  if (b->state == LIVE && b->y > 246) {
    emit(s, DRAIN, b->x < 75 ? 1 : b->x > TWIN(75) ? 2 : 0, b);
    b->state = OFF;
  }
}

static void never_stuck(sim_t *s, ball_t *b) {
  if (hypotf(b->x - b->rest_x, b->y - b->rest_y) >= 3 || s->up[0] || s->up[1]) {
    b->rest_x = b->x, b->rest_y = b->y, b->still = 0;
    return;
  }
  float before = b->still;
  b->still += DT;
  if (b->still >= STILL_LOST) {
    emit(s, UNSTUCK, 0, b);
    *b = (ball_t){.x = START_X, .y = START_Y, .state = WAITING, .automatic = true};
  } else if (before < STILL_KICK && b->still >= STILL_KICK) {
    b->vx += rnd(161) - 80;
    b->vy -= 60 + rnd(60);
  }
}

static void collide_balls(ball_t *a, ball_t *b) {
  if (a->state != LIVE || b->state != LIVE) return;
  float nx = b->x - a->x, ny = b->y - a->y, d2 = nx * nx + ny * ny;
  if (d2 >= 4 * BALL_R * BALL_R || d2 < 0.0001f) return;
  float d = sqrtf(d2), apart = (2 * BALL_R - d) / 2;
  nx /= d, ny /= d;
  a->x -= nx * apart, a->y -= ny * apart;
  b->x += nx * apart, b->y += ny * apart;
  float in = (a->vx - b->vx) * nx + (a->vy - b->vy) * ny;
  if (in <= 0) return;
  in *= (1 + BALL_BOUNCE) / 2;
  a->vx -= in * nx, a->vy -= in * ny;
  b->vx += in * nx, b->vy += in * ny;
}

void sim_step(sim_t *s) {
  s->steps++;
  const float rest = -FLIP_REST * DEG, top = FLIP_TOP * DEG;
  for (int f = 0; f < 2; f++) {
    float was = s->angle[f], go = (top - rest) * DT * 1000 / (s->up[f] ? tune.flip_ms : -FLIP_DOWN_MS);
    s->angle[f] = fmaxf(rest, fminf(top, was + go));
    s->turn[f] = s->angle[f] - was;
  }
  for (int i = 0; i < 3; i++) {
    ball_t *b = &s->ball[i];
    if (b->state == LIVE) {
      move_ball(s, b);
      if (b->state == LIVE) never_stuck(s, b);
    } else if (b->state == RAIL_L || b->state == RAIL_R) ride(s, b);
    else if (b->state == IN_SCOOP && (b->hold -= DT) <= 0)
      *b = (ball_t){.x = SCOOP_X - SCOOP_R - 1, .y = SCOOP_Y, .vx = SCOOP_VX - rnd(20), .vy = SCOOP_VY, .state = LIVE, .low = true};
    else if (b->state == IN_CORE && (b->hold -= DT) <= 0)
      *b = (ball_t){.x = CORE_X, .y = CORE_Y + BALL_R + 1, .vx = (rnd(2) ? 1 : -1) * (80 + rnd(40)), .vy = 40, .state = LIVE, .low = true, .cool = 30};
  }
  for (int i = 0; i < 3; i++)
    for (int j = i + 1; j < 3; j++) collide_balls(&s->ball[i], &s->ball[j]);
  int turns = s->spin;
  s->spin += s->spin_speed * DT;
  s->spin_speed = s->spin_speed < 1 ? 0 : s->spin_speed * (1 - SPIN_DRAG * DT);
  if ((int)s->spin != turns) emit(s, SPIN, 0, s->ball);
  if (s->spin > 1000) s->spin -= 1000;
}

// Flips when a ball is about to leave the flipper, a little early or late by chance.
uint8_t sim_pilot(const sim_t *s) {
  uint8_t held = 0;
  for (int i = 0; i < 3; i++) {
    const ball_t *b = &s->ball[i];
    if (b->state != LIVE || b->y < PIVOT_Y - 12 || b->y > PIVOT_Y + 22 || b->vy < -40) continue;
    float dx = b->x - CORE_X;
    int wide = 24 - (s->steps / 64 * 7 + i) % 29; // sometimes it misses
    if (dx <= 0 && dx > -wide) held |= BTN_UP;
    if (dx >= 0 && dx < wide) held |= BTN_RIGHT;
  }
  return held;
}
