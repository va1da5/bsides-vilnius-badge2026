// Checks Aether Orb's level file, physics and screens, then lets an automatic player finish every level through the real rules.
#include "../aether.c"
#include <assert.h>
#include <sys/wait.h>
#include <unistd.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, pixels_sent;
extern uint8_t held_now, pressed_now;
extern uint8_t (*pilot)(void);

// ---- The automatic player: a map of the way to the target, and a look at where each move leads ----

#define GRID_PX 4
#define NODES (4 * MAX_TILES * 16) // places, for every state of the plates
#define FAR 1e6f
static int grid_w, grid_h;
static float cost[NODES]; // from here to the target
static bool usable[NODES];

static int state_of(void) { return sim.swapped | sim.unlocked << 1; }
static void set_state(int s) { sim.swapped = s & 1, sim.unlocked = s >> 1, sim.blue_up = !sim.swapped, sim.orange_up = sim.swapped; }

static bool clear_of_walls(float x, float y) {
  for (int i = 0; i < 9; i++) {
    int c = floor_div(x) + i % 3 - 1, r = floor_div(y) + i / 3 - 1;
    char t = tile_at(c, r);
    if (t == 'O' && hypotf(x - middle(c), y - middle(r)) < R + BUMPER_R) return false;
    if (solid(t) && hypotf(x - clamp(x, c * TILE, c * TILE + TILE), y - clamp(y, r * TILE, r * TILE + TILE)) < R - 0.5f) return false;
  }
  for (int i = 0; i < level.things && !sim.unlocked; i++) {
    const thing_t *t = &world.thing[i];
    if (t->kind == LASER && !t->a && fabsf(x - middle(t->c)) < 8 && y > t->r * TILE && y < (t->r2 + 1) * TILE) return false;
  }
  return true;
}

// Calls back with every move from a place. The jobs: count, then store them by where they lead to.
typedef struct { int from; float cost; int next; } edge_t;
static edge_t edge[NODES * 14];
static int edges, first_edge[NODES];
static void add_edge(int from, int to, float price) {
  edge[edges] = (edge_t){from, price, first_edge[to]};
  first_edge[to] = edges++;
}

static int node(int s, int i, int j) { return (s * grid_h + j) * grid_w + i; }
static float px_of(int i) { return i * GRID_PX + GRID_PX / 2; }

static void find_moves(void) {
  sim_t kept = sim;
  grid_w = level.cols * 4, grid_h = level.rows * 4;
  edges = 0;
  for (int i = 0; i < NODES; i++) first_edge[i] = -1;
  for (int s = 0; s < 4; s++) {
    set_state(s);
    for (int j = 0; j < grid_h; j++)
      for (int i = 0; i < grid_w; i++) usable[node(s, i, j)] = ground(px_of(i), px_of(j)) && clear_of_walls(px_of(i), px_of(j));
  }
  for (int s = 0; s < 4; s++) {
    set_state(s);
    for (int j = 1; j < grid_h - 1; j++)
      for (int i = 1; i < grid_w - 1; i++) {
        if (!usable[node(s, i, j)]) continue;
        char here = tile_at(i / 4, j / 4);
        static const int step_x[4] = {1, 0, -1, 0}, step_y[4] = {0, 1, 0, -1};
        for (int k = 0; k < 4; k++) {
          int dx = step_x[k], dy = step_y[k];
          const char *against = k == 0 ? "l<" : k == 1 ? "u^" : k == 2 ? "r>" : "dv";
          if (here == against[0]) continue;
          float price = here == against[1] ? 4 : 1;
          for (int n = 1; n <= 8; n++) {
            int a = i + dx * n, b = j + dy * n;
            if (a < 1 || b < 1 || a >= grid_w - 1 || b >= grid_h - 1 || !clear_of_walls(px_of(a), px_of(b))) break;
            if (!usable[node(s, a, b)]) continue;
            char there = tile_at(a / 4, b / 4);
            if (strchr("12", there) && here != there) { // onto a plate: the state changes
              int to = there == '1' ? s ^ 1 : s | 2;
              if (usable[node(to, a, b)]) add_edge(node(s, i, j), node(to, a, b), price);
              break;
            }
            float margin = ground(px_of(a) - 6, px_of(b)) && ground(px_of(a) + 6, px_of(b)) && ground(px_of(a), px_of(b) - 6) && ground(px_of(a), px_of(b) + 6) ? 0 : 2;
            add_edge(node(s, i, j), node(s, a, b), n == 1 ? price + margin : n + 14);
            break;
          }
        }
        for (int t = 0; t < level.things; t++) {
          const thing_t *w = &world.thing[t];
          if (w->kind != WARP) continue;
          for (int way = 0; way < 2; way++)
            if (hypotf(px_of(i) - middle(way ? w->c2 : w->c), px_of(j) - middle(way ? w->r2 : w->r)) < 6)
              add_edge(node(s, i, j), node(s, (way ? w->c : w->c2) * 4 + 2, (way ? w->r : w->r2) * 4 + 2), 1);
        }
      }
  }
  sim = kept;
  assert(edges < NODES * 14);
}

static void find_way(float x, float y) { // Bellman-Ford with a queue
  static int queue[NODES];
  static bool queued[NODES];
  int head = 0, count = 0;
  for (int i = 0; i < NODES; i++) cost[i] = FAR;
  for (int s = 0; s < 4; s++) {
    int n = node(s, x / GRID_PX, y / GRID_PX);
    cost[n] = 0, queue[count++] = n, queued[n] = true;
  }
  while (count) {
    int n = queue[head];
    head = (head + 1) % NODES, count--, queued[n] = false;
    for (int e = first_edge[n]; e >= 0; e = edge[e].next) {
      float c = cost[n] + edge[e].cost;
      if (c >= cost[edge[e].from]) continue;
      cost[edge[e].from] = c;
      if (!queued[edge[e].from]) queue[(head + count++) % NODES] = edge[e].from, queued[edge[e].from] = true;
    }
  }
}

static float cost_here(void) {
  float best = FAR;
  int i = sim.x / GRID_PX, j = sim.y / GRID_PX, s = state_of();
  for (int b = j - 3; b <= j + 3; b++)
    for (int a = i - 3; a <= i + 3; a++)
      if (a >= 0 && b >= 0 && a < grid_w && b < grid_h)
        best = fminf(best, cost[node(s, a, b)] + 0.5f * hypotf(px_of(a) - sim.x, px_of(b) - sim.y) / GRID_PX);
  return best;
}

// A plan: how to hold the badge in each of the next quarters of a second. Hands need a moment to tilt it.
#define PI 3.14159265f
#define PARTS 6
#define PART 30  // steps
#define THINK 12 // steps between two decisions
typedef struct { float x, y; bool brake, hop; } move_t;
typedef struct { move_t part[PARTS]; } plan_t;
static plan_t plan;
static float hand_x, hand_y;

static void follow(const plan_t *p, int i) {
  const move_t *m = &p->part[i / PART < PARTS ? i / PART : PARTS - 1];
  hand_x += (m->x - hand_x) * 0.12f, hand_y += (m->y - hand_y) * 0.12f;
  step(hand_x, hand_y, m->brake, m->hop && i % PART == 0 && i < PARTS * PART);
}

static float way_left(void) { return cost_here(); }
static float climb_left(void) { // Endless: up, through the middle of the next opening
  int row = floor_div(sim.y), above = -((9 - row) / ROOM_ROWS * ROOM_ROWS) * TILE;
  return (sim.y - above + 200 + fmaxf(0, fabsf(sim.x - 160) - 30) * clamp(1 - (sim.y - above) / 200, 0, 1)) + above;
}

static float judge(const plan_t *p, int cores, float (*left)(void), float limit) {
  sim_t kept = sim;
  float hx = hand_x, hy = hand_y, score = 0;
  for (int i = 0; i < PARTS * PART || sim.hop > 0; i++) {
    follow(p, i);
    if (sim.fate == WON) { score -= 1000 - i; break; }
    if (cores >= 0 && sim.cores > cores) score -= 1000 - i, cores = 9; // goes on: it must survive that
    if (sim.fate != ROLLING) { score = 2 * FAR - i; break; }
    if (i % 50 == 49 && cores < 9) score += 0.15f * left();
    if (score > limit) break;
  }
  if (sim.fate == ROLLING && cores < 9) score += left();
  sim = kept;
  hand_x = hx, hand_y = hy;
  return score;
}

static void make_plan(int cores, float (*left)(void)) {
  plan_t old = plan, best = plan;
  float least = judge(&plan, cores, left, 3 * FAR) - 0.5f; // stays with a plan unless another is better
  for (int c = 0; c < 190; c++) {
    plan_t p = old;
    float turn = c * 0.3927f;
    if (c < 32) for (int i = 0; i < PARTS; i++) p.part[i] = (move_t){cosf(turn), sinf(turn), false, c >= 16 && !i}; // one way all along
    else if (c < 34) for (int i = 0; i < PARTS; i++) p.part[i] = (move_t){0, 0, c == 32, false};
    else if (c < 106) for (int i = 0; i < PARTS; i++) { // back off, run up, hop, and roll on or brake
      int k = c - 34, back = k / 4 % 3, run = 1 + k / 12 % 3;
      float way = i < back ? -1 : 1;
      p.part[i] = (move_t){way * cosf(k * PI / 2), way * sinf(k * PI / 2), k >= 36 && i > back + run, i == back + run};
    }
    else for (int i = rnd(PARTS), only = rnd(2); i < PARTS; i += only ? PARTS : 1) { // a new part, or a new end
      float a = rnd(16) * 0.3927f, f = rnd(3) / 2.0f;
      p.part[i] = (move_t){f * cosf(a), f * sinf(a), rnd(5) == 0, rnd(4) == 0};
    }
    float score = judge(&p, cores, left, least);
    if (score < least) least = score, best = p;
  }
  plan = best;
}

static void carry_on(void) { // the plan's parts move up as time passes
  static int at;
  for (int i = 0; i < THINK && sim.fate == ROLLING; i++) follow(&plan, i);
  if ((at += THINK) < PART) { plan.part[0].hop = false; return; }
  at = 0;
  memmove(&plan.part[0], &plan.part[1], sizeof plan.part - sizeof *plan.part);
}

// Returns the seconds it took, or -1. Lost orbs start again; the clock too, as in the game.
static float autoplay(bool want_cores, int *lost) {
  *lost = 0;
  for (; *lost < 12; ++*lost) {
    restart();
    memset(&plan, 0, sizeof plan);
    hand_x = hand_y = 0;
    int aim = -1;
    find_moves();
    while (sim.fate == ROLLING && sim.ticks < 30 * STEPS) {
      if (aim != sim.cores) { // the nearest core that can be reached, or the portal
        aim = sim.cores;
        float nearest = FAR, to_x = 0, to_y = 0;
        for (int pass = want_cores && aim < 3 ? 0 : 1; pass < 2 && nearest == FAR; pass++)
          for (int i = 0; i < level.cols * level.rows; i++) {
            if (sim.tile[i] != (pass ? 'G' : 'C')) continue;
            float x = middle(i % level.cols), y = middle(i / level.cols);
            find_way(x, y);
            if (cost_here() < nearest) nearest = cost_here(), to_x = x, to_y = y;
          }
        if (nearest == FAR) { // in the air, perhaps
          aim = -1;
          carry_on();
          continue;
        }
        find_way(to_x, to_y);
      }
      make_plan(want_cores && aim < 3 ? aim : -1, way_left);
      carry_on();
    }
    if (getenv("AETHER_TRACE")) printf("  %s at %.1f,%.1f tile %d,%d after %.1f s, %d cores, cost %.0f\n", sim.fate == ROLLING ? "stuck" : sim.fate == WON ? "won" : "lost", sim.x, sim.y, floor_div(sim.x), floor_div(sim.y), sim.ticks * DT, sim.cores, cost_here());
    if (sim.fate == WON) return sim.ticks * DT;
  }
  return -1;
}

// ---- The level file ----

static void check_levels(void) {
  const char *title;
  for (int n = 0; n <= LEVELS; n++) {
    load_level(n);
    char name[24], tip[48];
    copy_line(name, sizeof name, level.name);
    int starts_seen = 0, portals = 0, cores = 0, cols, rows, warps = 0;
    const char *p = find_map(find_level("level", n, &title), &cols, &rows);
    assert(cols >= 20 && rows >= 15 && cols * rows <= MAX_TILES && level.things <= MAX_THINGS);
    for (; row_length(p); p = next_line(p)) {
      assert(row_length(p) == cols);
      for (int c = 0; c < cols; c++) {
        assert(strchr("#._PGCIxO^v<>udlr-|+12BRQ", p[c]));
        starts_seen += p[c] == 'P', portals += p[c] == 'G', cores += p[c] == 'C';
      }
    }
    for (int i = 0; i < level.things; i++) {
      const thing_t *t = &world.thing[i];
      warps += t->kind == WARP;
      assert(inside(t->c, t->r) && inside(t->c2, t->r2) && (t->kind != SAW || t->a > 0) && (t->kind != LASER || t->c == t->c2 || t->r == t->r2));
    }
    assert(starts_seen == 1 && portals == 1 && cores == 3 && level.gold > 0 && warps <= 1);
    if (!n) continue;
    assert(strlen(name) <= 14 && level.tip);
    copy_line(tip, sizeof tip, level.tip);
    for (const char *s = tip; *s; s++) {
      bool known = *s == ' ';
      for (int i = 0; i < (int)(sizeof glyphs / sizeof *glyphs); i++) known |= glyphs[i].c == *s;
      assert(known);
    }
    assert(strlen(tip) < 48 && text_width(tip, 1) < LCD_W - 24);
  }
  assert(!find_level("level", LEVELS + 1, &title));
  assert(count_rooms() >= 8);
  for (int n = 0; n < count_rooms(); n++) {
    int cols, rows;
    const char *p = find_map(find_level("room", n, &title), &cols, &rows);
    assert(cols == 20 && rows == ROOM_ROWS);
    for (int r = 0; r < rows; r++, p = next_line(p)) assert(row_length(p) == 20 && ((r && r < 9) || !memcmp(p, "#######......#######", 20)));
  }
}

// ---- The physics ----

// A bare 20x15 room to put things into.
static void lab(const char *rows[], int count) {
  load_level(1);
  level.things = 0;
  for (int i = 0; i < 300; i++) sim.tile[i] = i % 20 == 0 || i % 20 == 19 || i < 20 || i >= 280 ? '#' : '.';
  for (int r = 0; r < count; r++) memcpy(&sim.tile[(r + 5) * 20 + 1], rows[r], strlen(rows[r]));
}
static void put(float x, float y, float vx, float vy) { sim.x = x, sim.y = y, sim.vx = vx, sim.vy = vy; }
static void steps(int n, float ax, float ay, bool brake) { while (n--) step(ax, ay, brake, false); }

static void test_physics(void) {
  // Rolling along a wall while pressed against it is as fast as rolling freely: no seam catches the orb.
  lab(0, 0);
  put(40, 100, 0, 0), steps(120, 1, 0, false);
  float free_x = sim.x;
  put(40, 16 + R, 0, 0), steps(120, 1, -1, false);
  assert(fabsf(sim.x - free_x) < 0.5f && fabsf(sim.y - 16 - R) < 0.1f);

  // A wall gives back a third of the speed, a bumper more than it got.
  put(280, 100, 200, 0);
  while (sim.vx > 0) step(0, 0, false, false);
  assert(-sim.vx > 55 && -sim.vx < 75);
  lab((const char *[]){"........O"}, 1);
  put(100, middle(5), 150, 0);
  while (sim.vx > 0) step(0, 0, false, false);
  assert(-sim.vx > 200 && sim.events & BUMPED);

  // Teetering: an overhang pulls outwards, but tilting back saves the orb. Without that it falls.
  for (int save_it = 0; save_it < 2; save_it++) {
    lab((const char *[]){"........__________", "........__________", "........__________"}, 3);
    put(141, middle(6), 0, 0);
    int from = sim.ticks;
    step(0, 0, false, false);
    assert(sim.on_edge && sim.fate == ROLLING);
    while (sim.fate == ROLLING && sim.on_edge && sim.ticks < from + 600) step(save_it && sim.ticks > from + 18 ? -1 : 0, 0, false, false);
    assert((sim.fate == ROLLING) == save_it && sim.ticks - from > 18);
  }
  // A hop clears one tile of void; without it the orb is lost. Trying again takes less than half a second.
  for (int hop = 0; hop < 2; hop++) {
    lab((const char *[]){"........_.........", "........_.........", "........_........."}, 3);
    put(126, middle(6), 110, 0);
    for (int i = 0; i < 90 && sim.fate != BURST; i++) step(0, 0, false, hop && !i);
    assert((sim.fate == ROLLING && sim.x > 165) == hop);
  }
  assert(FALL_TIME + BURST_TIME < 0.5f);

  // The brake stops the orb on the floor, holds it on a belt and against a slope, and is weak on ice.
  lab(0, 0);
  put(40, 100, 200, 0), steps(60, 0, 0, true);
  float stop = sim.x - 40;
  assert(sim.vx == 0 && stop < 30);
  steps(120, 0.5f, 0, true);
  assert(sim.x - 40 - stop < 1);
  lab((const char *[]){">>>>>>>>>>>>>>>>>>"}, 1);
  put(40, middle(5), 0, 0), steps(120, 0, 0, true);
  assert(fabsf(sim.x - 40) < 1);
  steps(120, 0, 0, false);
  assert(sim.vx > 60);
  lab((const char *[]){"IIIIIIIIIIIIIIIIII"}, 1);
  put(40, middle(5), 100, 0), steps(60, 0, 0, true);
  assert(sim.vx > 30 && sim.vx < 50);

  // Glass holds for 0.7 s and comes back.
  lab((const char *[]){"xxxxxxxxxxxxxxxxxx"}, 1);
  put(100, middle(5), 0, 0), steps(80, 0, 0, false);
  assert(sim.fate == ROLLING);
  steps(10, 0, 0, false);
  assert(sim.fate == FALLING);
  steps(400, 0, 0, false);
  assert(!sim.glass[5 * 20 + 6]);

  // A narrow bridge carries the orb down its middle, without pulling it aside.
  lab((const char *[]){"____________", "------------", "____________"}, 3);
  put(20, middle(6), 100, 0), steps(200, 0, 0, false);
  assert(sim.fate == ROLLING && fabsf(sim.y - middle(6)) < 0.01f);

  // Warps keep the velocity and do not send the orb back.
  lab(0, 0);
  level.things = 1;
  world.thing[0] = (thing_t){.kind = WARP, .c = 5, .r = 3, .c2 = 10, .r2 = 10};
  put(60, middle(3), 150, 0), steps(60, 0, 0, false);
  assert(sim.y == middle(10) && sim.x > middle(10) && sim.vx > 80);

  // A block under the orb waits; plates swap the colours each time they are entered.
  lab((const char *[]){"1RR"}, 1);
  put(24, middle(5), 60, 0), steps(40, 0.3f, 0, false);
  assert(sim.swapped && !sim.orange_up == (touches('R') != 0));
  put(200, 200, 0, 0), steps(2, 0, 0, false);
  assert(sim.orange_up && !sim.blue_up);

  // Shaking wildly never pushes the orb into a wall or out of the level.
  for (int n = 1; n <= LEVELS; n++) {
    load_level(n);
    float ax = 0, ay = 0;
    for (int i = 0; i < 40000; i++) {
      if (i % 40 == 0) ax = rnd(300) / 100.0f - 1.5f, ay = rnd(300) / 100.0f - 1.5f;
      step(ax, ay, false, i % 150 == 0);
      if (sim.fate != ROLLING) { restart(); continue; }
      assert(!solid(tile_at(floor_div(sim.x), floor_div(sim.y))) || touches('B') || touches('R'));
      assert(inside(floor_div(sim.x), floor_div(sim.y)) || tile_at(floor_div(sim.x), floor_div(sim.y)) == '_');
    }
  }
}

// ---- Playing ----

static bool test_level(int n) {
  char name[24];
  int lost, lost_all;
  rng = n; // the same game in every run of the tests
  load_level(n);
  copy_line(name, sizeof name, level.name);
  float quick = autoplay(false, &lost), all = autoplay(true, &lost_all);
  printf("aether %d-%d %-15s %5.1f s (%d lost), with cores %5.1f s (%d lost), gold %.1f s\n", level.sector + 1, (n - 1) % 6 + 1, name, quick, lost, all, lost_all, level.gold / 100.0f);
  return quick > 0 && all > 0 && fminf(quick, all) * 1.25f < level.gold / 100.0f;
}

static void test_levels(void) { // each sector's six at the same time, in processes of their own
  int failed = 0;
  for (int n = 1; n <= LEVELS; n++) {
    fflush(stdout);
    pid_t child = fork();
    assert(child >= 0);
    if (!child) _exit(!test_level(n));
    if (n % PER_SECTOR) continue;
    for (int i = 0, status; i < PER_SECTOR; i++) {
      assert(wait(&status) > 0);
      failed += status != 0;
    }
  }
  assert(!failed);
}

// Endless: aims for the opening above, by the same look ahead.
static void test_endless(void) {
  rng = 1;
  int total = 0, best = 0;
  for (int run = 0; run < 10; run++) {
    start_endless();
    memset(&plan, 0, sizeof plan);
    while (sim.fate == ROLLING && level.room < 40) {
      aim_camera(1);
      while (level.top * TILE > cam_y - 2 * TILE) add_room();
      for (int r = level.top; r < level.top + level.rows && r < ROOM_ROWS; r++)
        for (int c = 0; c < 20; c++) assert(tile_at(c, r));
      make_plan(-1, climb_left);
      carry_on();
      count_rooms_passed();
    }
    total += level.room;
    if (level.room > best) best = level.room;
  }
  printf("aether endless: %.1f rooms on average, %d at most\n", total / 10.0f, best);
  assert(total >= 50);
}

// ---- Screens ----

static void shot(const char *name) {
  char path[48];
  snprintf(path, sizeof path, "build/aether_%s.ppm", name);
  lcd_flush();
  save(path);
}

static void test_pictures(void) {
  char name[16];
  for (int n = 1; n <= LEVELS; n++) {
    load_level(n);
    tip_left = n % 2 ? 4 : 0;
    now_s = 1.3f;
    draw_scene();
    draw_hud();
    snprintf(name, sizeof name, "level%d", n);
    shot(name);
  }
  load_level(1);
  for (int i = 0; i < 45; i++) advance(0.8f, 0.6f, false, i == 38, 2, 0.02f);
  draw_scene(), draw_hud(), shot("hop");
  load_level(16);
  for (int i = 0; i < 15; i++) advance(0, 0.9f, i > 11, false, 2, 0.02f);
  draw_scene(), draw_hud(), shot("brake");
  load_level(3);
  put(middle(6) + 7, middle(3), 30, 0);
  advance(0, 0, false, false, 20, 0.02f);
  for (int i = 0; i < 20 && sim.fate != BURST; i++) advance(0.5f, 0, false, false, 2, 0.02f);
  advance(0, 0, false, false, 4, 0.04f);
  draw_scene(), draw_hud(), shot("burst");
  for (int n = 1; n <= 7; n += 5) { // how much of the screen is sent: one that fits, one that scrolls
    uint32_t sent = 0;
    load_level(n == 1 ? 1 : 6);
    if (n > 1) put(80, 80, 200, 0);
    for (int i = 0; i < 50; i++) {
      advance(1, 0, false, false, 3, 0.025f);
      draw_scene(), draw_hud(), lcd_flush();
      if (!i) sent = pixels_sent;
    }
    printf("aether level %d: %d%% of the screen sent per frame while rolling\n", level.number, (int)((pixels_sent - sent) / 49 * 100 / (LCD_W * LCD_H)));
  }
  rng = 5;
  start_endless();
  for (int i = 0; i < 40; i++) advance(0.1f, -0.5f, false, false, 2, 0.02f);
  sim.void_y = sim.y + 60;
  draw_scene(), draw_hud(), shot("endless");
}

// Presses a list of buttons, one every 200 ms; lower case takes a picture first.
static const char *script;
static int shots;
static uint8_t press_script(void) {
  static uint32_t last;
  if (ms - last < 200) return 0;
  last = ms;
  if (!*script) return BTN_MENU;
  char c = *script++;
  if (c == '*') {
    char name[24];
    snprintf(name, sizeof name, "screen%d", ++shots);
    shot(name);
    return 0;
  }
  return c == 'M' ? BTN_MENU : c == 'U' ? BTN_UP : c == 'D' ? BTN_DOWN : c == 'L' ? BTN_LEFT : c == 'R' ? BTN_RIGHT : 0;
}

static uint8_t press_held(void) { return held_now; }

static void test_buttons(void) { // UP hops, RIGHT brakes, the others do neither
  pilot = press_held;
  dpad = false;
  for (int i = 0; i < 5; i++) {
    held_now = 1 << i;
    frame();
    assert(in.hop == (held_now == BTN_UP) && in.brake == (held_now == BTN_RIGHT) && in.pause == (held_now == BTN_MENU));
  }
  held_now = 0;
  pilot = 0;
  load_level(1);
  for (int steer = 0; steer < 2; steer++) { // while playing, a label above every button that does something
    dpad = steer;
    draw_scene(), draw_hud();
    for (int i = 0; i < 5; i++) assert((fb[225][36 + i * 62] == RGB(0x56, 0x66, 0x80)) == (steer || (i != 2 && i != 3)));
    shot(steer ? "keys_steer" : "keys_tilt");
  }
  dpad = false;
}

static void test_screens(void) {
  for (int i = 0; i < 26; i++) save_store(SAVE_ORB + i, 0);
  script = "....*DR*DR*MUU" "R*M*R...*M*DR...MUUR*L...";
  pilot = press_script;
  aether_run();
  pilot = 0;
  assert(save_load(SAVE_ORB_SETTINGS) >> 18 == 1);

  pilot = press_script; // the pause menu's last entry leaves the game at once, from a level and from Endless
  script = "..RM.....*..M.U*R!";
  aether_run();
  assert(!strcmp(script, "!"));
  save_store(SAVE_ORB + PER_SECTOR - 1, 8000);
  script = "..DR.......M.UR!";
  aether_run();
  assert(!strcmp(script, "!"));
  save_store(SAVE_ORB + PER_SECTOR - 1, 0);
  pilot = 0;

  load_saved();
  load_level(1);
  sim.cores = 3;
  assert(finish_level(1, 1600, 2) == CLEARED && finish_level(1, 1700, 3) == (CLEARED | ALL_CORES) && best_time(1) == 1600);
  assert(finish_level(1, 1482, 0) == (CLEARED | GOLD_TIME) && star_count(1) == 3 && best_time(1) == 1482);
  records[1] = 0;
  load_saved();
  assert(best_time(1) == 1482 && star_count(1) == 3 && is_open(2) && !is_open(3));
  script = "........*R";
  pilot = press_script;
  draw_scene();
  assert(result_screen(1482, 7, 1524) == NEXT);
  level.endless = true, level.room = 9;
  script = "....*L";
  assert(gauntlet_over(4) == LEAVE);
  pilot = 0;
  for (int i = 0; i < 26; i++) save_store(SAVE_ORB + i, 0);
}

void test_aether(void) {
  rng = 1;
  check_levels();
  test_physics();
  test_pictures();
  test_buttons();
  test_screens();
  test_endless();
  test_levels();
}
