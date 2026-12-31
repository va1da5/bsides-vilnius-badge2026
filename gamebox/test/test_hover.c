// Automatic drivers race through Hover Havoc's real physics. A port of the sandbox's hover-havoc.test.ts.
#include "../hover.c"
#include <assert.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, pixels_sent;
extern uint8_t held_now;
extern uint8_t (*pilot)(void);

static float up(void) { return g.y - ground(g.z); }
static float limit(float tilt) { return clamp(tilt, -0.28f, 0.28f); }

// Looks two segments ahead and steers against the push of the bend.
static float driver(void) { return limit(curve[(int)(g.z / SEG) + 2] * g.speed * 0.35f - g.x * 0.08f); }

// The same, but passes rivals on the free side.
static float racer(void) {
  float nearest_z = 25, aim = 0;
  for (int i = 0; i < g.rival_count; i++) {
    float d = g.rivals[i].z - g.z, x = g.rivals[i].x;
    if (d <= -3 || d >= nearest_z || fabsf(x) >= 3) continue;
    nearest_z = d;
    aim = x > 0 ? x - 2.7f : x + 2.7f;
  }
  return limit(curve[(int)(g.z / SEG) + 2] * g.speed * 0.35f - (g.x - aim) * 0.08f);
}

// Reacts a quarter of a second late and misjudges bends.
static float person;
static float late(void) {
  static struct { float bend, x, speed; } seen[26];
  static int at;
  if (g.time == 0) memset(seen, 0, sizeof seen);
  seen[at].bend = curve[(int)(g.z / SEG) + 2], seen[at].x = g.x, seen[at].speed = g.speed;
  at = (at + 1) % 26;
  return limit(seen[at].bend * seen[at].speed * 0.33f * (1 + 0.35f * sinf(g.time * 1.7f + person * 2)) - seen[at].x * 0.04f);
}
static float level(void) { return 0; }
static float full_left(void) { return -1; }
static float full_right(void) { return 1; }

static void alone(void) {
  new_game(1);
  g.rival_count = 0;
}
static void steps(int count, float (*tilt)(void)) { while (count--) step(tilt(), false, false); }

// Drives to the finish. What happened on the way:
static struct { int takeoffs, grass, departures, scraped; float highest, slowest; } trip;
static void drive(float (*tilt)(void), bool nitro, bool hop) {
  memset(&trip, 0, sizeof trip);
  trip.slowest = 99;
  alone();
  for (int i = 0; g.finished == 0; i++) {
    assert(i < 60000);
    bool air = g.air, grass = g.grass;
    if (nitro) g.power = NITRO; // far more often than in a real race
    step(tilt(), hop, nitro && g.boost == 0);
    assert(fabsf(g.x) <= LIMIT && g.y >= ground(g.z) - 1e-3f);
    trip.takeoffs += g.air && !air;
    trip.grass += g.grass;
    trip.departures += g.grass && !grass;
    trip.scraped += g.scraped_at == g.time;
    trip.highest = fmaxf(trip.highest, up());
    if (g.time > 5) trip.slowest = fminf(trip.slowest, g.speed);
  }
}

static void test_driving(void) {
  assert(steering(0.02f) == 0 && steering(0.5f) == 1 && steering(-0.2f) == -steering(0.2f));
  select_track(MEADOW);
  drive(driver, false, false); // crests make it hop, not fly
  float good = g.finished;
  assert(trip.grass == 0 && trip.highest > 0.8f && trip.highest < 2.2f && good > 45 && good < 65 && trip.takeoffs >= 6 && trip.takeoffs <= 14);
  float (*const careless[])(void) = {level, full_left, full_right};
  for (int i = 0; i < 3; i++) { // nobody gets stuck, but the grass costs time
    drive(careless[i], false, false);
    assert(g.finished > good + 5);
  }

  alone(); // leaving the road costs most of the speed at once, and coming back is quick
  steps(300, level);
  float fast = g.speed;
  g.x = ROAD + 1;
  steps(50, level);
  assert(g.speed < fast / 3);
  int back = 0;
  for (; g.x > ROAD - 1; back++) step(-0.3f, false, false);
  assert(back < 60);

  alone(); // a jump pressed just before landing counts
  steps(100, level);
  step(0, true, false);
  assert(g.air);
  while (g.vy > 0) step(0, false, false);
  assert(up() > 1);
  while (up() > 0.3f) step(0, false, false);
  step(0, true, false);
  steps(20, level);
  assert(g.air && g.vy > 0);

  float highest = 0;
  for (int from = 0; from < 26; from++) { // no jump leaves the frame
    alone();
    while (g.finished == 0) {
      step(driver(), g.time > from, false);
      highest = fmaxf(highest, up());
      assert(95 - (g.y + 1.4f - camera_height()) * 220 / 7 > 20); // tip of the fins
    }
  }
  assert(highest > 4);
}

// Drives alone for a while, with one rival put next to it and no attacks.
static rival_t *duel(float ahead, float x) {
  select_track(MEADOW);
  new_game(1);
  steps(300, driver);
  g.rival_count = 1;
  g.rivals[0] = (rival_t){.z = g.z + ahead, .x = g.x + x, .speed = 58, .aim = g.x + x, .dodge = 9};
  g.attack_at = g.duel_at = 999;
  g.power = NONE;
  g.shot_count = g.score = g.charge = 0;
  return g.rivals;
}

// Is the player hit by a comet?
static bool attacked(int power, bool jump) {
  duel(0, 0);
  g.rival_count = 0;
  g.chain = CHAIN * 2;
  g.shots[g.shot_count++] = (shot_t){COMET, 0, PLAYER, g.z - 30, g.x, 0, 0, 0};
  assert(danger() > 1);
  g.power = power;
  step(driver(), false, power != NONE);
  for (int i = 0; i < 200; i++) step(driver(), jump && danger() < 0.25f, false);
  assert(g.shot_count == 0);
  return g.time - g.hit_at < 3;
}

static void test_powers(void) {
  select_track(MEADOW);
  alone();
  for (int i = 0; i < 400; i++) step(driver(), false, true);
  assert(g.boost == 0 && g.speed <= 60); // nothing to use yet
  g.charge = FULL;
  step(driver(), false, false);
  assert(g.power == NITRO);
  step(driver(), false, true);
  assert(g.boost == BOOST_TIME && g.charge == 0 && g.power == NONE);
  steps(100, driver);
  assert(g.speed > 75);
  steps(400, driver);
  assert(g.boost == 0 && g.speed <= 60);

  rival_t *r = duel(40, 2);
  g.power = COMET;
  step(driver(), false, true);
  steps(150, driver);
  assert(g.score >= 150 && g.shot_count == 0);
  r = duel(-20, 0);
  g.power = MINE;
  step(driver(), false, true);
  for (int i = 0; i < 100 && r->stun == 0; i++) {
    if (g.shot_count) r->x = g.shots[0].x;
    step(driver(), false, false);
  }
  assert(r->stun > 0 && g.score >= 150);
  r = duel(10, 2);
  g.power = PULSE;
  step(driver(), false, true);
  assert(r->stun > 0 && g.score >= 150);

  assert(attacked(NONE, false) && combo() == 2); // costs one level
  assert(!attacked(NONE, true) && !attacked(SHIELD, false) && !attacked(PULSE, false));
}

static int pass(int segment, float high) { // the points for driving over this segment
  alone();
  g.z = segment * SEG - 0.3f, g.x = coin_x[segment], g.y = ground(segment * SEG) + high, g.air = high > 0;
  g.speed = 50, g.chain = CHAIN;
  step(0, false, false);
  return g.score;
}

static void test_points(void) {
  select_track(MEADOW);
  int low = 0, high = 0, row = 0;
  while (isnan(coin_x[low])) low++;
  while (coin_up[high] == 0) high++;
  while (!pickups[row][0]) row++;
  assert(pass(low, 0) == 20 && pass(high, 0) == 0 && pass(high, 1.5f) == 20); // high ones need a jump
  alone();
  g.z = row * SEG - 0.3f, g.y = ground(row * SEG), g.x = PICKUP_X, g.speed = 50, g.power = SHIELD;
  step(0, false, false);
  assert(g.power == pickups[row][1]); // replaces the held one

  new_game(1); // driving into a rival's back ends the combo
  steps(400, level);
  g.chain = CHAIN * 2;
  g.rivals[0] = (rival_t){.z = g.z + 3, .x = g.x, .speed = 20, .dodge = 9, .aim = g.x};
  steps(30, level);
  assert(combo() == 1 && g.rivals[0].z > g.z);

  new_game(1); // overtaking pays once, not for hanging around
  steps(400, level);
  g.rival_count = 1;
  g.rivals[0] = (rival_t){.z = g.z + 6, .x = 3, .aim = 3, .dodge = 9, .speed = 30, .lead = 6};
  g.x = -2;
  int before = g.score;
  steps(60, level);
  assert(g.score >= before + 100 && !strncmp(g.news, "OVERTAKE", 8));
  before = g.score;
  int coins = g.coins;
  for (int i = 0; i < 6; i++) {
    g.rivals[0].z = g.z + (i & 1 ? -5 : 5);
    step(0, false, false);
  }
  assert(g.score - before <= (g.coins - coins) * 50);
}

static float launched(float press, int later) { // pressed this long before GO, or in this step after it; metres after 1.5 s
  alone();
  if (press > 0) launch(press);
  for (int i = 0; i < 150; i++) step(0, false, i == later);
  return g.z - START * SEG;
}

static void test_start(void) {
  select_track(MEADOW);
  float plain = launched(0, -1);
  assert(launched(0.2f, -1) > plain + 15 && g.score == 100);
  assert(launched(0, 20) > plain + 15 && g.score == 100); // also shortly after GO
  assert(launched(0.5f, -1) < plain - 5 && g.score == 0);
  assert(launched(0.5f, 5) < plain - 5); // no second try
  assert(launched(1.5f, -1) == plain && launched(1.5f, 5) > plain + 15); // much too early does not count
  assert(launched(0, 60) == plain);
  float reach[2] = {0};
  for (int k = 0; k < 2; k++) { // the rivals get faster during the Grand Prix
    new_game(cup_heat(k * 5));
    steps(1000, level);
    for (int i = 0; i < RIVALS; i++) reach[k] = fmaxf(reach[k], g.rivals[i].z);
  }
  assert(reach[1] > reach[0]);
}

// Could the player get past the rivals just ahead?
static bool blocked(int *behind) {
  float from = 1 - ROAD, room = 0, x[RIVALS + 1];
  int count = 0;
  for (int i = 0; i < RIVALS; i++) {
    float d = g.rivals[i].z - g.z;
    if (d <= 2 || d >= 25) continue;
    int at = count++;
    for (; at && x[at - 1] > g.rivals[i].x; at--) x[at] = x[at - 1];
    x[at] = g.rivals[i].x;
  }
  if (!count) return false;
  ++*behind;
  x[count] = 99;
  for (int i = 0; i <= count; i++) {
    room = fmaxf(room, fminf(ROAD - 1, x[i] - 1.7f) - from);
    from = fmaxf(from, x[i] + 1.7f);
  }
  return room < 1.2f;
}

// A whole race with rivals, drawn at 25 fps.
static void test_race(void) {
  int held = 0, behind = 0, stuck = 0, attacks = 0, before = 0, frames = 0;
  float hit = -9;
  char path[32];
  new_game(1);
  while (g.finished == 0) {
    step(racer(), false, false);
    assert(g.time < 200);
    held |= 1 << position();
    stuck += blocked(&behind);
    int now = 0;
    for (int i = 0; i < g.shot_count; i++) now += g.shots[i].target == PLAYER;
    assert(now <= 1);
    attacks += now > before;
    before = now;
    if (g.hit_at == g.time) {
      assert(g.time - hit > 5);
      hit = g.time;
    }
    for (int i = 0; i < RIVALS; i++) assert(fabsf(g.rivals[i].x) <= ROAD && fabsf(g.rivals[i].z - g.z) < 500);
    int t = nearest(g.time * 100);
    if (t % 4) continue;
    draw_scene(g.time);
    draw_hud();
    draw_leds();
    lcd_flush();
    if (!frames++) pixels_sent = 0; // the first one is a full screen
    snprintf(path, sizeof path, "build/hover%d_%d.ppm", track, t / 2000);
    if (t % 2000 == 0 && t <= 4000) save(path);
  }
  int sent = pixels_sent / frames / 768;
  printf("hover havoc, %s: %.1f s, place %d, %d points, %d attacks, %d%% of the screen sent per frame\n", tracks[track].name, g.finished, g.place, g.score, attacks, sent);
  assert(attacks >= g.finished / 20 && attacks <= g.finished / 7);
  assert(behind > 500 && stuck < behind * 0.12f);
  assert(__builtin_popcount(held) >= 4 && g.place <= 3 && g.score > prize[g.place - 1] + 300);
  assert(sent < 60);
}

static void test_track(void) {
  int rows = 0, kinds = 0;
  assert(segments <= MAX_SEGMENTS && point_count <= MAX_POINTS);
  for (int i = 0; i < segments; i++) {
    thing_t things[MAX_THINGS];
    assert(things_at(i, things) <= MAX_THINGS);
    if (!pickups[i][0]) continue;
    rows++;
    kinds |= 1 << pickups[i][0] | 1 << pickups[i][1];
    assert(pickups[i][0] != pickups[i][1] && pickups[i][1] && isnan(coin_x[i]));
  }
  assert(rows >= 8 && kinds == 0x3E);
  const int *m = tracks[track].medals;
  assert(medal(0) == 0 && medal(m[0] - 1) == 0 && medal(m[0]) == 1 && medal(m[1]) == 2 && medal(m[2]) == 3);

  float times[VEHICLE_COUNT];
  for (vehicle = 0; vehicle < VEHICLE_COUNT; vehicle++) { // harder is faster and asks more of the driver
    drive(driver, false, false);
    assert(trip.grass == 0 && trip.highest < 2.4f);
    times[vehicle] = g.finished;
    person = 0;
    drive(late, false, false);
    assert(trip.departures <= (vehicle == WRAITH ? 8 : 0));
    drive(driver, true, false); // nitro all the way, also over the finish
    assert(vehicle != NOVA || (trip.grass == 0 && trip.highest < 2.2f));
    while (g.speed > 0) {
      g.power = NITRO;
      step(driver(), false, g.boost == 0);
      draw_scene(g.time);
      draw_hud();
    }
    assert(g.z / SEG > finish + 20 && isfinite(g.x + g.y) && view.first + VIEW < segments);
  }
  vehicle = NOVA;
  assert(times[0] > times[1] && times[1] > times[2] && (times[0] < 90 || track == NEBULA));
  for (person = 0; person < 4; person++) { // the throttle holds the car on the road for somebody who reacts late
    drive(late, false, false);
    assert(trip.grass == 0 && trip.slowest > 30);
  }
}

static void test_walls(void) {
  select_track(HARBOUR);
  for (int i = 0; i < 2; i++) {
    drive(i ? full_right : full_left, false, false);
    assert(trip.grass == 0 && trip.scraped > 500 && g.finished > 90 && g.finished < 160);
  }
  float low = 0;
  alone();
  while (g.finished == 0) {
    step(driver(), true, false); // hops all the way
    if (!in_tunnel(g.z / SEG)) continue;
    low = fmaxf(low, up());
    assert(camera_height() - ground(g.z) < 5.2f); // below the ceiling
  }
  assert(tunnel[1] - tunnel[0] > 50 && low > 1.5f && low <= 2.6f);
}

// --- The whole game from the menu: a Grand Prix that ends early, then a single race, then leave ---
static int races, frames;
static uint8_t player(void) {
  static bool resting;
  frames++;
  held_now = 0;
  bool over = g.finished > 0 && g.speed == 0, start = over && !resting;
  resting = over;
  if (races == 0) { // the title
    if (frames == 1) save("build/hover_title.ppm");
    if (frames == 2) return BTN_LEFT; // Grand Prix
    if (frames == 4) return save("build/hover_cup.ppm"), races++, BTN_RIGHT;
    return 0;
  }
  if (!cup && races == 2) return races++, BTN_RIGHT; // back on the title
  if (races == 1 && g.time > 5 && g.finished == 0) g.z = finish * SEG - 0.1f, g.rivals[0].z = g.rivals[1].z = g.rivals[2].z = finish * SEG + 9; // out
  if (races == 3 && g.time > 5 && g.finished == 0) g.z = finish * SEG - 0.1f, g.score = 7000;
  if (!start) return 0;
  if (races == 1) {
    assert(cup && g.place == 4 && total == g.score && save_load(cup_save()) == total);
    save("build/hover_out.ppm");
    cup = false;
    return races++, BTN_DOWN; // CHANGE
  }
  assert(races == 3 && save_load(race_save()) == g.score && g.score >= 7000);
  save("build/hover_result.ppm");
  races++;
  held_now = BTN_MENU;
  return BTN_MENU;
}

static void test_flow(void) {
  for (int i = 0; i < SAVE_COUNT; i++) assert(save_store(i, 1000 + i)); // no two share a name in the flash
  for (int i = 0; i < SAVE_COUNT; i++) assert(save_load(i) == 1000 + i);
  for (int i = SAVE_HOVER; i < SAVE_COUNT; i++) assert(save_store(i, 0));
  select_track(MEADOW);
  races = frames = 0;
  pilot = player;
  hover_run();
  pilot = 0;
  held_now = 0;
  assert(races == 4);
}

void test_hover(void) {
  test_driving();
  test_powers();
  test_points();
  test_start();
  for (int i = 0; i < TRACK_COUNT; i++) {
    go_to(i);
    test_track();
    test_race();
  }
  test_walls();
  test_flow();
}
