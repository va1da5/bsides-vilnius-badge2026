// Runs the real screen, menu and game code against a fake ST7789, IMU and buttons.
// Writes screenshots to build/*.ppm.
#define main firmware_main
#include "../main.c"
#undef main
#undef WHITE
#include "../maze.c"
#include "../ui.h"
#include "spi.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static int max(int a, int b) { return a > b ? a : b; }
int hspi3;
uint32_t pixels_sent;
void test_bunny(void); // in test_bunny.c
void test_blackjack(void); // in test_blackjack.c
void test_moon(void);  // in test_moon.c
void test_room(void);  // in test_room.c
static uint16_t panel[LCD_H][LCD_W];
static int dc, reg, left, right, top, bottom, x, y;

void HAL_Delay(uint32_t ms) { (void)ms; }
void Error_Handler(void) { abort(); }
void HAL_GPIO_WritePin(int port, int pin, GPIO_PinState s) { (void)port; if (pin == LCD_DC_Pin) dc = s; }

int HAL_SPI_Transmit(int *spi, const uint8_t *d, uint16_t len, uint32_t timeout) {
  (void)spi; (void)timeout;
  assert(len > 0);
  if (!dc) {
    assert(len == 1);
    reg = *d;
    if (reg == 0x2C) { x = left; y = top; }
  } else if (reg == 0x2A) {
    left = d[0] << 8 | d[1]; right = d[2] << 8 | d[3];
    assert(left <= right && right < LCD_W);
  } else if (reg == 0x2B) {
    top = d[0] << 8 | d[1]; bottom = d[2] << 8 | d[3];
    assert(top <= bottom && bottom < LCD_H);
  } else if (reg == 0x2C || reg == 0x3C) {
    pixels_sent += len / 2;
    for (int i = 0; i < len; i += 2) {
      assert(y <= bottom); // more pixels than the window holds
      panel[y][x] = d[i] << 8 | d[i + 1];
      if (++x > right) { x = left; y++; }
    }
  }
  return HAL_OK;
}

void save(const char *path) {
  FILE *f = fopen(path, "wb");
  assert(f);
  fprintf(f, "P6 %d %d 255\n", LCD_W, LCD_H);
  for (int i = 0; i < LCD_W * LCD_H; i++) {
    uint16_t c = panel[i / LCD_W][i % LCD_W];
    fputc((c >> 11) * 255 / 31, f); fputc((c >> 5 & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
  }
  fclose(f);
}

// --- Fake badge ---
uint32_t ms;
uint8_t pressed_now;
uint8_t (*pilot)(void); // when set, decides which buttons are pressed in each frame
uint8_t held_now;
static uint32_t flat_from;
uint32_t menu_at = UINT32_MAX;
static uint16_t dist[LCD_H][LCD_W]; // steps to the goal for the ball's centre, 0 = blocked

static int fake_mv;
static bool fake_charging;
int badge_battery(bool *charging) { *charging = fake_charging; return fake_mv; }
void badge_init(void) {}
uint32_t badge_ms(void) { return ms; }
static uint32_t up_from, up_to; // UP is held between these times
uint8_t badge_buttons(void) { return held_now | (ms >= up_from && ms < up_to ? BTN_UP : 0) | (ms >= menu_at ? BTN_MENU : 0); }
uint8_t badge_frame(void) {
  lcd_flush();
  uint8_t before = badge_buttons();
  ms += 20;
  if (pilot) return pilot();
  return ms >= menu_at ? BTN_MENU : pressed_now | (badge_buttons() & ~before);
}
int backlight = 100, led_peak, led_jump; // the brightest LED value and the biggest change so far
uint8_t badge_idle(uint32_t delay) {
  ms += delay;
  return ms >= menu_at ? BTN_MENU : pressed_now;
}
void badge_backlight(int percent) { backlight = percent; }
void badge_leds(led_rgb_t leds[LED_COUNT]) {
  static int before;
  int now = leds[0].r;
  led_peak = max(led_peak, max(now, max(leds[0].g, leds[0].b)));
  led_jump = max(led_jump, abs(now - before));
  before = now;
}
const imu_view_t *badge_imu(void) { static imu_view_t v; return &v; }
bool badge_tilt(float *r, float *d) { *r = 0; *d = ms < flat_from ? 0.8f : 0; return true; }

static bool near_track(float x, float y) {
  bx = x, by = y;
  for (int g = 0; g < ghost_count; g++)
    for (int i = 0; i < (ghost[g].points - 1) * 8; i++) {
      int a = i / 8;
      if (ball_within(ghost[g].x[a] + (ghost[g].x[a + 1] - ghost[g].x[a]) * (i % 8) / 8,
                      ghost[g].y[a] + (ghost[g].y[a + 1] - ghost[g].y[a]) * (i % 8) / 8, BALL_R + GHOST_R + 1)) return true;
    }
  return false;
}

static bool risky[LCD_H][LCD_W]; // a ghost can reach the ball here

// Finds the cheapest way to the goal from everywhere, 2 px clear of holes. Ghost tracks are crossed, not followed.
static void explore(void) {
  enum { TRACK_COST = 25 };
  static bool free_spot[LCD_H][LCD_W];
  static int queue[TRACK_COST + 1][LCD_W * LCD_H];
  int count[TRACK_COST + 1] = {0};
  for (int y = 0; y < LCD_H; y++)
    for (int x = 0; x < LCD_W; x++) {
      bool ok = x > X0 + 8 && x < X0 + COLS * CELL - 8 && y > Y0 + 8 && y < Y0 + ROWS * CELL - 8;
      for (int j = -BALL_R; j <= BALL_R && ok; j++)
        for (int i = -BALL_R; i <= BALL_R && ok; i++)
          if (i * i + j * j < BALL_R * BALL_R && is_wall(x + i, y + j)) ok = false;
      risky[y][x] = ok && near_track(x, y);
      bx = x, by = y;
      for (int i = 0; i < hole_count && ok; i++) ok = !ball_within(hole[i].x, hole[i].y, FALL_R + 2);
      free_spot[y][x] = ok;
    }
  memset(dist, 0, sizeof dist);
  dist[goal_y][goal_x] = 1;
  queue[1][count[1]++] = goal_y * LCD_W + goal_x;
  for (int cost = 1, idle = 0; idle <= TRACK_COST; cost++) {
    int b = cost % (TRACK_COST + 1);
    idle = count[b] ? 0 : idle + 1;
    for (int q = 0; q < count[b]; q++) {
      int x = queue[b][q] % LCD_W, y = queue[b][q] / LCD_W;
      if (dist[y][x] != cost) continue;
      for (int k = 0; k < 4; k++) {
        int nx = x + step_c[k], ny = y + step_r[k], to = cost + (risky[ny][nx] ? TRACK_COST : 1);
        if (!free_spot[ny][nx] || (dist[ny][nx] && dist[ny][nx] <= to)) continue;
        dist[ny][nx] = to;
        int n = to % (TRACK_COST + 1);
        queue[n][count[n]++] = ny * LCD_W + nx;
      }
    }
    count[b] = 0;
  }
}

// Where a sensible player would steer inside a machine's chamber. False = just follow the route.
static bool machine_target(float *x, float *y, bool wait) {
  for (int m = 0; m < machine_count; m++) {
    float dx = bx - machine[m].x, dy = by - machine[m].y, d = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);
    if (fabsf(dx) > 30 || fabsf(dy) > 30) continue;
    int exit_x = 0, exit_y = 0, best = INT32_MAX;
    for (int i = 0; i < 4; i++) {
      int px = i % 2 ? 25 : -25, py = i / 2 ? 25 : -25, there = dist[machine[m].y + py][machine[m].x + px];
      if (there && there < best) { best = there; exit_x = px; exit_y = py; }
    }
    float turn = remainderf(atan2f(exit_y, exit_x) - a, 6.2831853f), aim, reach;
    if (d > 31 && fabsf(turn) < 0.7f) { // through; the corner is out of the machine's reach
      *x = machine[m].x + (exit_x > 0 ? 27 : -27);
      *y = machine[m].y + (exit_y > 0 ? 27 : -27);
      return wait;
    }
    if (machine[m].kind == RING) {
      bool inside = d < 25;
      if (inside && fabsf(turn) < 0.25f) { *x = machine[m].x + exit_x; *y = machine[m].y + exit_y; return true; }
      aim = a + (inside ? fmaxf(-0.5f, fminf(0.5f, turn)) : 0);
      reach = inside ? 18 : fabsf(turn) < 0.7f ? 36 : 18;
    } else {
      if (fabsf(turn) < 0.4f) { *x = machine[m].x + exit_x; *y = machine[m].y + exit_y; return true; }
      aim = a + (machine[m].speed > 0 ? 0.5f : -0.5f); // ride along
      reach = 20;
    }
    *x = machine[m].x + reach * cosf(aim);
    *y = machine[m].y + reach * sinf(aim);
    return true;
  }
  return false;
}

// Plays a level through the real physics. Returns the number of balls lost, or -1 if it gave up.
static int autoplay(int *time) {
  int lost = 0;
  float last_x[MAX_GHOSTS] = {0}, last_y[MAX_GHOSTS] = {0};
  ball_to_start();
  for (int t = 0; t < 900000; t += 20) {
    int x = bx, y = by;
    bool safe = !risky[y][x];
    for (int r = 1; r < 14 && !dist[y][x]; r++) // pushed off the route: head back to it
      for (int k = 0; k < 16 && !dist[y][x]; k++) {
        x = fmaxf(0, fminf(LCD_W - 1, bx + r * cosf(k * 0.3927f)));
        y = fmaxf(0, fminf(LCD_H - 1, by + r * sinf(k * 0.3927f)));
      }
    bool wait = false;
    for (int look = 0; look < 14; look++) {
      int at_x = x, at_y = y, best = dist[y][x];
      float best_gap = 0;
      for (int k = 0; k < 4; k++) { // among equally short ways, take the one leading away from machines
        int nx = at_x + step_c[k], ny = at_y + step_r[k], there = dist[ny][nx];
        float gap = 1000;
        for (int m = 0; m < machine_count; m++) gap = fminf(gap, hypotf(nx - machine[m].x, ny - machine[m].y));
        if (!there || there > best || there == dist[at_y][at_x] || (there == best && gap <= best_gap)) continue;
        best = there;
        best_gap = gap;
        x = nx;
        y = ny;
      }
      if (risky[y][x] && safe) // let ghosts pass before crossing their track
        for (int g = 0; g < ghost_count; g++) {
          float d = hypotf(ghost[g].px - x, ghost[g].py - y), before = hypotf(last_x[g] - x, last_y[g] - y);
          wait |= d < 22 || (d < 50 && d < before);
        }
      if (look >= 5 && !risky[y][x]) break;
    }
    float to_x = wait ? bx : x + 0.5f, to_y = wait ? by : y + 0.5f;
    float corner_x, corner_y;
    if (machine_target(&corner_x, &corner_y, wait)) to_x = corner_x, to_y = corner_y;
    float tx = ((to_x - bx) * 6 - vx) * 0.012f, ty = ((to_y - by) * 6 - vy) * 0.012f;
    for (int g = 0; g < ghost_count; g++) {
      last_x[g] = ghost[g].px;
      last_y[g] = ghost[g].py;
    }
    result_t r = roll(fmaxf(-0.35f, fminf(0.35f, tx)), fmaxf(-0.35f, fminf(0.35f, ty)), 0.02f);
    assert(!is_wall((int)bx, (int)by));
    *time = t / 1000;
    if (r == WON) return lost;
    if (r == FELL || r == BROKEN) { lost++; ball_to_start(); }
  }
  return -1;
}

static void test_mazes(void) {
  int failed = 0, total_lost = 0;
  for (int level = 1; level <= 200; level++) {
    generate(level);
    if (level >= 7) assert(ghost_count >= 2 && machine_count == 2);
    explore();
    if (!dist[start_y][start_x]) { printf("level %d has no route\n", level); exit(1); }
    int time, lost = autoplay(&time);
    if (lost < 0) { failed++; printf("level %d: not finished, ball at %.0f,%.0f\n", level, bx, by); }
    else total_lost += lost;
    assert(lost >= 0 || level > 100);
    if (level <= 12) printf("level %d: %d ghosts, %d machines, %d holes, autoplay %d s, lost %d\n", level, ghost_count, machine_count, hole_count, time, lost);
  }
  printf("200 levels: autoplay finished %d, losing %.1f balls each\n", 200 - failed, total_lost / (200.0 - failed));
}

// Shaking wildly must never push the ball through a wall, a ring or an arm, or out of the maze.
static void test_shaking(void) {
  for (int level = 1; level <= 12; level++) {
    generate(level);
    hole_count = ghost_count = 0;
    ball_to_start();
    float tx = 0, ty = 0;
    int inside = 0;
    for (int i = 0; i < 60000; i++) {
      if (i % 25 == 0) { tx = (rnd(400) - 200) / 100.0f; ty = (rnd(400) - 200) / 100.0f; }
      if (i % 3000 == 0 && machine_count) { // visit the machines too
        bx = machine[i / 3000 % machine_count].x + 14;
        by = machine[i / 3000 % machine_count].y + 1;
        vx = vy = 0;
      }
      if (roll(tx, ty, i % 7 ? 0.02f : 0.05f) != ROLLING) ball_to_start();
      assert(bx >= X0 + 8 && bx <= X0 + COLS * CELL - 8 && by >= Y0 + 8 && by <= Y0 + ROWS * CELL - 8);
      assert(!is_wall((int)bx, (int)by));
      for (int m = 0; m < machine_count; m++) {
        float dx = bx - machine[m].x, dy = by - machine[m].y, d = sqrtf(dx * dx + dy * dy);
        if (machine[m].kind != RING) continue;
        inside += d < 20;
        if (fabsf(remainderf(atan2f(dy, dx) - machine[m].angle, 6.2831853f)) > RING_GAP + 0.05f) assert(fabsf(d - RING_R) > 5);
      }
    }
    if (machine_count == 2) assert(inside > 100);
  }
}

// However the badge was held while the maze appeared, lying flat must leave the ball alone.
static void test_flat_is_level(void) {
  flat_from = ms + LCD_W / 8 * 20;
  menu_at = flat_from + 3000;
  maze_run();
  menu_at = UINT32_MAX;
  assert(fabsf(bx - start_x) < 1 && fabsf(by - start_y) < 1);
}

// Touching an arrow while tilted must not change what counts as level; holding it for a second must.
static void test_relevel(void) {
  for (int hold = 0; hold < 2; hold++) {
    uint32_t start = ms + LCD_W / 8 * 20 + 300;
    flat_from = start + 1500;
    up_from = start;
    up_to = start + (hold ? 1200 : 200);
    menu_at = start + 1800;
    maze_run();
    menu_at = UINT32_MAX;
    printf("arrow %s while tilted: level is now %.2f g off flat\n", hold ? "held" : "tapped", zero_y);
    assert(hold ? zero_y > 0.5f : zero_y == 0);
  }
  up_from = up_to = 0;
}

static void test_battery(void) {
  static const struct { int mv, bars; bool charging; } cases[] = {{3400, 0, false}, {3600, 1, false}, {3750, 2, false}, {3850, 3, false}, {4150, 4, false}, {3900, 3, true}, {3400, 0, true}};
  for (int i = 0; i < 7; i++) {
    char path[32];
    fake_mv = cases[i].mv;
    fake_charging = cases[i].charging;
    battery_update();
    assert(battery_bars(battery_mv) == cases[i].bars && charging == cases[i].charging);
    menu_draw(0, 3000);
    lcd_flush();
    snprintf(path, sizeof path, "build/battery%d.ppm", i);
    save(path);
  }
  fake_mv = 3425; // noise is ignored, a failed reading is not
  battery_update();
  assert(battery_mv == 3400);
  fake_mv = 0;
  battery_update();
  assert(!battery_mv);
}

// --- MENU held between some times, and an arrow pressed at another ---
static uint32_t press[4], arrow_at;
static uint8_t hold_menu(void) {
  uint8_t before = held_now;
  held_now = (ms >= press[0] && ms < press[1]) || (ms >= press[2] && ms < press[3]) ? BTN_MENU : 0;
  if (ms == press[0] + 300) save("build/pause_filling.ppm");
  if (ms == press[1] + 100) save("build/paused.ppm");
  if (ms == press[1] - 40) save("build/pause_exit.ppm");
  return (held_now & ~before) | (ms == arrow_at ? BTN_UP : 0);
}

// Plays frames until play_frame() returns something. Returns it, and in *took how long that was on both clocks.
static uint8_t hold(int down, int again, int again_down, int arrow, int *took, int *played) {
  static uint16_t before[LCD_H][LCD_W];
  uint32_t start = ms, clock = play_ms();
  uint8_t got;
  press[0] = ms + 40;
  press[1] = press[0] + down;
  press[2] = ms + again;
  press[3] = press[2] + again_down;
  arrow_at = arrow ? ms + arrow : 0;
  memcpy(before, fb, sizeof fb);
  pilot = hold_menu;
  for (int i = 0; !(got = play_frame()) && i < 500 && !(arrow && ms >= arrow_at); i++) {}
  pilot = 0;
  held_now = 0;
  assert(!memcmp(before, fb, sizeof fb)); // the panel is gone
  *took = ms - start;
  *played = play_ms() - clock;
  return got;
}

static void test_pause(void) {
  int took, played;
  menu_draw(0, 3000);
  assert(hold(100, 0, 0, 0, &took, &played) == BTN_MENU && took <= 160 && played == 40); // a click
  assert(hold(400, 0, 0, 0, &took, &played) == BTN_MENU && took <= 460);                 // let go too early to pause
  assert(hold(3000, 0, 0, 0, &took, &played) == BTN_EXIT && took == 1040 && played == 40);
  assert(hold(700, 0, 0, 9000, &took, &played) == 0 && took == 9000 && played == 40);   // paused until the arrow
  assert(hold(700, 5000, 200, 9000, &took, &played) == 0 && took == 9000);              // a click does not end the pause
  assert(hold(700, 5000, 3000, 0, &took, &played) == BTN_EXIT && took <= 5000 + 540);   // paused, then left
}

static void test_scenes(void) {
  for (int t = 0; t < 5000; t += 20) {
    splash_draw(t);
    lcd_flush();
    if (t == 900) save("build/splash1.ppm");
    if (t == 3000) save("build/splash2.ppm");
  }
  for (int i = 0; i < GAME_COUNT; i++) {
    char path[32];
    menu_draw(i, 3000);
    lcd_flush();
    snprintf(path, sizeof path, "build/menu%d.ppm", i);
    save(path);
  }
  for (int level = 1; level <= 8; level++) {
    char path[32];
    generate(level);
    ball_to_start();
    hud(level, 2, "0:42");
    draw_floor(0, LCD_W);
    for (int i = 0; i < 150; i++) move_world(0.02f);
    draw_scene(300, bx, by, BALL_R);
    lcd_flush();
    snprintf(path, sizeof path, "build/maze%d.ppm", level);
    save(path);
  }
  bx = 160, by = 120;
  break_animation();
  fell_into = 0;
  fall_animation();
  draw_scene(300, start_x, start_y, BALL_R); // everything the animations covered must be restored
  static uint16_t once[LCD_H][LCD_W];
  memcpy(once, fb, sizeof fb);
  lcd_restore(0, 16, LCD_W, LCD_H - 16);
  draw_scene(300, start_x, start_y, BALL_R);
  assert(!memcmp(once, fb, sizeof fb));
  pressed_now = BTN_RIGHT;
  assert(level_won(9, 2, 83, true));
  save("build/won.ppm");
  pressed_now = BTN_MENU;
  assert(!level_won(9, 2, 83, true));
  held_now = BTN_MENU;
  maze_run(); // holding MENU leaves the game
  held_now = 0;
  reached = 9;
  assert(choose_level() == 0);
  save("build/maze_choice.ppm");
  pressed_now = BTN_LEFT;
  assert(choose_level() == 1 && reached == 9); // the old level is still there
  pressed_now = BTN_RIGHT;
  assert(choose_level() == 9);
  pressed_now = BTN_MENU;
  reached = 0;
  pressed_now = 0;
  held_now = BTN_MENU;
  selftest_run(); // holding MENU leaves the self test
  held_now = 0;
  for (int i = 0; i < 2000; i++) { // restoring copies exactly the pixels asked for
    static uint16_t want[LCD_H][LCD_W];
    int x = rnd(400) - 40, y = rnd(300) - 30, w = rnd(60) - 5, h = rnd(20);
    for (int p = 0; p < LCD_W * LCD_H; p++) (&bg[0][0])[p] = ~(want[p / LCD_W][p % LCD_W] = (&fb[0][0])[p]);
    for (int r = y; r < y + h; r++)
      for (int c = x; c < x + w; c++)
        if (r >= 0 && r < LCD_H && c >= 0 && c < LCD_W) want[r][c] = bg[r][c];
    lcd_restore(x, y, w, h);
    assert(!memcmp(want, fb, sizeof fb));
  }
  lcd_flush();
  assert(!memcmp(panel, fb, sizeof fb)); // tile updates must add up to the full picture
}

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0); // keep the output if an assert fails
  assert(gravity_ok((int[]){0, 0, 1000}));
  assert(gravity_ok((int[]){-580, 580, -580}));
  assert(!gravity_ok((int[]){0, 0, 0}));
  assert(!gravity_ok((int[]){1999, 1999, 1999}));

  lcd_init();
  ui_init();
  ui_leds("all GREEN");
  ui_imu(&(imu_view_t){.id = 0xFF, .mode = 3});
  ui_buttons(0, 0);
  lcd_flush();
  save("build/screen_fail.ppm");

  ui_leds("only #14");
  ui_imu(&(imu_view_t){.id = IMU_ID, .pass = true, .acc = {-1998, 12, 1001}, .gyr = {-573, 573, 0}});
  ui_buttons(1 << 4, 0x1F);
  lcd_flush();
  save("build/screen_pass.ppm");

  // The frame must survive every redraw.
  for (int i = 0; i < LCD_W; i++) assert(panel[0][i] == 0xFFFF && panel[LCD_H - 1][i] == 0xFFFF);
  for (int i = 0; i < LCD_H; i++) assert(panel[i][0] == 0xFFFF && panel[i][LCD_W - 1] == 0xFFFF);
  assert(panel[200][5 + 4 * 62] == RGB(255, 255, 0)); // RIGHT held
  assert(panel[200][5] == RGB(0, 255, 0));            // MENU seen, released
  test_flat_is_level();
  test_relevel();
  test_battery();
  test_pause();
  test_scenes();
  test_bunny();
  test_blackjack();
  test_moon();
  test_room();
  test_shaking();
  test_mazes();
  puts("all tests OK");
}
