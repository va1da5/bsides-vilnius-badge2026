// Tilt Maze: roll the ball to the goal past holes, ghosts and rotating machines.
// Each level number always gives the same maze; test/test_games.c plays them.
#include "badge.h"
#include "games.h"
#include "lcd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLS 8
#define ROWS 6
#define CELL 36
#define WALL 6
#define X0 16 // centre of the left and top walls
#define Y0 20
#define BALL_R 6
#define HOLE_R 8
#define FALL_R 7 // the ball drops once its centre is this close to a hole's centre
#define GOAL_R 9

// Feel of the game: tune these on the badge.
#define ACCEL 750.0f // px/s^2 per g of tilt
#define DRAG 1.1f    // share of speed lost per second
#define BOUNCE 0.35f
#define DEAD_ZONE 0.025f // g, hides the sensor's own offset when the badge lies flat

#define GHOST_R 5         // for touching; drawn a little larger
#define GHOST_SIDE 8      // ghosts keep to one side of the corridor so the ball can pass
#define RING_R 28         // middle of the rotating ring's wall
#define RING_GAP 0.7f     // half of the opening, in radians
#define ARM_LEN 28        // turnstile arm
#define MAX_GHOSTS 3
#define MAX_HOLES 24

#define WHITE RGB(255, 255, 255)

typedef enum { ROLLING, FELL, BROKEN, WON } result_t;
typedef enum { RING, TURNSTILE } kind_t;

static bool vwall[ROWS][COLS + 1], hwall[ROWS + 1][COLS];
static struct { int x, y; } hole[MAX_HOLES];
static int hole_count, fell_into;
static int start_x, start_y, goal_x, goal_y;
static float bx, by, vx, vy;
static float zero_x, zero_y; // tilt that counts as level; 0 = lying flat
uint32_t rng;

// Rotating contraptions fill a chamber of 2x2 cells; cell is its top left one.
static struct { kind_t kind; int cell, x, y; float angle, speed; } machine[2];
static int machine_count;

// Ghosts walk back and forth along a fixed track; at = distance along it in cells.
static struct { int points, dir; float x[6], y[6], at, speed, px, py; } ghost[MAX_GHOSTS];
static int ghost_count;

static uint16_t floor_color[2], wall_color[LCD_W];

int rnd(int n) {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng % n;
}

static int cell_x(int c) { return X0 + c * CELL + CELL / 2; }
static int cell_y(int r) { return Y0 + r * CELL + CELL / 2; }

static const int step_r[] = {0, 0, 1, -1}, step_c[] = {1, -1, 0, 0};

static bool open_way(int cell, int d) {
  int r = cell / COLS, c = cell % COLS;
  return step_c[d] ? !vwall[r][c + (step_c[d] > 0)] : !hwall[r + (step_r[d] > 0)][c];
}

static int machine_at(int cell) {
  for (int i = 0; i < machine_count; i++) {
    int r = cell / COLS - machine[i].cell / COLS, c = cell % COLS - machine[i].cell % COLS;
    if (r >= 0 && r < 2 && c >= 0 && c < 2) return i;
  }
  return -1;
}

static void add_hole(int x, int y) {
  hole[hole_count].x = x;
  hole[hole_count++].y = y;
}

// Chambers count as one place. Returns that place's first cell.
static int place_of(int cell) {
  int m = machine_at(cell);
  return m < 0 ? cell : machine[m].cell;
}

// Carves a random maze. Returns the goal cell, or -1 if the route to it would not lead through
// every machine, entering and leaving by different corners.
static int carve(int level) {
  uint8_t stack[ROWS * COLS], depth[ROWS * COLS] = {0}, from[ROWS * COLS], into[ROWS * COLS];
  int top = 0, far = 0;
  memset(vwall, 1, sizeof vwall);
  memset(hwall, 1, sizeof hwall);
  hole_count = 0;

  for (int i = 0; i < machine_count; i++) {
    int r = rnd(ROWS - 1), c = rnd(COLS - 1);
    if (r + c == 0) return -1; // keep the start free
    machine[i].cell = r * COLS + c;
    machine[i].x = X0 + (c + 1) * CELL;
    machine[i].y = Y0 + (r + 1) * CELL;
    vwall[r][c + 1] = vwall[r + 1][c + 1] = hwall[r + 1][c] = hwall[r + 1][c + 1] = false;
  }
  if (machine_count == 2 && abs(machine[0].cell / COLS - machine[1].cell / COLS) < 2 &&
      abs(machine[0].cell % COLS - machine[1].cell % COLS) < 2) return -1;

  // Depth-first: exactly one route between any two places.
  stack[0] = 0;
  depth[0] = 1;
  while (top >= 0) {
    int place = stack[top], cells = machine_at(place) < 0 ? 1 : 4, options[16], n = 0;
    for (int i = 0; i < cells; i++)
      for (int d = 0; d < 4; d++) {
        int cell = place + i % 2 + i / 2 * COLS, r = cell / COLS + step_r[d], c = cell % COLS + step_c[d];
        if (r >= 0 && r < ROWS && c >= 0 && c < COLS && !depth[place_of(r * COLS + c)]) options[n++] = cell * 4 + d;
      }
    if (!n) { top--; continue; }
    int pick = options[rnd(n)], cell = pick / 4, d = pick % 4, r = cell / COLS, c = cell % COLS;
    if (step_c[d]) vwall[r][c + (step_c[d] > 0)] = false;
    else hwall[r + (step_r[d] > 0)][c] = false;
    int next = cell + step_r[d] * COLS + step_c[d], next_place = place_of(next);
    depth[next_place] = depth[place] + 1;
    from[next_place] = cell;
    into[next_place] = next;
    if (depth[next_place] > depth[far] && machine_at(next) < 0) far = next_place;
    stack[++top] = next_place;
  }

  // Walk back from the goal and give each machine on the way its pits.
  int passed = 0;
  for (int place = far; place;) {
    int leave = from[place], m = machine_at(leave);
    place = place_of(leave);
    if (m < 0) continue;
    if (into[place] == leave) return -1;
    passed++;
    if (machine[m].kind == RING) add_hole(machine[m].x, machine[m].y);
    else
      for (int i = 0, pits = level < 8 ? 1 : 2; i < 4 && pits; i++) {
        int corner = place + i % 2 + i / 2 * COLS;
        if (corner == leave || corner == into[place]) continue;
        add_hole(machine[m].x + (i % 2 ? 22 : -22), machine[m].y + (i / 2 ? 22 : -22));
        pits--;
      }
  }
  return passed == machine_count ? far : -1;
}

// Picks a random stretch of corridor and lays a track along one side of it.
static bool add_ghost(int level, bool taken[ROWS * COLS]) {
  int track[6], n = 0, cell = rnd(ROWS * COLS), want = 4 + rnd(3);
  if (taken[cell]) return false;
  bool used[ROWS * COLS] = {false};
  for (;;) {
    track[n++] = cell;
    used[cell] = true;
    if (n == want) break;
    int options[4], k = 0;
    for (int d = 0; d < 4; d++) {
      int next = cell + step_r[d] * COLS + step_c[d];
      if (open_way(cell, d) && !taken[next] && !used[next]) options[k++] = next;
    }
    if (!k) break;
    cell = options[rnd(k)];
  }
  if (n < 3) return false;
  int side = rnd(2) ? GHOST_SIDE : -GHOST_SIDE, g = ghost_count++;
  for (int i = 0; i < n; i++) {
    taken[track[i]] = true;
    int a = i ? i - 1 : 0, b = i < n - 1 ? i : n - 2; // the steps before and after this point
    int ar = track[a + 1] / COLS - track[a] / COLS, ac = track[a + 1] % COLS - track[a] % COLS;
    int br = track[b + 1] / COLS - track[b] / COLS, bc = track[b + 1] % COLS - track[b] % COLS;
    bool turn = ar != br || ac != bc;
    ghost[g].x[i] = cell_x(track[i] % COLS) - side * (turn ? ar + br : ar);
    ghost[g].y[i] = cell_y(track[i] / COLS) + side * (turn ? ac + bc : ac);
  }
  ghost[g].points = n;
  ghost[g].dir = 1;
  ghost[g].at = 0;
  ghost[g].speed = (26 + (level < 20 ? level : 20)) / (float)CELL;
  ghost[g].px = ghost[g].x[0];
  ghost[g].py = ghost[g].y[0];
  return true;
}

static void generate(int level) {
  rng = level * 2654435761u;
  if (!rng) rng = 1;

  // 1: holes. 2: a ghost. 3: a ring. 4: a turnstile. 5 and 6: ghost plus machine. From 7: everything.
  int ghosts = level < 2 || level == 3 || level == 4 ? 0 : level < 7 ? 1 : level < 12 ? 2 : MAX_GHOSTS;
  machine_count = level < 3 ? 0 : level < 7 ? 1 : 2;
  for (int i = 0; i < machine_count; i++) {
    machine[i].kind = (level + i) % 2 ? RING : TURNSTILE;
    machine[i].angle = 0;
    machine[i].speed = (rnd(2) ? 1 : -1) * (0.6f + 0.02f * (level < 20 ? level : 20));
  }
  int goal;
  while ((goal = carve(level)) < 0) {}
  start_x = cell_x(0);
  start_y = cell_y(0);
  goal_x = cell_x(goal % COLS);
  goal_y = cell_y(goal / COLS);

  bool taken[ROWS * COLS] = {false};
  taken[0] = taken[goal] = true;
  // No ghosts or holes in the machines or right outside them, where the ball rolls out blind.
  for (int i = 0; i < ROWS * COLS; i++) {
    if (machine_at(i) < 0) continue;
    taken[i] = true;
    for (int d = 0; d < 4; d++)
      if (open_way(i, d)) taken[i + step_r[d] * COLS + step_c[d]] = true;
  }
  ghost_count = 0;
  for (int tries = 0; ghost_count < ghosts && tries < 500; tries++) add_ghost(level, taken);

  // Dead ends get a hole in the middle, other cells one in a corner so the ball can squeeze past.
  int holes = level < 18 ? 4 + level / 2 : 12;
  for (int tries = 0; holes && tries < 1000; tries++) {
    int cell = rnd(ROWS * COLS), ways = 0;
    if (taken[cell]) continue;
    for (int d = 0; d < 4; d++) ways += open_way(cell, d);
    int x = cell_x(cell % COLS), y = cell_y(cell / COLS);
    if (ways > 1) {
      x += rnd(2) ? 8 : -8;
      y += rnd(2) ? 8 : -8;
    }
    add_hole(x, y);
    taken[cell] = true;
    holes--;
  }

  int h = level * 47 + 110;
  floor_color[0] = hue(h, 170, 100);
  floor_color[1] = hue(h + 8, 170, 125);
  for (int x = 0; x < LCD_W; x++) wall_color[x] = hue(h + 100 + x / 5, 200, 240);
}

static bool is_wall(int x, int y) {
  int gx = x - X0 + WALL / 2, gy = y - Y0 + WALL / 2;
  if (gx < 0 || gy < 0 || gx >= COLS * CELL + WALL || gy >= ROWS * CELL + WALL) return false;
  int c = gx / CELL, r = gy / CELL;
  bool on_v = gx % CELL < WALL, on_h = gy % CELL < WALL;
  if (on_v && on_h) // a post stands wherever a wall ends
    return (r < ROWS && vwall[r][c]) || (r && vwall[r - 1][c]) || (c < COLS && hwall[r][c]) || (c && hwall[r][c - 1]);
  return on_v ? vwall[r][c] : on_h ? hwall[r][c] : false;
}

// The parts of the maze that never move.
static uint16_t pixel(int x, int y) {
  if (is_wall(x, y)) {
    uint16_t c = wall_color[x];
    if (!is_wall(x - 1, y - 1)) return mix(c, WHITE, 20);
    if (!is_wall(x + 1, y + 1)) return mix(c, 0, 16);
    return c;
  }
  int gx = x - X0, gy = y - Y0;
  if (gx < 0 || gy < 0 || gx >= COLS * CELL || gy >= ROWS * CELL) return RGB(12, 8, 30);
  uint16_t color = floor_color[(gx / 12 + gy / 12) & 1];
  int dx = x - start_x, dy = y - start_y, d2 = dx * dx + dy * dy;
  if (d2 >= 81 && d2 <= 121) color = mix(color, WHITE, 16);
  for (int i = 0; i < hole_count; i++) {
    dx = x - hole[i].x, dy = y - hole[i].y, d2 = dx * dx + dy * dy;
    if (d2 <= HOLE_R * HOLE_R) return mix(0, color, dx + dy > 4 ? (dx + dy) : 0);
    if (d2 <= (HOLE_R + 2) * (HOLE_R + 2)) return mix(color, dx + dy > 0 ? WHITE : 0, 14);
  }
  return is_wall(x - 3, y - 3) ? mix(color, 0, 15) : color;
}

static void draw_floor(int x, int w) {
  for (int j = 16; j < LCD_H; j++)
    for (int i = x; i < x + w; i++) bg[j][i] = pixel(i, j);
  lcd_restore(x, 16, w, LCD_H - 16);
}

static void draw_ball(int cx, int cy, int r) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r) lcd_pixel(cx + x + 2, cy + y + 3, mix(fb[cy + y + 3][cx + x + 2], 0, 14));
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++) {
      if (x * x + y * y > r * r + 1) continue;
      int light = (x + 2) * (x + 2) + (y + 2) * (y + 2); // distance from the highlight
      lcd_pixel(cx + x, cy + y, light < 4 ? WHITE : mix(RGB(240, 245, 255), RGB(60, 70, 110), light > 64 ? 32 : light / 2));
    }
}

static void draw_machine(int i) {
  int cx = machine[i].x, cy = machine[i].y;
  float ux = cosf(machine[i].angle), uy = sinf(machine[i].angle);
  for (int y = -31; y <= 31; y++)
    for (int x = -31; x <= 31; x++) {
      int d2 = x * x + y * y;
      if (d2 > 31 * 31) continue;
      if (machine[i].kind == RING) {
        if (d2 < 26 * 26 || d2 > 30 * 30) continue;
        float turn = atan2f(y * ux - x * uy, x * ux + y * uy); // 0 = middle of the opening
        if (fabsf(turn) < RING_GAP) continue;
        uint16_t c = (int)((turn + 3.2f) * 4) % 2 ? RGB(255, 200, 40) : RGB(250, 110, 20);
        lcd_pixel(cx + x, cy + y, d2 < 27 * 27 ? mix(c, WHITE, 16) : d2 > 29 * 29 ? mix(c, 0, 14) : c);
      } else {
        float along = x * ux + y * uy, across = y * ux - x * uy;
        float near = fminf(fabsf(along), fabsf(across)), out = fmaxf(fabsf(along), fabsf(across));
        if (d2 <= 25) lcd_pixel(cx + x, cy + y, d2 <= 6 ? WHITE : RGB(90, 90, 120));
        else if (near <= 2.5f && out <= ARM_LEN + 2) lcd_pixel(cx + x, cy + y, (int)out / 6 % 2 ? RGB(255, 40, 60) : WHITE);
      }
    }
}

static void draw_ghost(int i, int t) {
  static const uint8_t half[] = {3, 5, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7}; // body width per row
  int cx = ghost[i].px, cy = ghost[i].py, next = (int)ghost[i].at + 1;
  if (next >= ghost[i].points) next = ghost[i].points - 1;
  int look_x = ghost[i].x[next] - ghost[i].x[next - 1], look_y = ghost[i].y[next] - ghost[i].y[next - 1];
  int ex = (look_x > 9) - (look_x < -9), ey = (look_y > 9) - (look_y < -9);
  uint16_t body = hue(i * 80 + 225, 170, 255);
  for (int y = 0; y < 13; y++)
    for (int x = -half[y]; x <= half[y]; x++) {
      if (y > 10 && (x + 20 + t / 150 % 2 * 2) % 4 < 2) continue; // rippling hem
      lcd_pixel(cx + x, cy - 7 + y, mix(body, 0, x > 4 ? 10 : 0));
    }
  for (int side = -3; side <= 3; side += 6) {
    lcd_disc(cx + side, cy - 2, 2, WHITE);
    lcd_fill(cx + side + ex * ghost[i].dir - 1 + (ex * ghost[i].dir < 0), cy - 2 + ey * ghost[i].dir, 2, 2, RGB(20, 20, 120));
  }
}

static void draw_goal(int t) { // pulsing rainbow rings
  for (int y = -13; y <= 13; y++)
    for (int x = -13; x <= 13; x++) {
      if (x * x + y * y > 13 * 13) continue;
      int d = (int)sqrtf(x * x + y * y);
      lcd_pixel(goal_x + x, goal_y + y, mix(hue(d * 14 - t / 6, 200, 255), WHITE, d < 4 ? 24 : 0));
    }
}

// Puts back the floor under last frame's moving things, then draws them in their new places.
static void draw_scene(int t, int ball_x, int ball_y, int ball_r) {
  static struct { int x, y, size; } covered[MAX_GHOSTS + 1];
  static int covered_count;
  for (int i = 0; i < covered_count; i++)
    lcd_restore(covered[i].x - covered[i].size, covered[i].y - covered[i].size, 2 * covered[i].size + 1, 2 * covered[i].size + 1);
  covered_count = 0;
  for (int i = 0; i < machine_count; i++) lcd_restore(machine[i].x - 31, machine[i].y - 31, 63, 63);
  lcd_restore(goal_x - 13, goal_y - 13, 27, 27);

  draw_goal(t);
  if (ball_r) draw_ball(ball_x, ball_y, ball_r);
  covered[covered_count].x = ball_x;
  covered[covered_count].y = ball_y;
  covered[covered_count++].size = 11;
  for (int i = 0; i < machine_count; i++) draw_machine(i);
  for (int i = 0; i < ghost_count; i++) {
    draw_ghost(i, t);
    covered[covered_count].x = ghost[i].px;
    covered[covered_count].y = ghost[i].py;
    covered[covered_count++].size = 9;
  }
}

static void move_world(float dt) {
  for (int i = 0; i < machine_count; i++) {
    machine[i].angle += machine[i].speed * dt;
    if (machine[i].angle > 6.2831853f) machine[i].angle -= 6.2831853f;
    if (machine[i].angle < 0) machine[i].angle += 6.2831853f;
  }
  for (int i = 0; i < ghost_count; i++) {
    float end = ghost[i].points - 1;
    ghost[i].at += ghost[i].dir * ghost[i].speed * dt;
    if (ghost[i].at >= end) { ghost[i].at = end; ghost[i].dir = -1; }
    if (ghost[i].at <= 0) { ghost[i].at = 0; ghost[i].dir = 1; }
    int k = ghost[i].at < end ? (int)ghost[i].at : ghost[i].points - 2;
    float f = ghost[i].at - k;
    ghost[i].px = ghost[i].x[k] + (ghost[i].x[k + 1] - ghost[i].x[k]) * f;
    ghost[i].py = ghost[i].y[k] + (ghost[i].y[k + 1] - ghost[i].y[k]) * f;
  }
}

// Keeps the ball `reach` px away from a point of a surface that moves with speed (sx, sy).
static void push(float x, float y, float reach, float sx, float sy) {
  float dx = bx - x, dy = by - y, d2 = dx * dx + dy * dy;
  if (d2 >= reach * reach || d2 == 0) return;
  float d = sqrtf(d2);
  dx /= d;
  dy /= d;
  bx = x + dx * reach;
  by = y + dy * reach;
  float speed = (vx - sx) * dx + (vy - sy) * dy;
  if (speed < 0) {
    vx -= (1 + BOUNCE) * speed * dx;
    vy -= (1 + BOUNCE) * speed * dy;
  }
}

static void hit_wall(float cx, float cy, bool vertical) {
  float half_w = vertical ? WALL / 2.0f : (CELL + WALL) / 2.0f, half_h = vertical ? (CELL + WALL) / 2.0f : WALL / 2.0f;
  push(fmaxf(cx - half_w, fminf(bx, cx + half_w)), fmaxf(cy - half_h, fminf(by, cy + half_h)), BALL_R, 0, 0);
}

static void hit_machine(int i) {
  float cx = machine[i].x, cy = machine[i].y, w = machine[i].speed, dx = bx - cx, dy = by - cy;
  if (dx * dx + dy * dy > 40 * 40) return;
  if (machine[i].kind == RING) {
    float a = atan2f(dy, dx), turn = remainderf(a - machine[i].angle, 6.2831853f);
    if (fabsf(turn) >= RING_GAP) {
      push(cx + RING_R * cosf(a), cy + RING_R * sinf(a), BALL_R + 2, 0, 0);
      return;
    }
    for (int side = -1; side <= 1; side += 2) { // the two ends beside the opening
      float px = RING_R * cosf(machine[i].angle + side * RING_GAP), py = RING_R * sinf(machine[i].angle + side * RING_GAP);
      push(cx + px, cy + py, BALL_R + 2, -w * py, w * px);
    }
  } else {
    push(cx, cy, BALL_R + 5, 0, 0);
    for (int arm = 0; arm < 2; arm++) {
      float ux = cosf(machine[i].angle + arm * 1.5707963f), uy = sinf(machine[i].angle + arm * 1.5707963f);
      float along = fmaxf(-ARM_LEN, fminf(ARM_LEN, (bx - cx) * ux + (by - cy) * uy)), px = along * ux, py = along * uy;
      push(cx + px, cy + py, BALL_R + 2.5f, -w * py, w * px);
    }
  }
}

static bool ball_within(float x, float y, float reach) {
  return (bx - x) * (bx - x) + (by - y) * (by - y) < reach * reach;
}

static result_t roll(float tilt_x, float tilt_y, float dt) {
  // Small steps: the ball never moves more than 2 px at once, so it cannot jump a wall.
  int steps = 1 + (int)((fabsf(vx) + fabsf(vy) + 2 * ACCEL * dt) * dt / 2);
  dt /= steps;
  while (steps--) {
    move_world(dt);
    vx += (tilt_x * ACCEL - vx * DRAG) * dt;
    vy += (tilt_y * ACCEL - vy * DRAG) * dt;
    bx += vx * dt;
    by += vy * dt;
    for (int i = 0; i < machine_count; i++) hit_machine(i);
    for (int r = 0; r < ROWS; r++)
      for (int c = 0; c <= COLS; c++)
        if (vwall[r][c]) hit_wall(X0 + c * CELL, cell_y(r), true);
    for (int r = 0; r <= ROWS; r++)
      for (int c = 0; c < COLS; c++)
        if (hwall[r][c]) hit_wall(cell_x(c), Y0 + r * CELL, false);
    for (fell_into = 0; fell_into < hole_count; fell_into++)
      if (ball_within(hole[fell_into].x, hole[fell_into].y, FALL_R)) return FELL;
    for (int i = 0; i < ghost_count; i++)
      if (ball_within(ghost[i].px, ghost[i].py, BALL_R + GHOST_R)) return BROKEN;
    if (ball_within(goal_x, goal_y, GOAL_R)) return WON;
  }
  return ROLLING;
}

static void ball_to_start(void) {
  bx = start_x;
  by = start_y;
  vx = vy = 0;
}

static void hud(int level, int falls, const char *right) {
  char s[24];
  snprintf(s, sizeof s, "LEVEL %d", level);
  lcd_fill(0, 0, LCD_W, 16, RGB(12, 8, 30));
  lcd_text_big(14, 0, 1, RGB(255, 220, 90), s);
  snprintf(s, sizeof s, "LOST %d", falls);
  lcd_text_big(118, 0, 1, RGB(255, 120, 120), s);
  lcd_text_big(306 - 9 * (int)strlen(right), 0, 1, WHITE, right);
}

static float dead_zone(float v) { return fabsf(v) < DEAD_ZONE ? 0 : v; }

// Shrinks the ball into the hole. The rest of the maze keeps moving.
static void fall_animation(void) {
  int hx = hole[fell_into].x, hy = hole[fell_into].y;
  for (int i = 0; i <= 24; i++) {
    move_world(0.02f);
    draw_scene(badge_ms(), bx + (hx - bx) * i / 24, by + (hy - by) * i / 24, i < 24 ? BALL_R - i / 4 : 0);
    leds_all(40 - i, 0, 0);
    badge_frame();
  }
}

// The ball bursts into shards that fly apart and shrink.
static void break_animation(void) {
  int x = bx, y = by;
  for (int i = 0; i <= 30; i++) {
    lcd_restore(x - 44, y - 44 < 16 ? 16 : y - 44, 89, y - 44 < 16 ? y + 29 : 89);
    move_world(0.02f);
    draw_scene(badge_ms(), x, y, 0);
    for (int k = 0; k < 14 && i < 30; k++) {
      float far = i * (0.7f + k % 4 * 0.2f);
      int size = 4 - i / 9, py = y + far * sinf(k * 0.45f);
      if (py >= 20) lcd_fill(x + far * cosf(k * 0.45f), py, size, size, k % 3 ? RGB(220, 230, 255) : RGB(255, 150, 40));
    }
    leds_all(i % 6 < 3 ? 45 - i : 0, i % 6 < 3 ? 14 - i / 3 : 0, 0);
    badge_frame();
  }
}

// Returns false if the player wants to leave.
static bool level_won(int level, int falls, int seconds, bool saved) {
  static const char *const hints[5] = {"MENU", 0, 0, 0, "NEXT"};
  char s[40];
  lcd_fill(36, 66, 248, 112, WHITE);
  lcd_fill(39, 69, 242, 106, RGB(40, 20, 90));
  snprintf(s, sizeof s, "Time %d:%02d   Lost %d", seconds / 60, seconds % 60, falls);
  lcd_text_big(160 - 9 * (int)strlen(s) / 2, 122, 1, WHITE, s);
  snprintf(s, sizeof s, saved ? "Next: level %d" : "Next: level %d (not saved)", level + 1);
  lcd_text_big(160 - 9 * (int)strlen(s) / 2, 146, 1, RGB(255, 220, 90), s);
  lcd_fill(0, 220, LCD_W, 20, RGB(40, 20, 90));
  button_hints(hints, WHITE);
  while (1) {
    int t = badge_ms() % 1000000;
    for (int i = 0; i < 12; i++) {
      char c[2] = {"LEVEL CLEAR!"[i]};
      lcd_text_big(52 + i * 18, 80, 2, hue(t / 5 + i * 18, 170, 255), c);
    }
    leds_rainbow(t / 2);
    uint8_t pressed = badge_frame();
    if (pressed & BTN_MENU) return false;
    if (pressed & BTN_RIGHT) return true;
  }
}

static int reached; // level to continue at, 0 = not loaded yet

static bool play_level(int level) {
  int falls = 0, shown_second = -1, notice_until = 0;
  bool held = false; // an arrow, since held_from
  uint32_t held_from = 0;
  float tilt_x = 0, tilt_y = 0;

  generate(level);
  ball_to_start();
  static const char *const news[] = {"NEW: GHOST", "NEW: RING", "NEW: SPINNER"};
  hud(level, falls, level >= 2 && level <= 4 ? news[level - 2] : "GET READY");
  uint8_t glow[3];
  hsv(level * 47 + 210, 230, 14, glow);
  leds_all(glow[0], glow[1], glow[2]);

  // Draw the maze column by column.
  for (int x = 0; x < LCD_W; x += 8) {
    draw_floor(x, 8);
    if (badge_frame() & BTN_MENU) return false;
  }

  uint32_t begin = badge_ms(), last = begin;
  float fx = 0, fy = 0; // smoothed tilt
  while (1) {
    uint32_t now = badge_ms();
    float dt = fminf((now - last) / 1000.0f, 0.05f);
    last = now;
    bool imu_ok = badge_tilt(&tilt_x, &tilt_y);
    if (imu_ok) {
      fx += (tilt_x - zero_x - fx) * 0.5f;
      fy += (tilt_y - zero_y - fy) * 0.5f;
    } else fx = fy = 0;

    int seconds = (now - begin) / 1000;
    result_t result = roll(dead_zone(fx), dead_zone(fy), dt);
    draw_scene(now, bx, by, BALL_R);
    if (seconds != shown_second) {
      char s[16];
      snprintf(s, sizeof s, !imu_ok ? "NO IMU" : seconds < notice_until ? "ANGLE SET" : "%d:%02d", seconds / 60, seconds % 60);
      hud(level, falls, s);
      shown_second = seconds;
    }
    uint8_t pressed = badge_frame();
    if (pressed & BTN_MENU) return false;
    // Holding an arrow for a second makes the current angle "level". A tap must not: thumbs brush the buttons.
    if (pressed) { held = true; held_from = now; }
    if (!(badge_buttons() & ~BTN_MENU)) held = false;
    if (held && now - held_from >= 1000) {
      held = false;
      zero_x = tilt_x;
      zero_y = tilt_y;
      notice_until = seconds + 2;
      shown_second = -1;
    }
    if (result == FELL || result == BROKEN) {
      falls++;
      shown_second = -1;
      if (result == FELL) fall_animation();
      else break_animation();
      ball_to_start();
      leds_all(glow[0], glow[1], glow[2]);
      last = badge_ms();
    }
    if (result == WON) {
      reached = level + 1;
      return level_won(level, falls, seconds, save_store(SAVE_MAZE, reached));
    }
  }
}

// Continue or start over. Returns the level to play, 0 to leave.
// Starting over replaces the saved level only once level 1 is cleared, so a slip costs nothing.
static int choose_level(void) {
  static const char *const hints[5] = {"MENU", 0, 0, "NEW", "GO ON"};
  char s[24];
  lcd_fill(0, 0, LCD_W, LCD_H, RGB(12, 8, 30));
  lcd_text_big(79, 50, 2, RGB(255, 220, 90), "TILT MAZE");
  snprintf(s, sizeof s, "GO ON: level %d", reached);
  lcd_text_big(160 - 9 * (int)strlen(s) / 2, 110, 1, WHITE, s);
  lcd_text_big(79, 140, 1, WHITE, "NEW: from level 1");
  button_hints(hints, WHITE);
  while (1) {
    leds_rainbow(badge_ms() % 1000000 / 12);
    uint8_t pressed = badge_frame();
    if (pressed & BTN_MENU) return 0;
    if (pressed & BTN_RIGHT) return reached;
    if (pressed & BTN_LEFT) return 1;
  }
}

void maze_run(void) {
  if (!reached) reached = save_load(SAVE_MAZE);
  if (!reached) reached = 1;
  int level = reached > 1 ? choose_level() : 1;
  if (!level) return;
  zero_x = zero_y = 0;
  while (play_level(level)) level++;
}
