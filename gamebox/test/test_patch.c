// Checks Patch Night's table against the acceptance tests of its design (PATCH_NIGHT.md), its rules and its screens.
#include "../patch.c"
#include <assert.h>
#include <sys/wait.h>
#include <unistd.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, pixels_sent;
extern uint8_t held_now;
extern uint8_t (*pilot)(void);

static sim_t lab;

// ---- The table ----

static void test_meter(void) { // how much of the launch meter leads into each lane
  int lane_at[101], best[3] = {0};
  for (int m = 0; m <= 100; m++) {
    sim_reset(&lab, false);
    ball_t *b = &lab.ball[sim_serve(&lab, false)];
    sim_launch(b, m / 100.0f);
    lane_at[m] = -1;
    for (int i = 0; i < 3 * STEPS && lane_at[m] < 0 && !(i > STEPS && b->y > 60); i++) {
      lab.events = 0;
      sim_step(&lab);
      for (int e = 0; e < lab.events; e++) {
        if (lab.event[e].what == LANE) lane_at[m] = lab.event[e].which;
        if (lab.event[e].what == BUMPER) i = 3 * STEPS;
      }
    }
  }
  for (int m = 0, from = 0; m <= 100; m++) {
    if (lane_at[m] != lane_at[from]) from = m;
    int lane = lane_at[m];
    if (lane >= 0 && m - from + 1 > best[lane]) best[lane] = m - from + 1;
  }
  printf("patch night: widest meter windows C %d%%, I %d%%, A %d%%\n", best[0], best[1], best[2]);
  for (int i = 0; i < 3; i++) assert(best[i] >= 7);
}

static void test_reach(void) { // what flip timing alone can hit with a ball rolling down an inlane
  for (int f = 0; f < 2; f++) {
    int hits[6] = {0}; // the five shots, then the terminal or the patch targets
    for (int t = 100; t < 800; t++) {
      bool done = false;
      sim_reset(&lab, false);
      lab.ball[0] = (ball_t){.x = f ? TWIN(83) : 83, .y = 174, .vy = 60, .state = LIVE};
      for (int i = 0; i < 4 * STEPS && !done; i++) {
        lab.up[f] = i >= t && i < t + 100;
        lab.events = 0;
        sim_step(&lab);
        for (int e = 0; e < lab.events && !done; e++) {
          int what = lab.event[e].what, which = lab.event[e].which;
          if (what == SPIN) continue;
          done = true;
          if (what == ORBIT) hits[which ? BACKBONE : VPN]++;
          if (what == RAMP) hits[which ? DOWNLINK : UPLINK]++;
          if (what == CORE) hits[CORE_SHOT]++;
          if (what == (f ? PATCH : SCOOP)) hits[5]++;
        }
      }
    }
    printf("patch night: %s flipper, ms of timing per shot: VPN %d, Uplink %d, Core %d, Downlink %d, Backbone %d, %s %d\n", f ? "right" : "left",
           hits[0] * 1000 / STEPS, hits[1] * 1000 / STEPS, hits[2] * 1000 / STEPS, hits[3] * 1000 / STEPS, hits[4] * 1000 / STEPS, f ? "patches" : "terminal", hits[5] * 1000 / STEPS);
    assert(hits[CORE_SHOT] && hits[f ? UPLINK : DOWNLINK] && hits[f ? VPN : BACKBONE] && hits[5]);
  }
}

static void inside(const ball_t *b) {
  if (b->state != LIVE) return;
  float dx = b->x < 124 ? 124 - b->x : b->x > 199 ? b->x - 199 : 0;
  assert(b->x > LEFT_X + 2 && b->x < RIGHT_X - 2 && b->y > 6 && b->y < 247 && (b->y > 64 || hypotf(dx, 64 - b->y) < 58.5f));
}

static void test_balls(bool wild) { // wild: thrown about at top speed
  int drains[3] = {0};
  float stillest = 0;
  for (int n = 0; n < 1000; n++) {
    sim_reset(&lab, false);
    ball_t *b = &lab.ball[sim_serve(&lab, false)];
    sim_launch(b, rnd(101) / 100.0f);
    for (int i = 0; b->state != OFF; i++) {
      assert(i < 600 * STEPS);
      if (i % 8 == 0) lab.up[0] = sim_pilot(&lab) & BTN_UP, lab.up[1] = sim_pilot(&lab) & BTN_RIGHT;
      if (wild && i % 100 == 50 && i < 10 * STEPS && b->state == LIVE) {
        float a = rnd(628) / 100.0f;
        b->vx = TOP_SPEED * cosf(a), b->vy = TOP_SPEED * sinf(a);
      }
      lab.events = 0;
      sim_step(&lab);
      if (b->state == WAITING) sim_launch(b, 0.5f);
      inside(b);
      stillest = fmaxf(stillest, b->still);
      if (lab.patches == 7) lab.patches = 0;
      for (int e = 0; e < lab.events; e++) {
        assert(lab.event[e].what != UNSTUCK);
        if (lab.event[e].what == DRAIN) drains[lab.event[e].which]++;
      }
    }
  }
  printf("patch night: 1000 balls%s, drains: %d centre, %d left, %d right; longest rest %.1f s\n", wild ? " at top speed" : "", drains[0], drains[1], drains[2], stillest);
  assert(stillest < STILL_LOST);
  if (!wild) assert(drains[1] + drains[2] <= 500);
}

// ---- The rules ----

static game_t g;
static input_t still;

static void tick(int times) { for (int i = 0; i < times; i++) game_tick(&g, &still, 20); }

// A real ball placed right before a part. Shots: 0 to 4, then 5 the terminal, 6 to 8 the patch targets, 9 a server.
static void hit(int part) {
  static const struct { float x, y, vx, vy; } from[] = {{71, 110, 0, -420}, {108, 118, 0, -400}, {154, 134, 0, -300}, {200, 118, 0, -400}, {237, 106, 0, -420},
    {233, 138, 200, -10}, {76, 126, -200, 0}, {76, 135, -200, 0}, {76, 144, -200, 0}, {134, 84, 0, -100}};
  while (g.freeze > 0 || g.sandbox_wait > 0) tick(1);
  ball_t *b = &g.sim.ball[2];
  *b = (ball_t){.x = from[part].x, .y = from[part].y, .vx = from[part].vx, .vy = from[part].vy, .state = LIVE, .low = true};
  g.played = true;
  g.save_ms = SAVE_TIME;
  for (int i = 0; i < 200; i++) {
    tick(1);
    for (int e = 0; e < g.sim.events; e++) {
      int what = g.sim.event[e].what, which = g.sim.event[e].which;
      if ((part < 5 && ((what == ORBIT && part == (which ? BACKBONE : VPN)) || (what == RAMP && part == (which ? DOWNLINK : UPLINK)) || (what == CORE && part == CORE_SHOT))) ||
          (what == CORE_IN && part == CORE_SHOT) || (what == SCOOP && part == 5) || (what == PATCH && which == part - 6) || (what == BUMPER && part == 9)) return;
    }
  }
  printf("part %d was not hit\n", part);
  abort();
}

static void restart(void) {
  game_start(&g);
  tick(1);
}

static void light_terminal(void) {
  for (int i = 6; i < 9; i++) hit(i);
}

static void open_incident(int want) {
  light_terminal();
  assert(g.terminal);
  hit(5);
  if (g.mode == CHOOSING) {
    if (g.offer[0] != want && g.offer[1] != want) g.offer[0] = want;
    tick(20);
    assert(g.mode == CHOOSING);
    memset(still.held, g.offer[0] == want ? BTN_UP : BTN_RIGHT, sizeof still.held);
    tick(1);
    memset(still.held, 0, sizeof still.held);
  }
  assert(g.mode == PLAYING && g.incident == want && !g.terminal);
}

static void finish_incident(int want) {
  open_incident(want);
  int before = g.score;
  for (int i = 0; i < 100 && g.incident == want; i++) hit(want == BOTNET ? i % 2 ? 9 : UPLINK : want == EXFILTRATION ? i % 2 ? VPN : BACKBONE : g.mark);
  assert(g.incident == -1 && g.closed >> want & 1 && g.score >= before + P_INCIDENT);
}

static void storm(void) {
  while (!g.sim.core_open) hit(CORE_SHOT);
  hit(CORE_SHOT);
  assert(g.storm && g.lock_need == LOCK_LATER);
  tick(200);
  assert(sim_balls(&g.sim) == 3);
  for (int i = 0; i < SHOTS; i++) hit(i);
  assert(g.super_lit);
  int before = g.score;
  hit(CORE_SHOT);
  assert(!g.super_lit && g.score >= before + P_SUPER && g.lit);
}

static void end_storm(void) {
  g.save_ms = -SAVE_GRACE;
  g.serve = 0;
  g.sim.ball[0].state = g.sim.ball[1].state = OFF;
  g.sim.ball[1] = (ball_t){.x = 154, .y = 240, .vy = 100, .state = LIVE};
  g.sim.ball[2] = (ball_t){.x = 154, .y = 60, .vy = -50, .state = LIVE};
  tick(20);
  assert(!g.storm && g.storm_done && g.mode == PLAYING);
}

static void test_rules(void) {
  restart(); // combos: 7500 x (1 + 2 + 3 + 5)
  static const int worth[4] = {1, 2, 3, 5};
  for (int i = 0; i < 4; i++) {
    int before = g.score;
    hit(i % 2 ? DOWNLINK : UPLINK);
    assert(g.combo == i + 1 && g.score - before >= P_RAMP * worth[i]);
  }
  restart(); // a timed-out incident keeps half its progress
  open_incident(BOTNET);
  for (int i = 0; i < 10; i++) hit(9);
  int half = g.progress[BOTNET] / 2;
  g.left_ms = 1, g.bumper_ms = 0;
  g.sim.ball[2] = (ball_t){.x = 154, .y = 170, .vy = -50, .state = LIVE};
  tick(1);
  assert(g.incident == -1 && g.progress[BOTNET] == half && half >= 5);

  restart(); // the whole way to Zero Day
  finish_incident(PHISHING);
  finish_incident(BOTNET);
  assert(g.extra_lit);
  hit(5);
  assert(g.extra == 1 && !g.extra_lit);
  finish_incident(WORM);
  g.sim.ball[0].state = OFF;
  tick(TIP_TIME / 20 + 2);
  assert(g.mode == SANDBOX);
  g.sandbox.samples = 1 << 5;
  for (int i = 0; i < SANDBOX_TIME / 20 && g.mode == SANDBOX; i++) { // straight up into the last sample
    float x, y;
    sample_at(&g.sandbox, 5, &x, &y);
    g.sandbox.ball[0] = (ball_t){.x = x, .y = y + 16, .vy = -300, .state = LIVE};
    tick(1);
  }
  assert(g.mode == PLAYING && g.score >= P_SANDBOX + 3 * P_INCIDENT);
  storm();
  end_storm();
  finish_incident(EXFILTRATION);
  assert(g.zero_lit);
  hit(5);
  assert(g.zero);
  tick(250);
  for (int i = 0; i < 2 * SHOTS; i++) hit(i % SHOTS);
  assert(!g.zero && g.zero_won == 1 && !g.closed && incident_time(&g) == INCIDENT_TIME - INCIDENT_LESS);

  restart(); // three balls, then the end; the first drain within the save time comes back
  for (int ball = 1; ball <= BALLS; ball++) {
    assert(g.number == ball && g.sim.ball[2].state == WAITING);
    g.played = true, g.majors = 1;
    g.save_ms = ball == 1 ? 5000 : -SAVE_GRACE;
    g.sim.ball[2] = (ball_t){.x = 154, .y = 244, .vy = 100, .state = LIVE};
    tick(2);
    if (ball == 1) {
      assert(g.mode == PLAYING);
      tick(30);
      assert(sim_balls(&g.sim) == 1);
      g.save_ms = -SAVE_GRACE, g.serve = 0;
      g.sim.ball[2] = (ball_t){.x = 154, .y = 244, .vy = 100, .state = LIVE};
      tick(2);
    }
    assert(g.mode == BONUS && g.bonus == P_BONUS);
    tick(BONUS_TIME / 20 + 1);
  }
  assert(g.mode == OVER);
  assert(rank_of(0) == 0 && rank_of(249999) == 0 && rank_of(250000) == 1 && rank_of(999999999) == 5);
}

// A press of any length shifts the lanes once and reaches the flipper in the same tick, at its own millisecond.
static void test_buttons(void) {
  restart();
  g.letters = 1;
  still.held[15] = still.held[16] = BTN_RIGHT;
  float before = g.sim.angle[1];
  game_tick(&g, &still, 17);
  assert(g.letters == 2 && g.sim.angle[1] > before && g.sim.turn[1] > 0);
  memset(still.held, 0, sizeof still.held);
  tick(1);
  assert(g.letters == 2);
}

static void test_nudge(void) {
  restart();
  still.has_tilt = still.lean = true;
  still.sensitivity = 1;
  tick(50);
  g.played = true;
  for (int i = 0; i < 300; i++) { // ordinary flipping shakes the badge by up to 0.5 g
    memset(still.held, i % 10 < 4 ? BTN_UP | BTN_RIGHT : 0, sizeof still.held);
    still.right = i % 10 == 1 || i % 10 == 5 ? 0.5f : 0;
    g.sim.ball[2] = (ball_t){.x = 154, .y = 150, .state = LIVE};
    tick(1);
    assert(g.tilt == 0);
  }
  memset(still.held, 0, sizeof still.held);
  still.right = 0;
  tick(50);
  still.right = 0.8f; // a shove to the right
  g.sim.ball[2] = (ball_t){.x = 154, .y = 150, .state = LIVE};
  tick(1);
  assert(g.sim.ball[2].vx >= NUDGE_MIN && g.tilt > TILT_MIN);
  still.right = 0;
  tick(100);
  still.right = 0.2f; // a lean bends the path the same way, within its limit
  tick(50);
  assert(g.sim.lean > 20 && g.sim.lean <= LEAN_MAX);
  for (int i = 0; i < 400 && g.mode != PANIC; i++) {
    still.right = i / 15 % 2 ? 1 : -1;
    g.sim.ball[2] = (ball_t){.x = 154, .y = 150, .state = LIVE};
    tick(1);
  }
  assert(g.mode == PANIC && g.alerts == ALERTS);
  still = (input_t){0};
  int score = g.score;
  tick(400);
  assert(g.mode == PLAYING && g.number == 2 && g.score < score + 20000); // no bonus
}

static void test_games(void) { // whole games by the automatic player
  double seconds = 0, balls = 0, storms = 0;
  for (int n = 0; n < 200; n++) {
    bool was = false;
    restart();
    for (int i = 0; g.mode != OVER; i++) {
      assert(i < 50 * 3600);
      uint8_t held = sim_pilot(g.mode == SANDBOX ? &g.sandbox : &g.sim);
      if (!g.played && g.meter < 0.3f + rnd(40) / 100.0f) held |= BTN_DOWN;
      memset(still.held, held, sizeof still.held);
      play_t mode = g.mode;
      tick(1);
      assert(g.sim.events < MAX_EVENTS);
      if (mode != BONUS && g.mode == BONUS) seconds += g.ball_ms / 1000.0, balls++;
      storms += g.storm && !was;
      was = g.storm;
    }
  }
  memset(still.held, 0, sizeof still.held);
  printf("patch night: 200 automatic games, %.1f s per ball, %.2f Packet Storms per game\n", seconds / balls, storms / 200);
  assert(seconds / balls >= 25);
}

// ---- The screens ----

static void shot(const char *name) {
  char path[48];
  snprintf(path, sizeof path, "build/patch_%s.ppm", name);
  lcd_flush();
  save(path);
}

static void scene(const char *name) { // one more moment of world.game, drawn
  for (int i = 0; i < 8; i++) { game_tick(&g, &still, 20); world.game = g; draw_game(&world.game, 20); }
  shot(name);
}

static void test_pictures(void) {
  restart();
  world.game = g;
  table_update(&world.game, true);
  g.charging = true;
  memset(still.held, BTN_DOWN, sizeof still.held);
  tick(20);
  scene("launch");
  restart(), g.score = 1, scene("hold");
  memset(still.held, 0, sizeof still.held);
  restart(), hit(9), scene("servers");
  restart(), hit(UPLINK), hit(DOWNLINK), hit(UPLINK);
  g.sim.ball[1] = (ball_t){.x = 112, .y = 125, .vx = -20, .vy = -330, .state = LIVE};
  tick(8), scene("combo");
  for (int i = 0; i < INCIDENTS; i++) {
    restart();
    open_incident(i);
    g.sim.ball[2] = (ball_t){.x = 140, .y = 150, .vx = 30, .vy = -120, .state = LIVE};
    for (int k = 0; k < 60; k++) { world.game = g; draw_game(&world.game, 20); }
    scene((const char *[]){"phishing", "botnet", "worm", "leak"}[i]);
  }
  restart(), light_terminal(), hit(5), scene("choice");
  assert(g.mode == CHOOSING);
  restart(), finish_incident(WORM), scene("secured");
  restart(), hit(CORE_SHOT), hit(CORE_SHOT), scene("damaged"), hit(CORE_SHOT), tick(20), scene("cracked");
  restart(), finish_incident(PHISHING), storm(), scene("storm");
  restart(), g.mode = SANDBOX, g.mode_ms = 17000, sim_reset(&g.sandbox, true), g.sandbox.samples = 0xB7D, tick(30), scene("sandbox");
  restart(), g.closed = 15, g.storm_done = g.zero_lit = true, hit(5), tick(200), scene("zero");
  restart(), g.mode = PANIC, g.mode_ms = 1500, scene("panic");
  restart(), g.played = true, g.majors = 7, g.uptime = 3, g.mode = BONUS, g.mode_ms = 1000, g.bonus = 21000, scene("bonus");
  // Parts redrawn one by one must add up to the picture drawn at once.
  static uint16_t pieces[LCD_H][TW];
  restart();
  world.game = g;
  table_update(&world.game, true);
  for (int i = 0; i < 400; i++) {
    g.played = i % 3, g.terminal = i % 5 == 0, g.kickback = i % 7 < 4, g.closed = rnd(16), g.letters = rnd(8), g.lock_hits = rnd(4), g.honey = rnd(2);
    g.combo_shot = rnd(SHOTS + 1) - 1, g.sim.patches = rnd(8), g.sim.spin = rnd(8) / 4.0f, g.save_ms = rnd(9000), g.sim.core_open = rnd(2);
    world.clock += 90;
    for (int k = 0; k < 3; k++) world.rack_ms[k] = rnd(2);
    table_update(&g, false);
  }
  for (int i = 0; i < PARTS; i++) table_update(&g, false); // it draws only some parts at a time
  memcpy(pieces, world.table, sizeof pieces);
  table_draw(TX, 0, TX + TW, LCD_H);
  for (int i = 0; i < LCD_H * TW; i++)
    if ((&pieces[0][0])[i] != (&world.table[0][0])[i]) { printf("picture differs at %d,%d\n", TX + i % TW, i / TW); save("build/patch_diff.ppm"); abort(); }
}

// ---- The whole game through patch_run() ----

static int script_at;
static uint32_t script_ms;
static uint8_t script(void) { // {until ms, buttons, picture}
  static const struct { int until; uint8_t held; const char *picture; } steps[] = {
    {1000, 0, 0}, {2000, 0, "boot"}, {6000, 0, "title"}, {8000, 0, 0}, {10500, 0, "best"},
    {10600, BTN_MENU, 0}, {10800, 0, "settings"}, {10820, BTN_DOWN, 0}, {10840, 0, 0}, {10860, BTN_RIGHT, 0}, {10900, 0, 0}, // nudges: high
    {10920, BTN_DOWN, 0}, {10940, 0, 0}, {10960, BTN_DOWN, 0}, {10980, 0, 0}, {11000, BTN_DOWN, 0}, {11020, 0, 0}, {11040, BTN_DOWN, 0}, {11060, 0, 0},
    {11080, BTN_RIGHT, 0}, {11200, 0, "workbench"}, {11220, BTN_MENU, 0}, {11240, 0, 0}, {11260, BTN_MENU, 0}, {11400, 0, 0},
    {11500, BTN_RIGHT, 0}, {11700, 0, 0}, {12300, BTN_DOWN, 0}, {13000, 0, "play"}, {13400, BTN_MENU, 0}, {13600, 0, "pause"},
    {13700, BTN_RIGHT, 0}, {15000, 0, "resume"}, {17500, 0, 0},
  };
  const int count = sizeof steps / sizeof *steps;
  uint8_t before = held_now;
  int t = ms - script_ms;
  if (script_at < count && t >= steps[script_at].until) {
    if (steps[script_at].picture) { char path[48]; snprintf(path, sizeof path, "build/patch_%s.ppm", steps[script_at].picture); save(path); }
    script_at++;
  }
  if (script_at < count) held_now = steps[script_at].held;
  else if (script_at == count) { // end the shift with a good score, then enter a handle
    world.game.score = 8912400, world.game.best_combo = 4, world.game.closed_total = 4, world.game.zero_won = 1, world.game.mode = OVER;
    script_at++, script_ms = ms, held_now = 0;
  } else {
    static const uint8_t keys[] = {BTN_DOWN, BTN_RIGHT, BTN_UP, BTN_RIGHT, BTN_DOWN, BTN_RIGHT, 0, BTN_MENU, BTN_LEFT}; // ZBZ; title, exit
    int k = t / 200;
    held_now = k < (int)sizeof keys && t % 200 >= 100 && t % 200 < 160 ? keys[k] : 0;
    if (k == 5 && t % 200 == 40) save("build/patch_handle.ppm");
    if (k == 6 && t % 200 == 100) save("build/patch_report.ppm");
    assert(t < 20000);
  }
  return held_now & ~before;
}

static void test_run(void) {
  held_now = 0;
  script_at = 0, script_ms = ms;
  pilot = script;
  patch_run();
  pilot = 0;
  held_now = 0;
  char h[4];
  assert(save_load(SAVE_PATCH_TOP) == 8912400 && !strcmp(handle_text(h, save_load(SAVE_PATCH_TOP + 1)), "ZBZ"));
  set.sensitivity = 0;
  settings_load();
  assert(set.sensitivity == 2 && set.leds == 1 && !set.no_lean);
  best_add(100, 1), best_add(9000000, 2), best_add(50, 3);
  best_t best[5];
  best_load(best);
  assert(best[0].score == 9000000 && best[1].score == 8912400 && best[2].score == 100 && best[3].score == 50 && best[3].handle == 3 && !best[4].score);
}

static void test_traffic(void) { // how much of the screen a game sends
  restart();
  world.game = g;
  table_update(&world.game, true);
  draw_game(&world.game, 20), lcd_flush();
  uint32_t before = pixels_sent, most = 0;
  int frames = 3000;
  for (int i = 0; i < frames; i++) {
    uint32_t at = pixels_sent;
    uint8_t held = sim_pilot(&g.sim);
    if (!g.played && g.meter < 0.5f) held |= BTN_DOWN;
    memset(still.held, held, sizeof still.held);
    if (g.mode == OVER) restart();
    tick(1);
    world.game = g;
    draw_game(&world.game, 20), lcd_flush();
    if (pixels_sent - at > most) most = pixels_sent - at;
  }
  memset(still.held, 0, sizeof still.held);
  printf("patch night: sends %.0f%% of the screen per frame, %.0f%% at most\n", (pixels_sent - before) / 768.0 / frames, most / 768.0);
}

static void calm_balls(void) { test_balls(false); }
static void wild_balls(void) { test_balls(true); }

void test_patch(void) {
  memset(bg, 0, sizeof bg);
  rng = 2027;
  void (*const slow[])(void) = {test_meter, test_reach, calm_balls, wild_balls, test_games}; // side by side
  for (int i = 0; i < 5; i++)
    if (!fork()) { slow[i](); _exit(0); }
  for (int i = 0, status; i < 5; i++) { wait(&status); assert(status == 0); }
  test_rules();
  test_buttons();
  test_nudge();
  test_pictures();
  test_traffic();
  test_run();
}
