// Checks Bunny Run's rules and proves that its random worlds can be crossed.
#include "../bunny.c"
#include <assert.h>
#include <stdlib.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, menu_at, pixels_sent;
extern uint8_t pressed_now;

// --- Fake flash: writing only clears bits, and a slot can be written once ---
static uint32_t flash[2 * FLASH_SLOTS * 4];
static int cut_after = 4, erases; // words written before the power goes
static int power = INT32_MAX;     // writes and erases left before the power goes

const uint32_t *badge_flash(void) { return flash; }
bool badge_flash_erase(int sector) {
  if (power-- <= 0) return false;
  memset(&flash[sector * FLASH_SLOTS * 4], 0xFF, (power ? FLASH_SLOTS : FLASH_SLOTS / 2) * 16); // the last one stops halfway
  erases++;
  return true;
}
bool badge_flash_write(int slot, const uint32_t words[4]) {
  assert(slot >= 0 && slot < 2 * FLASH_SLOTS);
  if (power-- <= 0) return false;
  int count = power ? cut_after : 2;
  for (int i = 0; i < 4; i++) assert(flash[slot * 4 + i] == UINT32_MAX);
  memcpy(&flash[slot * 4], words, count * 4);
  return count == 4;
}

static void test_saving(void) {
  memset(flash, 0xFF, sizeof flash);
  assert(save_load(SAVE_BUNNY) == 0);
  assert(save_store(SAVE_BUNNY, 7) && save_load(SAVE_BUNNY) == 7);
  assert(flash[FLASH_SLOTS * 4] == 0x594E5542u); // the last sector, where earlier versions saved
  cut_after = 2; // power lost halfway through one record: the old score stays, the next save works
  badge_flash_write(FLASH_SLOTS + 1, (uint32_t[]){0x594E5542u, 50, ~50u, 0});
  cut_after = 4;
  assert(save_load(SAVE_BUNNY) == 7);
  assert(save_store(SAVE_MAZE, 5));
  erases = 0;
  for (int i = 8; i < 1200; i++) assert(save_store(SAVE_BUNNY, i) && save_load(SAVE_BUNNY) == i);
  assert(erases == 2 && save_load(SAVE_MAZE) == 5); // erasing keeps the other number
  assert(save_store(SAVE_MAZE, 2) && save_load(SAVE_MAZE) == 2); // starting over goes back down

  // Power lost after any number of writes, over several copies: only the number being saved may be missing.
  for (int i = 0; i < SAVE_COUNT; i++) assert(save_store(i, 100 + i));
  for (int round = 0, value = 5000; round < 4 * SAVE_COUNT; round++) {
    int before = erases;
    while (erases == before) { // up to the next copy, then cut that one after `round` steps
      static uint32_t copy[2 * FLASH_SLOTS * 4];
      memcpy(copy, flash, sizeof flash);
      assert(save_store(SAVE_BUNNY, ++value));
      if (erases == before) continue;
      memcpy(flash, copy, sizeof flash);
      power = round % (SAVE_COUNT + 2) + 1;
      save_store(SAVE_BUNNY, value);
      power = INT32_MAX;
      int now = save_load(SAVE_BUNNY);
      assert(now == value || now == value - 1);
      for (int i = 0; i < SAVE_COUNT; i++) assert(i == SAVE_BUNNY || save_load(i) == 100 + i);
      assert(save_store(SAVE_BUNNY, value) && save_load(SAVE_BUNNY) == value);
    }
  }
  memset(flash, 0x5A, sizeof flash); // someone else's data
  assert(save_load(SAVE_BUNNY) == 0 && save_store(SAVE_BUNNY, 3) && save_load(SAVE_BUNNY) == 3);
}

static void wait(float seconds) { for (; seconds > 0; seconds -= 0.02f) step(0.02f); }

static void test_rules(void) {
  rng = 1;
  new_game();
  jump(0, 1); // a fence stops the bunny except at its hole
  wait(0.3f);
  assert(b.row == START + 1 && b.z == START + 1 && b.best == START + 1);
  row_t *l = row_at(START + 1);
  l->fence = true;
  l->holes = 1 << (EDGE + 1);
  jump(0, -1);
  assert(b.row == START + 1 && b.hop == 1);
  jump(1, 0); wait(0.3f);
  jump(0, -1); wait(0.3f);
  assert(b.row == START);
  jump(0, 1); wait(0.3f);
  assert(b.row == START + 1 && !b.fate);

  l = row_at(START + 2);
  *l = (row_t){.kind = TRENCH, .open = 1 << (EDGE + 1)};
  jump(0, 1); wait(0.3f);
  assert(b.row == START + 2 && !b.fate); // on the plank
  jump(1, 0); wait(0.3f);
  assert(b.fate == DROWNED);

  new_game();
  *row_at(START + 1) = (row_t){.kind = RIVER, .speed = 1, .count = 1, .x = {0}, .len = {3}};
  jump(0, 1); wait(1.16f);
  assert(!b.fate && b.x > 0.8f && b.x < 1.2f); // drifts with the log
  jump(-1, 0); wait(0.3f);
  assert(!b.fate);
  wait(8);
  assert(b.fate == SWEPT);

  new_game();
  *row_at(START + 1) = (row_t){.kind = ROAD, .speed = 2, .count = 1, .x = {-4}, .len = {1.6f}};
  jump(0, 1); wait(0.5f);
  assert(!b.fate);
  wait(2);
  assert(b.fate == HIT);

  for (int dir = -1; dir <= 1; dir += 2) { // the lights give time to leave the tracks, and go out again
    new_game();
    row_t *l = row_at(START + 1);
    *l = (row_t){.kind = RAIL, .speed = dir * (TRAIN_SPEED + TRAIN_SPEED_UP), .count = 1, .x = {-dir * 50}, .len = {14}};
    assert(!rushing(l));
    jump(0, 1);
    float warned = 0;
    for (int i = 0; i < 500 && !b.fate; i++) { step(0.01f); if (rushing(l)) warned += 0.01f; }
    assert(b.fate == HIT && warned > TRAIN_WARNING);
    wait(1.5f);
    assert(!rushing(l));
  }

  new_game(); // ice: slides until a rock; rocks also block the way forward
  *row_at(START + 1) = (row_t){.kind = ICE, .open = ALL & ~(1 << (EDGE + 3))};
  jump(0, 1); wait(0.3f);
  jump(1, 0); wait(1);
  assert(!b.fate && b.x == 2);
  jump(-1, 0); wait(1);
  assert(b.x == -EDGE);
  *row_at(START + 2) = (row_t){.kind = ICE, .open = ALL & ~1};
  jump(0, 1);
  assert(b.row == START + 1);

  new_game(); // swamp: slow, and progress does not shake off the eagle
  *row_at(START + 1) = *row_at(START + 2) = (row_t){.kind = SWAMP};
  b.patience = 5;
  jump(0, 1); wait(0.3f);
  jump(0, 1); wait(HOP * 1.5f);
  assert(b.hop < 1);
  wait(HOP);
  assert(b.hop == 1 && b.patience < 5);

  for (int vent = 0; vent < 2; vent++) { // geysers hurt only on the vent
    new_game();
    *row_at(START + 1) = (row_t){.kind = GEYSER, .holes = vent << EDGE};
    jump(0, 1); wait(1.9f);
    assert(!b.fate);
    wait(0.3f);
    assert(b.fate == (vent ? BLASTED : ALIVE));
  }

  new_game(); // drawbridge: carries, then drops whoever stays; raised, it cannot be entered
  *row_at(START + 1) = (row_t){.kind = BRIDGE, .open = 3 << EDGE};
  jump(0, 1); wait(4.9f);
  assert(!b.fate);
  wait(0.3f);
  assert(b.fate == DROWNED);
  new_game();
  *row_at(START + 1) = (row_t){.kind = BRIDGE, .open = 3 << EDGE, .x = {5.5f}};
  jump(0, 1);
  assert(b.row == START);
  wait(1.6f);
  jump(0, 1); wait(0.3f);
  assert(b.row == START + 1 && !b.fate);

  for (int side = -1; side <= 1; side += 2) { // crocodile, swimming right: jaws in front, safe behind
    new_game();
    *row_at(START + 1) = (row_t){.kind = RIVER, .speed = 0.01f, .count = 1, .x = {-side}, .len = {3}, .tint = {0}};
    jump(0, 1); wait(0.3f);
    assert(b.fate == (side > 0 ? BITTEN : ALIVE));
  }

  new_game(); // tractor: bales only where it has been, and they block
  row_t *t = row_at(START + 1);
  *t = (row_t){.kind = ROAD, .traffic = TRACTOR, .speed = 1, .count = 1, .x = {-5}, .len = {2.4f}, .open = 1};
  assert(!has_bale(t, 0));
  wait(7);
  assert(has_bale(t, 0) && has_bale(t, 1) && !has_bale(t, 3) && !has_bale(t, -EDGE));
  jump(0, 1);
  assert(b.row == START);

  new_game(); // police: warned, then flattened
  *t = (row_t){.kind = ROAD, .traffic = POLICE, .speed = POLICE_SPEED, .count = 1, .x = {-25}, .len = {1.6f}};
  jump(0, 1);
  float warning = 0;
  for (int i = 0; i < 600 && !b.fate; i++) { step(0.01f); if (rushing(t)) warning += 0.01f; }
  assert(b.fate == HIT && warning > TRAIN_WARNING);

  new_game(); // wind: one column, after a warning
  assert(!wind());
  b.best = WIND_FROM;
  now = WIND_EVERY - WIND_WARNING + 0.1f;
  int gust = wind();
  assert(gust);
  wait(WIND_WARNING + 0.3f);
  assert(!wind() && b.x == gust);

  new_game(); // a lily pad carries the bunny for a while
  *row_at(START + 1) = (row_t){.kind = POND, .open = 3 << EDGE, .carrot = EDGE + 2};
  jump(0, 1); wait(PAD_TIME);
  assert(!b.fate && b.row == START + 1 && score() == 1);
  jump(1, 0); wait(PAD_TIME); // a fresh pad, with a carrot on it
  assert(!b.fate && score() == 1 + CARROT);
  jump(-1, 0); wait(0.3f);
  jump(1, 0); wait(0.3f);
  assert(!b.fate && score() == 1 + CARROT); // only once
  wait(PAD_TIME);
  assert(b.fate == DROWNED);

  for (int stay = 0; stay < 2; stay++) { // the fox gives time to leave its row, but not to stay
    new_game();
    *row_at(START + 1) = (row_t){.kind = GRASS, .fox = true, .x = {0}};
    *row_at(START + 2) = (row_t){.kind = GRASS};
    jump(0, 1); wait(0.6f);
    assert(!b.fate && b.fox_row == START + 1);
    if (!stay) jump(0, 1);
    wait(1.5f);
    assert(b.fate == (stay ? EATEN : ALIVE));
    if (!stay) assert(fabsf(b.fox_x - fox_patrol(row_at(START + 1))) < 0.1f); // back on patrol
  }

  new_game();
  wait(PATIENCE + 2.9f);
  assert(!b.fate);
  wait(DIVE + 2.3f);
  assert(b.fate == CAUGHT);
}

// Follows every bunny that could still be alive, one decision each TICK. Returns the row reached.
#define TICK 0.3f // slower than a hop, so a person can do it too
static int kinds_seen[BRIDGE + 1], traffic_seen[POLICE + 1], foxes_seen, crocs_seen, carrots_seen;
static float worth(const __typeof__(b) *s) { return s->patience - s->eagle + 10 * s->hop; }
static int explore(uint32_t seed, int goal) {
  enum { SPAN = 12, FINE = 4, WIDTH = 2 * (EDGE + 1) * FINE + 1 };
  static __typeof__(b) states[2][SPAN * WIDTH];
  static bool used[2][SPAN * WIDTH];
  rng = seed;
  new_game();
  memset(used, 0, sizeof used);
  states[0][0] = b;
  used[0][0] = true;
  int front_row = START;
  for (int t = 0; t < 20000 && front_row < goal; t++) {
    int a = t & 1, alive = 0, reached = front_row;
    float begin = now;
    memset(used[!a], 0, sizeof used[0]);
    for (int i = 0; i < SPAN * WIDTH; i++)
      for (int move = 0; used[a][i] && move < 5; move++) {
        static const int dx[] = {0, 0, 0, -1, 1}, dz[] = {0, 1, -1, 0, 0};
        b = states[a][i];
        if (b.row < front_row - 5) break; // too far behind, its rows are about to be reused
        now = begin;
        if (move && b.hop < 1) continue; // still hopping
        if (move) jump(dx[move], dz[move]);
        for (int k = 0; k < 15; k++) step(TICK / 15);
        carrots_seen += b.treat > 0.8f - TICK && b.bonus > states[a][i].bonus;
        if (b.fate) continue;
        alive++;
        int n = b.row % SPAN * WIDTH + lroundf((b.x + EDGE + 1) * FINE);
        assert(n >= 0 && n < SPAN * WIDTH);
        if (!used[!a][n] || worth(&states[!a][n]) < worth(&b)) states[!a][n] = b;
        used[!a][n] = true;
        if (b.row > reached) reached = b.row;
      }
    now = begin + TICK;
    for (int r = front_row; r < reached; r++) {
      const row_t *l = row_at(r + 1);
      kinds_seen[l->kind]++;
      if (l->kind == ROAD) traffic_seen[l->traffic]++;
      for (int i = 0; i < l->count; i++) crocs_seen += is_croc(l, i);
      foxes_seen += row_at(r + 1)->fox;
    }
    front_row = reached;
    if (!alive) break;
  }
  return front_row;
}

// Once all hay is dropped, every tractor lane must still have a way from the row before it to the row behind it.
static void test_hay(void) {
  int fenced = 0;
  rng = 3;
  new_game();
  while (made < 300000) {
    int first = made;
    add_section();
    for (int r = first; r < made; r++) {
      const row_t *l = row_at(r), *next = row_at(r + 1);
      if (l->traffic != TRACTOR) continue;
      assert(next->traffic != TRACTOR); // two in a row could trap the bunny between their bales
      uint16_t reach = l->open & (l->fence ? l->holes : ALL);
      for (int i = 0; i < 2 * EDGE; i++) reach |= (reach << 1 | reach >> 1) & l->open;
      assert(reach & (next->fence ? next->holes : ALL));
      fenced += l->fence || next->fence;
    }
  }
  assert(fenced > 200);
}

static void test_views(void) {
  rng = 7;
  new_game();
  static const ground_t kinds[] = {GRASS, ROAD, ROAD, GRASS, RIVER, RIVER, GRASS, TRENCH, GRASS, ROAD, ROAD, ROAD};
  made = START + 1;
  for (int i = 0; i < 12; i++) {
    row_t *l = add_row(kinds[i]);
    if (l->kind == ROAD) fill_lane(l, 2, i & 1);
    if (l->kind == RIVER) fill_lane(l, 1, i & 1);
    if (l->kind == TRENCH) l->open = 0x92;
    if (i == 3 || i == 0) { l->fence = true; l->holes = 0x54; }
  }
  while (made < START + 14) add_row(GRASS);
  draw_world(12, 0);
  lcd_flush();
  save("build/bunny1.ppm");
  b.eagle = 0.75f;
  b.face_z = 0; b.face_x = 1;
  cam = b.z = b.row = b.from_row = START + 4;
  b.x = 1;
  draw_world(12, 0);
  lcd_flush();
  save("build/bunny2.ppm");
  b.eagle = 0;
  b.face_x = 0; b.face_z = -1;
  cam = b.z = b.row = b.from_row = START + 8;
  b.x = 0;
  draw_world(12, 0);
  lcd_flush();
  save("build/bunny3.ppm");
  b.face_z = 1;
  cam = b.z = b.row = b.from_row = START;
  for (int i = 2; i <= 5; i++)
    *row_at(START + i) = (row_t){.kind = i == 4 ? GRASS : RAIL, .speed = i & 1 ? 20 : -20, .count = i != 4,
                                 .x = {i == 2 ? 7 : i == 3 ? 50 : -8}, .len = {16}, .tint = {i * 70}};
  draw_world(12, 0);
  lcd_flush();
  save("build/bunny5.ppm");
  *row_at(START) = (row_t){.kind = POND, .open = 0x1B, .carrot = 1};
  *row_at(START + 1) = (row_t){.kind = POND, .open = 0x99};
  *row_at(START + 2) = (row_t){.kind = GRASS, .fox = true, .x = {2}};
  *row_at(START + 3) = (row_t){.kind = GRASS, .fox = true, .x = {9}};
  *row_at(START + 4) = (row_t){.kind = ROAD, .carrot = 6};
  b.sink = 0.5f;
  b.treat = 0.5f;
  draw_world(12, 0);
  lcd_flush();
  save("build/bunny6.ppm");
  b.sink = b.treat = 0;
  cam = b.z = b.row = b.from_row = b.fox_row = START + 2;
  b.alert = 0.4f;
  b.fox_x = -2;
  draw_world(12, 0);
  lcd_flush();
  save("build/bunny7.ppm");

  for (int dark = 0; dark < 2; dark++) { // the later dangers, by day and by night
    new_game();
    now = 13.2f;
    int at = START + dark * (NIGHT_EVERY + 15);
    row_t *l = row_at(at);
    *l = *row_at(at + 1) = *row_at(at + 4) = (row_t){.kind = GRASS};
    *row_at(at - 1) = *row_at(at - 2) = *l;
    if (dark) *row_at(at) = (row_t){.kind = SWAMP};
    *row_at(at + 1) = (row_t){.kind = GEYSER, .holes = 0x92, .x = {1.5f}};
    *row_at(at + 2) = (row_t){.kind = ROAD, .traffic = TRACTOR, .speed = 1, .count = 1, .x = {-12}, .len = {2.4f}, .open = 0x1DA};
    *row_at(at + 3) = (row_t){.kind = ROAD, .traffic = POLICE, .speed = -6, .count = 1, .x = {77}, .len = {1.6f}};
    *row_at(at + 5) = (row_t){.kind = RIVER, .speed = 1, .count = 2, .x = {-16, -10}, .len = {3.4f, 3}, .tint = {0, 200}};
    *row_at(at + 6) = (row_t){.kind = ICE, .open = 0x16D};
    *row_at(at + 7) = (row_t){.kind = ICE, .open = 0x1B5};
    *row_at(at + 8) = *row_at(at + 9) = (row_t){.kind = BRIDGE, .open = 0x18, .x = {dark ? 0 : 5}};
    *row_at(at + 10) = (row_t){.kind = GRASS};
    b.best = at + WIND_FROM;
    cam = b.z = b.row = b.from_row = at;
    draw_world(12, 0);
    lcd_flush();
    save(dark ? "build/bunny9.ppm" : "build/bunny8.ppm");
  }
}

void test_bunny(void) {
  test_saving();
  test_rules();
  test_hay();
  test_views();
  for (int seed = 1; seed <= 40; seed++) {
    int reached = explore(seed * 7919, START + 400);
    if (reached < START + 400) { printf("bunny world %d: stuck at row %d\n", seed, reached - START); exit(1); }
  }
  for (int i = 0; i <= BRIDGE; i++) assert(kinds_seen[i] > 200);
  for (int i = 0; i <= POLICE; i++) assert(traffic_seen[i] > 100);
  assert(foxes_seen > 200 && crocs_seen > 200 && carrots_seen > 200);
  printf("40 bunny worlds: 400 rows crossed in each, with every kind of row; %d foxes, %d crocodiles, %d tractors, %d police cars\n",
         foxes_seen, crocs_seen, traffic_seen[TRACTOR], traffic_seen[POLICE]);

  // How much of the screen is sent per frame: decides the frame rate on the badge.
  rng = 5;
  new_game();
  draw_world(0, 0);
  lcd_flush();
  uint32_t still = 0, moving = 0;
  for (int i = 0; i < 100; i++) {
    b.fate = ALIVE; b.eagle = 0; b.patience = 9; // immortal
    step(0.05f);
    pixels_sent = 0;
    draw_world(0, 0);
    lcd_flush();
    still += pixels_sent;
  }
  for (int i = 0; i < 100; i++) {
    cam = START + i * 0.05f;
    pixels_sent = 0;
    draw_world(0, 0);
    lcd_flush();
    moving += pixels_sent;
  }
  printf("bunny: %u%% of the screen sent per frame, %u%% while scrolling\n", still / 76800, moving / 76800);

  // The real game loop: sit still until the eagle comes, then leave from the result screen.
  menu_at = ms + 30000;
  bunny_run();
  menu_at = UINT32_MAX;
  assert(b.fate == CAUGHT && save_load(SAVE_BUNNY) == 3); // scoring 0 changes nothing
  save("build/bunny4.ppm");
  pressed_now = BTN_RIGHT;
  assert(game_over(3, true, true)); // play again
  pressed_now = 0;
}
