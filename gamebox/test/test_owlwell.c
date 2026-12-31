// Checks Owlwell's rules and level file, then lets an automatic player with human-like aim win every level.
#include "../owlwell.c"
#include <assert.h>
#include <time.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, pixels_sent;
extern uint8_t held_now, pressed_now;
extern uint8_t (*pilot)(void);

static void steps(int count) { while (count--) step(); }

// An empty level 1 without surprises. Seeds come from lay().
static void prepare(void) {
  load_level(1);
  g.endless = false, g.number = 1, g.lives = 3;
  start_level();
  chains[0].count = 0;
  g.full = true; // no new seeds
  g.mark_in = g.coin_in = 1e6f;
}

// Letters are colours, the first is the front one; a dot is a gap of 30 px, a dash of 90.
static void lay(int k, float front, const char *s) {
  chain_t *c = &chains[k];
  *c = (chain_t){0};
  for (; *s; s++) {
    if (*s == '.' || *s == '-') { front -= *s == '.' ? 30 : 90; continue; }
    c->seed[c->count++] = (seed_t){.d = front, .width = SEED, .colour = *s - 'a', .linked = s[1] >= 'a'};
    front -= SEED;
  }
  place_seeds();
}

static const char *chain_text(int k) {
  static char s[MAX_SEEDS * 2];
  int n = 0;
  for (int i = 0; i < chains[k].count; i++) {
    s[n++] = 'a' + chains[k].seed[i].colour;
    if (i + 1 < chains[k].count && !chains[k].seed[i].linked) s[n++] = '.';
  }
  s[n] = 0;
  return s;
}

static void expect(const char *want) {
  if (strcmp(chain_text(0), want)) printf("owlwell: expected %s, got %s\n", want, chain_text(0)), abort();
}

// Lands a shot a bit before or behind the middle of a seed.
static void land(int i, int side, int colour) {
  float x, y;
  place(&track[0], chains[0].seed[i].d + side * 5, &x, &y);
  assert(insert(0, i, x, y, colour));
}

static void check_spacing(void) {
  const chain_t *c = &chains[0];
  for (int i = 0; i + 1 < c->count; i++) {
    float gap = c->seed[i].d - c->seed[i + 1].d;
    assert(c->seed[i].linked ? fabsf(gap - gap_of(&c->seed[i])) < 0.01f : gap > gap_of(&c->seed[i]) - 0.01f);
  }
}

static void test_insertion(void) {
  static const struct { int at, side; const char *want; } cases[] = {
    {0, 1, "eabcd.abcd"}, {0, -1, "aebcd.abcd"}, {1, 1, "aebcd.abcd"}, {3, -1, "abcde.abcd"}, {4, 1, "abcd.eabcd"}, {7, -1, "abcd.abcde"}};
  for (int n = 0; n < 6; n++) {
    prepare();
    lay(0, 400, "abcd.abcd");
    land(cases[n].at, cases[n].side, 4);
    float before[MAX_SEEDS];
    int fresh = 0;
    for (int i = 0; i < chains[0].count; i++) before[i] = chains[0].seed[i].d, fresh = chains[0].seed[i].fresh ? i : fresh;
    float fixed = chains[0].seed[cases[n].at == 3 ? 3 : 0].d;
    for (int s = 1; s <= 10; s++) { // the neighbours slide, nothing jumps
      steps(1);
      for (int i = 0; i < chains[0].count; i++) {
        assert(fabsf(chains[0].seed[i].d - before[i]) < 2 * SEED * STEP / SLIDE_TIME);
        before[i] = chains[0].seed[i].d;
      }
      check_spacing();
      assert((s < 10) == (chains[0].seed[fresh].width < SEED - 0.01f));
    }
    if (cases[n].at == 3) assert(fabsf(chains[0].seed[3].d - fixed) < 0.01f); // at the end of a segment it slides into the gap
    if (n != 4 && n != 5) steps(100);
    expect(cases[n].want);
    assert(g.score == 0);
  }
}

static void test_bursts(void) {
  prepare(); // the middle segment vanishes, the front stays where it is and the rear rolls on
  lay(0, 500, "ab.cc.de");
  land(2, -1, 2);
  steps(12);
  expect("ab.de");
  assert(g.score == 30);
  float front = chains[0].seed[0].d, rear = chains[0].seed[3].d;
  steps(50);
  assert(chains[0].seed[0].d == front && chains[0].seed[3].d > rear + 4);

  prepare(); // everything goes
  lay(0, 500, "bb");
  land(0, 1, 1);
  steps(12);
  assert(!chains[0].count && g.fate == WON);

  prepare(); // two are not enough, and a gap keeps a group apart
  lay(0, 500, "ab.b");
  chains[0].seed[1].d -= 1;
  land(0, 1, 0);
  steps(9);
  assert(g.score == 0);

  prepare(); // the concept's shot: nine seeds, 30 + 130 + 230 points
  lay(0, 600, "ecaabbacce");
  land(4, -1, 1);
  steps(300);
  expect("ee");
  assert(g.score == 390 && g.best_step == 2 && g.seed_points == 90 && g.combo_points == 300);

  prepare(); // the pull works only between equal colours
  lay(0, 600, "ab.cd");
  float still = chains[0].seed[0].d;
  steps(100);
  assert(chains[0].seed[0].d == still);

  prepare(); // a meeting of only two joins them
  lay(0, 600, "eb.bd");
  steps(100);
  expect("ebbd");
  assert(g.score == 0);
}

static void test_two_gaps(void) {
  int together = 0;
  for (int i = 0; i < 40; i++) { // however wide the front gap is, both close; if it is narrow, in the same step
    prepare();
    lay(0, 700, "eaa.acbb.bd");
    for (int n = 0; n < 3; n++) chains[0].seed[n].d -= 29.9f - i * i * 0.02f;
    for (int t = 0, before = 0; t < 300; t++, before = g.score) {
      step();
      assert(g.score == 0 || g.score == 130 || g.score == 260);
      together += before == 0 && g.score == 260;
    }
    assert(g.score == 260 && g.best_step == 1);
    expect("e.c.d");
  }
  assert(together > 0);

  load_level(6); // one gap on each of two tracks
  start_level();
  g.full = true;
  lay(0, 500, "caa.ad");
  lay(1, 500, "dbb.bc");
  int before = 0;
  while (!g.score) before = g.score, step();
  assert(before == 0 && g.score == 260 && chains[0].count == 2 && chains[1].count == 2);

  prepare(); // both sides of a single seed at once: one group of three, one combo
  lay(0, 700, "ea.a.ad");
  chains[0].seed[1].pull = 0;
  steps(200);
  expect("e.d");
  assert(g.score == 130);
}

static void test_ends(void) {
  for (int same = 0; same < 2; same++) { // the front reaches the well in the step in which the last group bursts
    prepare();
    lay(0, track[0].length + 1, "ab");
    chains[0].seed[0].colour = 1;
    land(1, -1, same ? 1 : 0);
    chains[0].seed[2].width = SEED - 0.01f;
    step();
    assert(g.fate == (same ? WON : LOST));
  }
  prepare(); // cleared, but the bar is not full: more seeds come
  lay(0, 500, "bb");
  g.full = false;
  land(0, 1, 1);
  steps(20);
  assert(g.fate == PLAYING && chains[0].count > 0);
}

static void test_shots(void) {
  for (int focus = 0; focus < 2; focus++)
    for (int a = 0; a < 360; a++) { // a closed ring of seeds: nothing gets through, however fast
      prepare();
      for (int i = 0; i < 70; i++) chains[0].seed[i] = (seed_t){.d = 1060 - i * SEED, .width = SEED, .colour = i % 4, .linked = i < 69};
      chains[0].count = 70;
      place_seeds();
      g.angle = a;
      g.power[FOCUS] = focus * 100;
      assert(fire());
      int count = 0;
      for (int i = 0; i < 60 && g.shot[0].on; i++) step(), count = chains[0].count;
      assert(!g.shot[0].on && (count == 71 || g.score));
    }
  prepare(); // off the screen: the streak is over
  g.streak = 4;
  g.full = false;
  g.angle = 0;
  fire();
  steps(100);
  assert(!g.shot[0].on && g.streak == 0);

  prepare(); // the fifth burst in a row
  lay(0, 500, "bb.c");
  g.streak = 4;
  land(0, 1, 1);
  steps(12);
  assert(g.score == 30 + STREAK_POINTS + 5 * STREAK_EACH);

  prepare(); // narrow gaps pay more
  int worth[3];
  for (int i = 0; i < 3; i++) {
    lay(0, 500, "a.b");
    chains[0].seed[1].d = 500 - SEED - (float[]){14, 50, 120}[i];
    const spot_t *p = &track[0].spot[500 - 14];
    worth[i] = gap_points(p->x / 16.0f, p->y / 16.0f);
  }
  assert(worth[0] == GAP_MAX && worth[1] < worth[0] && worth[1] > worth[2] && worth[2] == GAP_MIN);

  prepare(); // a coin in the line of fire; the shot flies on and costs no streak
  lay(0, 900, "abc");
  g.streak = 2;
  g.coin = 5, g.coin_x = level.owl_x, g.coin_y = level.owl_y - 60;
  fire();
  steps(100);
  assert(g.score == COIN_POINTS && g.streak == 2);
}

static void test_powers(void) {
  float moved[4];
  for (int p = 0; p < 4; p++) {
    prepare();
    lay(0, 500, "abcdabcd");
    if (p) g.power[p] = 1.5f;
    moved[p] = -chains[0].seed[0].d;
    steps(100);
    moved[p] += chains[0].seed[0].d;
  }
  assert(fabsf(moved[0] - level.speed) < 0.1f && fabsf(moved[SLOW] - level.speed / 2) < 0.1f);
  assert(fabsf(moved[REWIND] + REWIND_SPEED) < 0.1f && moved[FOCUS] == moved[0]);

  prepare(); // a blast takes everything within 40 px, 10 points each, and sets off the powers it hits
  lay(0, 600, "abcdaebbecdabcda");
  chains[0].seed[6].power = BLAST;
  chains[0].seed[8].power = SLOW;
  chains[0].seed[6].marked = chains[0].seed[8].marked = 9;
  float x = chains[0].seed[6].x, y = chains[0].seed[6].y;
  int near = 0;
  for (int i = 0; i < 16; i++) near += hypotf(chains[0].seed[i].x - x, chains[0].seed[i].y - y) <= BLAST_RADIUS - 1;
  land(6, 1, 1);
  steps(12);
  assert(near >= 5 && 17 - chains[0].count >= near && g.score == (17 - chains[0].count) * SEED_POINTS && g.power[SLOW] > 5);

  prepare(); // the end zone is slower
  lay(0, 0.9f * track[0].length, "abc");
  assert(fabsf(chain_speed(0) - level.speed * END_SPEED) < 0.01f);
}

// ---- The level file ----

static void test_levels(void) {
  int goal = 0;
  for (int n = 1; n <= LEVELS; n++) {
    load_level(n);
    draw_background(); // fills the masks
    int chapter = (n - 1) / 6;
    float shortest = 999, bend = 999, lanes = 999, owl = 999;
    assert(*level.name && *level.chapter && text_width(level.name, LIGHT) < 90);
    assert(level.colours == (chapter > 1 ? 6 : 4 + chapter) && level.speed >= 12 && level.speed <= 25);
    assert(level.tracks == (n % 6 ? 1 : 2) && level.goal > goal && level.seconds >= 60 && level.seconds <= 200);
    int x[6], y[6];
    find_stars(chapter, x, y);
    assert(x[(n - 1) % 6] > 20 && x[(n - 1) % 6] < 205 && y[(n - 1) % 6] > 38 && y[(n - 1) % 6] < 195);
    goal = level.goal;
    for (int k = 0; k < level.tracks; k++) {
      track_t *t = &track[k];
      shortest = fminf(shortest, t->length);
      assert(t->length >= 900 && t->length <= 1400);
      assert(t->spot[0].x < 0 || t->spot[0].x > LCD_W * 16 || t->spot[0].y < (TOP - 7) * 16 || t->spot[0].y > LCD_H * 16); // comes from outside
      for (int i = 0; i <= t->length; i++) {
        float x = t->spot[i].x / 16.0f, y = t->spot[i].y / 16.0f;
        owl = fminf(owl, hypotf(x - level.owl_x, y - level.owl_y));
        if (i > 40) assert(x > 9 && x < LCD_W - 9 && y > TOP + 9 && y < LCD_H - 9);
        if (i) assert(fabsf(hypotf(x - t->spot[i - 1].x / 16.0f, y - t->spot[i - 1].y / 16.0f) - 1) < 0.15f);
        if (i > 8 && i < t->length - 8 && t->spot[i + 8].heading != t->spot[i - 8].heading)
          bend = fminf(bend, 16 * 128 / PI / abs((int8_t)(t->spot[i + 8].heading - t->spot[i - 8].heading)));
        if (!(t->spot[i].flags & UNDER))
          for (int o = k; o < level.tracks; o++)
            for (int j = o == k ? i + 60 : 0; j <= track[o].length; j++) lanes = fminf(lanes, hypotf(x - track[o].spot[j].x / 16.0f, y - track[o].spot[j].y / 16.0f));
      }
    }
    if (bend < 14 || owl < 37 || lanes < 16) printf("owlwell level %d: bend %.0f, owl %.0f, lanes %.1f\n", n, bend, owl, lanes);
    assert(bend >= 14 && owl >= 37 && lanes >= 16);
    assert(level.goal != 1000 || n == 1);
    assert(n < LEVELS || level.goal == 4000);
    for (int i = 0; i < level.tunnels; i++) assert(level.tunnel[i].to - level.tunnel[i].from <= 90 && level.tunnel[i].to < 0.85f * track[level.tunnel[i].track].length);
  }
}

// ---- The automatic player ----

static float gauss(void) { return chance() + chance() + chance() - 1.5f; }

// How good it is to land a colour on the seed that a shot in this direction touches; the best is a long group.
static float worth(int k, int i, float x, float y, int colour) {
  const chain_t *c = &chains[k];
  float sx, sy;
  int from, h = place(&track[k], c->seed[i].d, &sx, &sy);
  bool front = (x - sx) * cos_of(h) + (y - sy) * sin_of(h) > 0;
  int a = front ? i - 1 : i, b = a + 1, same = 0; // it would come between a and b
  bool a_near = a >= 0 && (b >= c->count || c->seed[a].linked || !front), b_near = b < c->count && ((a >= 0 && c->seed[a].linked) || front);
  if (a_near && c->seed[a].colour == colour) same += group_at(c, a, &from);
  if (b_near && c->seed[b].colour == colour) same += group_at(c, b, &from);
  float value = same >= 2 ? 10 + same + 8 * danger(k) : same * 3 - 1;
  if (same >= 2) { // what would meet across the new gap?
    int p = a, q = b;
    while (p >= 0 && c->seed[p].colour == colour) p--;
    while (q < c->count && c->seed[q].colour == colour) q++;
    if (p >= 0 && q < c->count && c->seed[p].colour == c->seed[q].colour) value += group_at(c, p, &from) + group_at(c, q, &from) >= GROUP ? 12 : 3;
    if (c->seed[i].power) value += 6;
  }
  return value;
}

static float target, think, wobble;
static int shots_fired;
static void player_step(float thinking, float error) {
  if (think > 0) { think -= STEP; return; }
  float off = remainderf(target + wobble - g.angle, 360);
  if (target >= 0) {
    g.turn = 0;
    if (fabsf(off) > 2) { g.turn = off > 0 ? 1 : -1; return; }
    g.angle = target + wobble; // the last taps
    if (g.angle < 0) g.angle += 360;
    if (!fire()) return;
    shots_fired++;
    target = -1;
    think = thinking;
    return;
  }
  float best = -99;
  bool other = false;
  for (float a = 0; a < 360; a += 1.5f) {
    float dx = cosf(a * PI / 180), dy = sinf(a * PI / 180);
    int k, i;
    float far = cast(level.owl_x, level.owl_y, dx, dy, 400, &k, &i);
    if (i < 0) continue;
    bool blocked = false;
    for (float at = 20; at < far && !blocked; at += 3) blocked = masked(SLAB, level.owl_x + dx * at, level.owl_y + dy * at);
    if (blocked) continue;
    for (int s = 0; s < 2; s++) {
      float v = worth(k, i, level.owl_x + dx * far, level.owl_y + dy * far, s ? g.next : g.current) - fabsf(remainderf(a - g.angle, 360)) / 60 - s * 0.3f;
      if (v > best) best = v, target = a, other = s;
    }
  }
  if (best == -99) { think = 0.1f; return; }
  if (other) swap();
  wobble = gauss() * error;
}

// Plays the level from the start. Returns the seconds it took, 0 if the well won.
static float play_level(int n, int seed, float thinking, float error, int *crowd) {
  rng = 1000 * n + seed * 77 + 1;
  g.endless = false, g.number = n, g.lives = 3;
  start_level();
  target = -1, think = 1;
  while (g.fate == PLAYING && g.time < 400) {
    player_step(thinking, error);
    step();
    int seen = colour_seen(), count = 0;
    assert(!seen || (seen >> g.current & 1 && seen >> g.next & 1)); // only colours that are on the track
    for (int k = 0; k < level.tracks; k++) {
      count += chains[k].count;
      assert(chains[k].count < MAX_SEEDS - 5);
    }
    if (count > *crowd) *crowd = count;
  }
  return g.fate == WON ? g.time : 0;
}

static void test_play(void) {
  int runs = getenv("OWLWELL_RUNS") ? atoi(getenv("OWLWELL_RUNS")) : 4;
  for (int n = 1; n <= LEVELS; n++) {
    float time = 0, slow_time = 0;
    int won = 0, slow_won = 0, points = 0, crowd = 0;
    load_level(n);
    draw_background();
    for (int seed = 0; seed < runs; seed++) {
      float t = play_level(n, seed, 0.3f, 1.2f, &crowd); // skilled
      won += t > 0, time += t, points += g.score;
      t = play_level(n, seed, 0.9f, 2.5f, &crowd); // a beginner
      slow_won += t > 0, slow_time += t;
    }
    printf("owlwell %2d %-14s skilled: %d of %d won in %3.0f s with %5d points; beginner: %d won in %3.0f s; target %d s, up to %3d seeds\n",
           n, level.name, won, runs, time / fmaxf(1, won), points / runs, slow_won, slow_time / fmaxf(1, slow_won), level.seconds, crowd);
    assert(won > 0 && (n > 3 || slow_won > 0)); // every level can be won, the first ones by anybody
  }
}

// ---- 150 seeds on the screen ----

static double seconds(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}

static void test_crowd(void) {
  load_level(24);
  draw_background();
  draw_pedestal(level.owl_x, level.owl_y);
  keep_background();
  g.number = 24, g.lives = 3, g.endless = false;
  start_level();
  g.time = 10;
  g.full = true;
  // the costliest: frost on every seed, the alarm, and an explosion
  double rules = 0, drawing = 0;
  int frames_drawn = 100;
  pixels_sent = 0;
  for (int f = 0; f < frames_drawn; f++) {
    for (int k = 0; k < 2; k++) { // both tracks full; the owl holds the last two of the 150
      chains[k].count = 74;
      for (int i = 0; i < 74; i++)
        chains[k].seed[i] = (seed_t){.d = track[k].length - 6 + f * 0.3f - f / 15 * 4.5f - i * SEED, .width = SEED, .colour = i / 2 % 6, .linked = i < 73};
    }
    place_seeds();
    g.power[SLOW] = 5;
    double t = seconds();
    step(), step();
    rules += seconds() - t;
    assert(g.fate == PLAYING && chains[0].count + chains[1].count == 148);
    if (f % 25 == 0) spark(BOOM, 160, 60, 0);
    t = seconds();
    draw();
    age_pictures(0.02f);
    drawing += seconds() - t;
    lcd_flush();
    if (f == 0) pixels_sent = 0;
    if (f == 5) save("build/owlwell_crowd.ppm");
  }
  int percent = pixels_sent / frames_drawn / 768;
  printf("owlwell: 150 seeds: rules %.3f ms, drawing %.2f ms per frame on this computer; %d%% of the screen sent, %.1f ms at 40 MHz\n",
         rules * 1000 / frames_drawn, drawing * 1000 / frames_drawn, percent, percent * 0.307);
}

// ---- The whole game from the menu ----

static int stage, waited;
static uint8_t player(void) {
  static float angle;
  static int current, next;
  static const char *const names[] = {[TITLE] = "title", [MAP] = "map", [CLEARED] = "clear", [LIFE_LOST] = "life", [RUN_OVER] = "over"};
  static bool taken[RUN_OVER + 1];
  if (screen != PLAY && !taken[screen] && names[screen] && (screen != TITLE || waited > 20)) {
    char path[48];
    snprintf(path, sizeof path, "build/owlwell_%s.ppm", names[screen]);
    save(path);
    taken[screen] = true;
  }
  waited++;
  held_now = 0;
  uint8_t press = 0;
  bool go = false;
  switch (stage) {
    case 0: go = screen == TITLE && waited > 30, press = BTN_UP; break;
    case 1: assert(screen == MAP && g.number == 1); go = true, press = BTN_RIGHT; break; // still locked
    case 2: assert(g.number == 1); go = true, press = BTN_UP; break;
    case 3: // aim: half a second to the right, then fire and swap
      assert(screen == PLAY && level.number == 1);
      if (waited == 60) angle = g.angle;
      held_now = waited > 60 && waited <= 85 ? BTN_RIGHT : 0;
      if (waited == 90) {
        assert(remainderf(g.angle - angle, 360) > 45 && remainderf(g.angle - angle, 360) < 130);
        current = g.current, next = g.next;
      }
      go = waited == 90, press = BTN_UP;
      break;
    case 4: if (waited == 3) assert(g.shot[0].on && g.shot[0].colour == current && g.current == next), current = g.current, next = g.next;
      go = waited == 4, press = BTN_DOWN;
      break;
    case 5: if (waited == 2) assert(g.current == next && g.next == current);
      go = waited > 10, press = BTN_MENU;
      break;
    case 6: save("build/owlwell_pause.ppm"); go = true, press = BTN_LEFT; break; // quick restart: two presses
    case 7: assert(screen == PLAY && g.time < 0.1f && g.lives == 3 && !g.score); chains[0].seed[0].d = 2000; go = true; break; // lost
    case 8: go = screen == LIFE_LOST, press = BTN_UP; break;
    case 9: assert(g.lives == 2 && saved.lives == 2 && save_load(SAVE_OWL_RUN) == (2 | 1 << 4)); chains[0].count = 0, g.full = true, g.time = 50, g.score = 1500; go = true; break; // won
    case 10: go = screen == CLEARED && waited > 2, press = BTN_UP; break;
    case 11:
      assert(screen == PLAY && g.number == 2 && g.score == 0 && save_load(SAVE_OWL) == 1 && save_load(SAVE_OWL_BEST) == 1500 + TIME_POINTS + TIME_EACH * 20);
      assert(save_load(SAVE_OWL_RUN) == (2 | 2 << 4 | 1800 << 9));
      ms += 5000; // asleep: it must pause by itself
      go = true;
      break;
    case 12: go = waited == 3, press = BTN_UP; break; // in the pause menu: up to the last item but one
    case 13: go = true, press = BTN_UP; break;
    case 14: go = true, press = BTN_RIGHT; break; // quit to the map
    case 15: assert(screen == MAP && g.number == 2); go = true, press = BTN_DOWN; break;
    case 16: assert(g.endless); go = true, press = BTN_UP; break;
    case 17: assert(screen == PLAY && g.lives == 3); g.wave_score = level.goal, g.score = 5000; go = true; break; // a wave
    case 18: if (waited == 3) assert(g.wave == 2 && g.colours == 5 && g.speed > level.speed && !g.full), save("build/owlwell_wave.ppm"), g.score = LIFE_EVERY;
      if (waited == 6) assert(g.lives == 4), g.lives = 1, chains[0].seed[0].d = 2000;
      go = screen == RUN_OVER;
      break;
    case 19: assert(top_scores[0] == LIFE_EVERY && save_load(SAVE_OWL_TOP + 4) == LIFE_EVERY && save_load(SAVE_OWL_TOP) == 0); go = waited > 2, press = BTN_UP; break;
    case 20: assert(screen == PLAY && g.endless && g.wave == 1 && g.lives == 3 && !g.score); g.score = 700; go = true; break;
    case 21: go = waited > 2, press = BTN_MENU; break;
    case 22: go = true, press = BTN_UP; break; // to the last item
    case 23: go = true, press = BTN_RIGHT; break; // leaves the game, and the score still counts
  }
  if (!go) return 0;
  stage++;
  waited = 0;
  held_now = 0;
  return press;
}

static void test_flow(void) {
  rng = 0; // as after power-on, when no other game has run yet
  save_store(SAVE_OWL, 0);
  save_store(SAVE_OWL_RUN, 0);
  pilot = player;
  owlwell_run();
  pilot = 0;
  held_now = 0;
  assert(stage == 24 && save_load(SAVE_OWL_TOP + 5) == 700);
  load_saved(); // the run and the level are still there
  assert(saved.level == 2 && saved.lives == 2 && saved.banked == 1800 && saved.cleared == 1);

  saved.level = LEVELS, saved.cleared = LEVELS - 1, saved.banked = 60000, saved.lives = 2; // the last level ends the run
  g.endless = false, g.number = LEVELS, g.lives = 2, g.score = 5000, g.time = 999;
  load_level(LEVELS);
  screen = CLEARED;
  pressed_now = BTN_UP;
  assert(cleared() == MAP && save_load(SAVE_OWL) == LEVELS && save_load(SAVE_OWL_TOP) == 65000 && saved.level == 1 && saved.lives == 3);
  save("build/owlwell_end.ppm");
  pressed_now = 0;
}

// A few moments of play for the eye.
static void test_views(void) {
  saved.cleared = 10;
  for (int i = 0; i < 2; i++) { // a finished chapter and a begun one
    static const char *const labels[5] = {"BACK", "^ PLAY", "_ MODE", "<", ">"};
    map_draw(3 + i * 8);
    hints(labels);
    lcd_flush();
    save(i ? "build/owlwell_map2.ppm" : "build/owlwell_map1.ppm");
  }
  static const int numbers[] = {1, 10, 15, 24}, moments[] = {900, 2500, 3500, 3000};
  for (int i = 0; i < 4; i++) {
    char path[48];
    load_level(numbers[i]);
    draw_background();
    draw_pedestal(level.owl_x, level.owl_y);
    keep_background();
    rng = 99 + i;
    g.endless = false, g.number = numbers[i], g.lives = 3;
    start_level();
    target = -1, think = 1;
    for (int s = 0; s < moments[i] && g.fate == PLAYING; s++) player_step(0.4f, 2), step(), age_pictures(STEP);
    for (int s = 0; s < 2000 && g.fate == PLAYING && flash < 0.6f; s++) player_step(0.4f, 2), step(), age_pictures(STEP); // until something bursts
    if (i == 1) g.power[FOCUS] = 6, g.coin = 4, g.coin_x = 60, g.coin_y = 140;
    if (i == 2) g.power[REWIND] = 1.5f;
    draw();
    lcd_flush();
    snprintf(path, sizeof path, "build/owlwell%d.ppm", i + 1);
    save(path);
  }
}

void test_owlwell(void) {
  test_flow(); // first: the title screen prepares the tables
  test_insertion();
  test_bursts();
  test_two_gaps();
  test_ends();
  test_shots();
  test_powers();
  test_levels();
  test_views();
  test_crowd();
  test_play();
}
