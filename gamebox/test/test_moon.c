// An automatic pilot flies Moon Cave's real physics: it searches a way down and tips the thrusters to follow it.
#include "../moon.c"
#include <assert.h>
#include <stdlib.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, pixels_sent;
extern uint8_t held_now;
extern uint8_t (*pilot)(void);

#define CELL 8
#define COLS (LCD_W / CELL)
#define AHEAD 45
#define BEHIND 12
#define CELLS ((AHEAD + BEHIND) * COLS)

static float goal_x, goal_y, owed[2];
static int ticks;

static bool straight(float x, float y) {
  for (float t = 0.25f; t < 1; t += 0.25f)
    if (!clear(g.x + (x - g.x) * t, g.y + (y - g.y) * t, SHIP_R + 1)) return false;
  return true;
}

// Aims a few cells along the shortest way to the deepest reachable place.
static void way_down(void) {
  static int from[CELLS], queue[CELLS], path[CELLS];
  int top = (int)g.y / CELL - BEHIND, start = BEHIND * COLS + (int)g.x / CELL, deepest = start, count = 0;
  for (int i = 0; i < CELLS; i++) from[i] = -1;
  from[start] = start;
  queue[count++] = start;
  for (int q = 0; q < count; q++) {
    int c = queue[q], col = c % COLS;
    if (c / COLS > deepest / COLS) deepest = c;
    bool near = abs(col - start % COLS) < 3 && abs(c / COLS - BEHIND) < 3; // it may touch rock now
    int next[] = {c + COLS, col < COLS - 1 ? c + 1 : -1, col > 0 ? c - 1 : -1, c - COLS};
    for (int i = 0; i < 4; i++) {
      int n = next[i];
      if (n < 0 || n >= CELLS || from[n] >= 0 || !clear(n % COLS * CELL + 4, (top + n / COLS) * CELL + 4, near ? 4 : SHIP_R + 5)) continue;
      from[n] = c;
      queue[count++] = n;
    }
  }
  int length = 0;
  for (int c = deepest; c != start; c = from[c]) path[length++] = c; // backwards, without the start
  for (int i = length < 5 ? length : 5; i > 0; i--) {
    int c = path[length - i];
    goal_x = c % COLS * CELL + 4;
    goal_y = (top + c / COLS) * CELL + 4;
    if (i <= 2 || straight(goal_x, goal_y)) return; // never cut a corner
  }
}

static uint8_t autopilot(float speed) {
  if (ticks++ % 20 == 0) {
    if (g.eye.state == FIGHT) { // keep the eye between the ship and the missile
      float mx = g.eye.x, my = g.eye.ey - 1;
      for (int i = g.thing_count; i--;)
        if (g.things[i].kind == MISSILE) mx = g.things[i].x, my = g.things[i].y;
      float a = atan2f(g.eye.ey - my, g.eye.x - mx), ex = g.eye.x - g.x, ey = g.eye.ey - g.y;
      goal_x = clamp(g.eye.x + 62 * cosf(a), 35, 285);
      goal_y = clamp(g.eye.ey + 62 * sinf(a), g.eye.y + 30, g.eye.y + 170);
      float x = goal_x - g.x, y = goal_y - g.y;
      if (length(ex, ey) < EYE_R + 35 && x * ex + y * ey > 0) { // fly around it, not through
        int s = ex * y - ey * x < 0 ? -1 : 1;
        goal_x = g.x - s * ey;
        goal_y = g.y + s * ex;
      }
    } else way_down();
    if (g.landed > 0) goal_y = g.y - 25; // take off first
  }
  float dx = goal_x - g.x, dy = goal_y - g.y, d = fmaxf(20, length(dx, dy));
  float side = (dx / d * speed - g.vx) * 2, up = GRAVITY - (dy / d * speed - g.vy) * 3, unit = 72 / (1 + CARGO_MASS * g.cargo);
  uint8_t held = 0;
  for (int i = 0; i < 2; i++) {
    owed[i] = clamp(owed[i], -0.1f, 0.1f) + clamp((up + (i ? -side : side)) / 2 / unit, 0, 1) * STEP;
    if (owed[i] <= 0) continue;
    owed[i] -= STEP;
    held |= i ? RIGHT_THRUSTER : LEFT_THRUSTER;
  }
  return held;
}

static void steps(int count, bool left, bool right) { while (count--) step(left, right); }

static void test_thrusters(void) {
  float x[4], y[4], angle[4];
  for (int i = 0; i < 4; i++) {
    new_game(5);
    x[i] = -g.x, y[i] = -g.y;
    steps(40, i & 1, i & 2);
    x[i] += g.x, y[i] += g.y, angle[i] = g.angle;
  }
  assert(x[1] > 2 && y[1] < 0 && angle[1] > 0.1f); // the left one goes up, right and leans right
  assert(fabsf(x[1] + x[2]) < 0.01f && fabsf(angle[1] + angle[2]) < 0.01f);
  assert(fabsf(x[3]) < 0.01f && fabsf(angle[3]) < 0.01f && y[3] < y[1]);
  assert(fabsf(y[0]) <= 1.5f);
}

static void test_rules(void) {
  new_game(3); // a pad refuels, repairs and pays 5 * n * n
  g.pads[0].used = false;
  g.y -= 10;
  g.fuel = 10;
  g.hull = 1;
  g.cargo = 6;
  steps(400, false, false);
  assert(g.on_pad && g.fuel == 100 && g.hull == 2 && !g.cargo && g.score == 180);

  new_game(3); // a hard landing
  g.vy = 120;
  g.y -= 10;
  steps(30, false, false);
  assert(g.hull == 2);

  new_game(3);
  g.pad_count = 0;
  g.fuel = 0;
  steps(300, true, true);
  assert(g.dead && !strcmp(g.cause, "OUT OF FUEL"));

  new_game(3); // what appears while the things are walked must survive the step
  g.things[0] = (thing_t){.kind = SPITTER, .x = g.x + 60, .y = g.y - 40, .t = 2.39f};
  g.thing_count = 1;
  steps(5, false, false);
  assert(g.thing_count == 2 && g.things[0].kind == SPITTER && g.things[1].kind == SHOT);
  g.eye.state = FIGHT;
  g.eye.y = -60, g.eye.x = 160, g.eye.ey = 40, g.eye.hp = 1;
  g.things[0] = (thing_t){.kind = MISSILE, .x = 160, .y = 65, .vy = -78, .on = true};
  g.thing_count = 1;
  steps(40, false, false);
  int relics = 0;
  for (int i = 0; i < g.thing_count; i++) relics += g.things[i].kind == RELIC;
  assert(g.eye.state == DEAD && relics == 3);

  new_game(3); // the eye pushes the ship away but does not hurt it
  g.eye.state = FIGHT;
  g.eye.y = g.y - 125, g.x = 140; // run_eye() starts the eye at x 160, 125 below the room's top
  run_eye();
  assert(g.hull == MAX_HULL && g.vx < 0);

  int harmless = 0;
  for (int i = 0; i < 310; i++) { // a laser gate hurts only while it burns
    new_game(3);
    g.things[0] = (thing_t){.kind = LASER, .x = 160, .y = g.y, .t = i * STEP};
    g.thing_count = 1;
    step(false, false);
    assert(g.hull == (laser_state(g.things) == BURNING ? 2 : 3));
    harmless += g.hull == 3;
  }
  assert(harmless * STEP > 3 * 2 * SHIP_R / 50.0f); // three times what a ship at 50 px/s needs
}

// Down to 750 m, past both kinds of boss. It does not dodge creatures, so the hull is refilled.
static void test_caves(void) {
  static const struct { int depth; const char *path; } shots[] = {{30, "build/moon1.ppm"}, {150, "build/moon2.ppm"}, {345, "build/moon3.ppm"}, {560, "build/moon4.ppm"}};
  int lost = 0; // hull, to the first sentinel
  for (int seed = 1; seed <= 30; seed++) {
    new_game(seed * 7919);
    cam = g.y - SHIP_Y;
    owed[0] = owed[1] = 0;
    int crowd = 0, frames = 0, shot = 0, bosses_shown = 0;
    pixels_sent = 0;
    for (int t = 0; t < 40000 && g.deepest < 750; t++) {
      g.hull = 50;
      g.fuel = fmaxf(g.fuel, 20);
      uint8_t held = autopilot(g.worm.here ? 75 : 50);
      bool first_fight = g.eye.state == FIGHT && !g.bosses;
      step(held & LEFT_THRUSTER, held & RIGHT_THRUSTER);
      if (first_fight) lost += 50 - g.hull;
      if (g.thing_count > crowd) crowd = g.thing_count;
      if (seed > 2 || t % 2) continue;
      if (g.hull > MAX_HULL) g.hull = MAX_HULL;
      draw();
      draw_leds();
      lcd_flush();
      frames++;
      if (seed > 1) continue;
      if (shot < 4 && g.deepest >= shots[shot].depth) save(shots[shot++].path);
      if (!bosses_shown && g.eye.state == FIGHT && g.eye.t > 4) save("build/moon_eye.ppm"), bosses_shown++;
    }
    if (g.deepest < 750 || g.bosses != 2 || crowd >= MAX_THINGS)
      printf("cave %d: stuck at %d m, x %.0f y %.0f, cargo %d, %d bosses, %d things\n", seed, g.deepest, g.x, g.y, g.cargo, g.bosses, crowd);
    assert(g.deepest >= 750 && g.bosses == 2 && crowd < MAX_THINGS);
    if (frames) printf("moon cave: %u%% of the screen sent per frame\n", pixels_sent / frames / 768);
  }
  printf("moon cave: the first sentinel costs %d.%d hull on average\n", lost / 30, lost % 30 / 3);
  assert(lost < 30 * MAX_HULL); // a full hull must be enough for a typical fight
}

// --- The whole game from the menu: fly until lost, look at the results, play again, leave ---
static int phase, wait;
static uint8_t player(void) {
  if (phase == 0 || (phase == 1 && g.dead_for >= 1.5f && ++wait > 5)) { // the title, then the results
    if (phase) save("build/moon_results.ppm");
    else save("build/moon_title.ppm");
    phase++;
    held_now = 0;
    return BTN_UP;
  }
  held_now = g.dead ? 0 : autopilot(90); // too fast to live long
  return phase == 2 && g.time > 1 ? (held_now = BTN_MENU) : 0;
}

static void test_flow(void) {
  phase = wait = 0;
  pilot = player;
  moon_run();
  pilot = 0;
  held_now = 0;
  assert(phase == 2 && best > 0 && save_load(SAVE_MOON) == best);
}

// The autopilot outruns the worm, so show it close up.
static void test_worm(void) {
  new_game(7);
  g.worm.here = true;
  g.y += 400;
  cam = g.y - CHASED_Y;
  for (int i = 0; i < 200; i++) {
    g.worm.y = g.y - WORM_BEHIND - 20 + i; // from out of sight to past the ship
    draw();
    if (i == 130) lcd_flush(), save("build/moon_worm.ppm");
  }
  g.worm.y = g.y;
  g.worm.end = g.y + 999;
  step(false, false);
  assert(g.hull == 2 && g.vy >= 60 && g.worm.y < g.y - 90); // bitten
}

void test_moon(void) {
  test_thrusters();
  test_rules();
  test_caves();
  test_worm();
  test_flow();
}
