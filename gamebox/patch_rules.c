// Patch Night: score, incidents, Packet Storm and everything else that decides what the ball's hits are worth.
#include "badge.h"
#include "games.h"
#include "patch.h"
#include "patch_table.h"
#include "patch_tuning.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define LONG_AGO 100000
#define ALL_SHOTS ((1 << SHOTS) - 1)
#define ALL_CLOSED ((1 << INCIDENTS) - 1)

const char *const rank_names[6] = {"INTERN", "HELP DESK", "SOC ANALYST", "INCIDENT RESPONDER", "THREAT HUNTER", "CISO"};
const char *const incident_names[INCIDENTS] = {"PHISHING", "BOTNET", "WORM", "DATA LEAK"};
const char *const combo_names[5] = {"-", "SYN", "SYN-ACK", "ACK", "ESTABLISHED"};
static const char *const shot_names[SHOTS] = {"VPN", "UPLINK", "CORE", "DOWNLINK", "BACKBONE"};
static const char *const secured[INCIDENTS] = {"MAIL SECURED", "WEB SECURED", "LAN SECURED", "DATA SECURED"};
static const char *const tips[INCIDENTS][2] = { // at most 33 characters
  {"CHECK THE SENDER BEFORE YOU CLICK", "REPORT PHISHING, DO NOT DELETE IT"},
  {"CHANGE EVERY DEFAULT PASSWORD", "PATCH WHAT FACES THE INTERNET"},
  {"SPLIT NETWORKS: STOP WORMS", "PATCH FAST: WORMS DO"},
  {"WATCH WHAT LEAVES YOUR NETWORK", "TEST RESTORES, NOT JUST BACKUPS"},
};

int rank_of(int score) {
  static const int from[6] = {0, 250000, 1000000, 3000000, 7000000, 15000000};
  int rank = 5;
  while (score < from[rank]) rank--;
  return rank;
}

static void add(game_t *g, int points) {
  g->score += points;
  if (g->score > 999999999) g->score = 999999999; // nine digits fit
}

// A callout replaces another unless that one matters more.
static void say(game_t *g, int rank, int colour, int ms, const char *text, const char *more) {
  if (g->say_ms > 0 && rank < g->say_rank) return;
  snprintf(g->say, sizeof g->say, "%s", text);
  snprintf(g->say_more, sizeof g->say_more, "%s", more);
  g->say_rank = rank, g->say_colour = colour, g->say_ms = ms;
}

static void say_points(game_t *g, int rank, int colour, const char *text, int points) {
  char more[16];
  if (points >= 1000000) snprintf(more, sizeof more, "+%d,%03d,%03d", points / 1000000, points / 1000 % 1000, points % 1000);
  else if (points >= 1000) snprintf(more, sizeof more, "+%d,%03d", points / 1000, points % 1000);
  else snprintf(more, sizeof more, "+%d", points);
  say(g, rank, colour, SAY_TIME, text, more);
}

int incident_goal(int i) { return (const int[]){3, BOTNET_HITS, 3, 4}[i]; }

int incident_time(const game_t *g) {
  int ms = INCIDENT_TIME - g->zero_won * INCIDENT_LESS;
  return ms < INCIDENT_LEAST ? INCIDENT_LEAST : ms;
}

uint8_t shots_lit(const game_t *g) {
  uint8_t lit = g->combo_shot >= 0 ? 1 << g->combo_shot : 0;
  if (g->sim.core_open) lit |= 1 << CORE_SHOT;
  if (g->zero) {
    for (int i = 0; i < SHOTS; i++) if (g->zero_hits[i] < 2) lit |= 1 << i;
    return lit;
  }
  if (g->storm) lit |= g->lit | g->super_lit << CORE_SHOT;
  if (g->incident == PHISHING || g->incident == WORM) lit |= 1 << g->mark;
  if (g->incident == BOTNET) lit |= 1 << UPLINK | 1 << DOWNLINK;
  if (g->incident == EXFILTRATION) lit |= g->last_orbit == VPN ? 1 << BACKBONE : g->last_orbit == BACKBONE ? 1 << VPN : 1 << VPN | 1 << BACKBONE;
  return lit;
}

static void serve(game_t *g, int balls) {
  g->serve += balls;
  if (g->serve_ms <= 0) g->serve_ms = 500;
}

static void new_ball(game_t *g) {
  g->mode = PLAYING;
  g->majors = g->combo = g->combo_ms = g->alerts = 0;
  g->combo_shot = -1;
  g->tilt = 0;
  g->pulse = true;
  g->played = g->charging = false;
  g->meter = 0;
  g->save_ms = SAVE_TIME;
  g->ball_ms = 0;
  g->skill = rnd(3);
  g->super_skill = false;
  sim_reset(&g->sim, false);
  sim_serve(&g->sim, false);
}

void game_start(game_t *g) {
  memset(g, 0, sizeof *g);
  g->number = g->uptime = 1;
  g->kickback = true;
  g->incident = -1;
  g->lock_need = LOCK_FIRST;
  g->since_jackpot = g->since_alert = g->since_orbit = g->since_leak = g->since_closed = g->since_crack = g->since_pulse = LONG_AGO;
  new_ball(g);
}

static void rollback(game_t *g, const char *why) {
  serve(g, 1);
  say(g, 2, GOOD, SAY_TIME, why, "BALL RETURNED");
}

static void jackpot(game_t *g, const char *name, int points, int freeze) {
  add(g, points);
  say_points(g, 5, PRIZE, name, points);
  g->since_jackpot = 0;
  g->freeze = freeze;
}

// ---- Incidents ----

static void start_incident(game_t *g, int incident) {
  static const char *const goals[INCIDENTS] = {"HIT THE FAKE MESSAGE", "HIT THE SERVERS", "HIT THE WORM", "ORBITS: LEFT, RIGHT, LEFT..."};
  g->mode = PLAYING;
  g->incident = incident;
  g->left_ms = incident_time(g);
  g->mark = rnd(SHOTS);
  g->worm_ms = WORM_TIME;
  g->last_orbit = -1;
  g->terminal = false;
  say(g, 4, AMBER, 1500, incident_names[incident], goals[incident]);
}

static void choose_incident(game_t *g) {
  int open[INCIDENTS], n = 0;
  for (int i = 0; i < INCIDENTS; i++) if (!(g->closed >> i & 1)) open[n++] = i;
  if (!n) return;
  if (n == 1) { start_incident(g, open[0]); return; }
  int first = rnd(n);
  g->offer[0] = open[first];
  g->offer[1] = open[(first + 1) % n];
  g->mode = CHOOSING;
  g->mode_ms = CHOOSE_TIME;
}

static bool zero_ready(const game_t *g) { return g->closed == ALL_CLOSED && g->storm_done; }

static void close_incident(game_t *g) {
  int i = g->incident;
  g->closed |= 1 << i;
  g->closed_total++;
  g->progress[i] = 0;
  g->incident = -1;
  g->kickback = true;
  add(g, P_INCIDENT);
  say(g, 6, GOOD, TIP_TIME, secured[i], tips[i][g->zero_won % 2]);
  g->last_closed = i;
  g->since_closed = 0;
  int closed = __builtin_popcount(g->closed);
  if (closed == 2) g->extra_lit = true;
  if (closed == 3) g->sandbox_wait = TIP_TIME;
  if (zero_ready(g)) g->zero_lit = true;
}

static void progress(game_t *g, int by) {
  int i = g->incident, goal = incident_goal(i);
  char text[16];
  g->progress[i] += by;
  if (g->progress[i] >= goal) { close_incident(g); return; }
  snprintf(text, sizeof text, "%d OF %d", g->progress[i] % 100, goal % 100);
  if (i != BOTNET || g->progress[i] % 5 == 0) say(g, 3, AMBER, SAY_TIME, text, i == PHISHING ? "REPORTED" : i == WORM ? "CAUGHT" : i == BOTNET ? "BOTS OFFLINE" : "STREAM CUT");
}

// ---- Shots ----

static void start_storm(game_t *g) {
  g->storm = true;
  g->lit = ALL_SHOTS;
  g->super_lit = false;
  g->sim.core_open = false;
  g->lock_need = LOCK_LATER;
  g->lock_hits = 0;
  if (g->save_ms < SAVE_TIME) g->save_ms = SAVE_TIME;
  serve(g, 2);
  g->serve_ms = CORE_HOLD * 1000;
  say(g, 6, PRIZE, 1500, "PACKET STORM", "ALL SHOTS PAY A JACKPOT");
}

static void start_zero(game_t *g) {
  g->zero = true;
  g->zero_lit = g->terminal = false;
  g->zero_ms = ZERO_TIME;
  g->incident = -1;
  memset(g->zero_hits, 0, sizeof g->zero_hits);
  serve(g, 3 - sim_balls(&g->sim) - g->serve);
  say(g, 6, BAD, 1800, "ZERO DAY", "HIT EVERY SHOT TWICE");
}

static void zero_shot(game_t *g, int shot) {
  if (g->zero_hits[shot] >= 2) return;
  g->zero_hits[shot]++;
  int hits = 0;
  for (int i = 0; i < SHOTS; i++) hits += g->zero_hits[i];
  if (hits < 2 * SHOTS) { jackpot(g, shot_names[shot], P_ZERO_SHOT, 40); return; }
  add(g, P_ZERO_SHOT);
  jackpot(g, "CONTAINED", P_ZERO_WIN, 80);
  g->zero = false;
  g->zero_won++;
  g->closed = 0; // the network resets, harder
  g->storm_done = false;
  g->storm = sim_balls(&g->sim) + g->serve > 1;
  g->lit = ALL_SHOTS;
  g->super_lit = false;
}

static void major_shot(game_t *g, int shot) {
  static const int worth[5] = {0, 1, 2, 3, 5};
  int points = shot == UPLINK || shot == DOWNLINK ? P_RAMP : P_ORBIT;
  g->majors++;
  g->combo = g->combo_ms <= 0 ? 1 : g->combo < 4 ? g->combo + 1 : 4;
  g->combo_ms = COMBO_TIME;
  g->combo_shot = shot == UPLINK ? DOWNLINK : shot == DOWNLINK ? UPLINK : shot == VPN ? DOWNLINK : shot == BACKBONE ? UPLINK : -1;
  if (g->combo > g->best_combo) g->best_combo = g->combo;
  if (shot != CORE_SHOT) {
    add(g, points * worth[g->combo]);
    if (g->combo > 1) {
      char more[24];
      snprintf(more, sizeof more, "%dX NOW: %s", worth[g->combo], shot_names[g->combo_shot]);
      say(g, 2, GOOD, SAY_TIME, combo_names[g->combo], more);
    } else say_points(g, 1, GOOD, shot_names[shot], points);
  } else add(g, P_CORE);

  if (g->zero) zero_shot(g, shot);
  else if (g->storm) {
    if (g->super_lit && shot == CORE_SHOT) {
      g->super_lit = false;
      g->lit = ALL_SHOTS;
      jackpot(g, "SUPER JACKPOT", P_SUPER, 80);
    } else if (g->lit >> shot & 1) {
      g->lit &= ~(1 << shot);
      if (!g->lit) g->super_lit = true;
      jackpot(g, "JACKPOT", P_JACKPOT, 40);
    }
  }
  bool orbit = shot == VPN || shot == BACKBONE;
  if (g->incident == PHISHING || g->incident == WORM) {
    if (shot == g->mark) {
      g->mark = (shot + 1 + rnd(SHOTS - 1)) % SHOTS;
      g->worm_ms = WORM_TIME;
      progress(g, 1);
    }
  } else if (g->incident == EXFILTRATION && orbit && shot != g->last_orbit) {
    g->last_orbit = shot;
    progress(g, 1);
  } else if (g->incident == BOTNET && (shot == UPLINK || shot == DOWNLINK)) progress(g, BOTNET_RAMP);
}

static void core_hit(game_t *g) {
  major_shot(g, CORE_SHOT);
  if (g->storm || g->zero || g->sim.core_open) return;
  g->lock_hits++;
  if (g->lock_hits < g->lock_need) {
    char more[34];
    snprintf(more, sizeof more, "%d OF %d", g->lock_hits, g->lock_need);
    say(g, 3, BAD, SAY_TIME, "LOCK DAMAGED", more);
    return;
  }
  g->sim.core_open = true;
  g->since_crack = 0;
  g->freeze = 1000;
  say(g, 6, PLAIN, 1500, "LOCK CRACKED", "SHOOT THE OPEN CORE");
}

static void terminal_shot(game_t *g) {
  if (g->extra_lit) {
    g->extra_lit = false;
    g->extra++;
    say(g, 5, PRIZE, 1500, "EXTRA BALL", "ON CALL A LITTLE LONGER");
  }
  if (g->zero || g->storm) return;
  if (g->zero_lit) start_zero(g);
  else if (g->terminal && g->incident < 0) choose_incident(g);
}

static void drained(game_t *g) {
  int left = sim_balls(&g->sim) + g->serve;
  if (g->mode == PANIC) return;
  if (g->zero) { serve(g, 1); return; }
  if (g->save_ms > -SAVE_GRACE) { rollback(g, "ROLLBACK"); return; }
  if (left == 1 && g->storm) {
    g->storm = false;
    g->storm_done = true;
    g->lit = 0;
    g->super_lit = false;
    if (zero_ready(g)) g->zero_lit = true;
    say(g, 3, GOOD, SAY_TIME, "STORM OVER", "CORE RESTORED");
  }
  if (left) return;
  if (g->ball_ms < MERCY_TIME && !g->majors && !g->mercy_used) {
    g->mercy_used = true;
    rollback(g, "MERCY");
    return;
  }
  g->mode = BONUS;
  g->mode_ms = BONUS_TIME;
  g->bonus = P_BONUS * g->majors * g->uptime;
  add(g, g->bonus);
  g->say_ms = 0;
}

static void next_ball(game_t *g) {
  uint8_t patches = g->sim.patches; // these stay as they are
  bool open = g->sim.core_open;
  if (g->extra) g->extra--;
  else if (++g->number > BALLS) { g->number = BALLS; g->mode = OVER; return; }
  new_ball(g);
  g->sim.patches = patches;
  g->sim.core_open = open;
}

static void on_event(game_t *g, const event_t *e) {
  switch (e->what) {
  case LAUNCHED:
    if (!g->played) g->level_x = g->slow_x;
    g->played = true;
    break;
  case SLING: add(g, P_SLING); break;
  case SPIN: add(g, P_SPIN); break;
  case BUMPER:
    add(g, P_BUMPER);
    g->bumper_ms = 1000;
    if (g->incident == BOTNET) progress(g, 1);
    break;
  case LANE:
    add(g, P_TARGET);
    if (g->skill >= 0) {
      if (e->which == g->skill) {
        add(g, g->super_skill ? P_SUPER_SKILL : P_SKILL);
        say_points(g, 4, GOOD, g->super_skill ? "SUPER SKILL" : "SKILL SHOT", g->super_skill ? P_SUPER_SKILL : P_SKILL);
      }
      g->skill = -1;
    }
    g->letters |= 1 << e->which;
    if (g->letters == 7) {
      g->letters = 0;
      if (g->uptime < 5) g->uptime++;
      g->pulse = true;
      add(g, P_SET);
      char more[34];
      snprintf(more, sizeof more, "UPTIME X%d", g->uptime);
      say(g, 3, GOOD, SAY_TIME, "C-I-A", more);
    }
    break;
  case HONEY:
    add(g, e->which == g->honey ? 5 * P_TARGET : P_TARGET);
    if (e->which == g->honey) {
      g->honey = !g->honey;
      say_points(g, 1, AMBER, "HONEYPOT", 5 * P_TARGET);
    }
    break;
  case PATCH:
    add(g, P_TARGET);
    if (g->sim.patches == 7) {
      add(g, P_SET);
      g->sim.patches = 0;
      if (g->closed != ALL_CLOSED) {
        g->terminal = true;
        say(g, 3, GOOD, SAY_TIME, "PATCHED", "TERMINAL IS LIT");
      } else {
        if (zero_ready(g) && !g->zero) g->zero_lit = true;
        say_points(g, 2, GOOD, "PATCHED", P_SET);
      }
    }
    break;
  case ORBIT:
    g->since_orbit = 0;
    g->orbit_side = e->which;
    major_shot(g, e->which ? BACKBONE : VPN);
    break;
  case RAMP: major_shot(g, e->which ? DOWNLINK : UPLINK); break;
  case CORE: core_hit(g); break;
  case CORE_IN: major_shot(g, CORE_SHOT); start_storm(g); break;
  case SCOOP: terminal_shot(g); break;
  case OUTLANE:
    g->since_leak = 0;
    g->leak_side = e->which;
    if (!e->which && g->kickback && g->mode == PLAYING) {
      g->kickback = false;
      g->sim.ball[e->ball].vx = 0;
      g->sim.ball[e->ball].vy = -KICKBACK;
      say(g, 3, GOOD, SAY_TIME, "RESTORED", "BACKUP KICKBACK");
    }
    break;
  case DRAIN: drained(g); break;
  case UNSTUCK: break;
  }
}

// ---- Nudge and lean ----

static void feel(game_t *g, const input_t *in, int ms) {
  g->nudge_x = g->nudge_y = 0;
  g->tilt = fmaxf(0, g->tilt - TILT_DRAIN * ms / 1000);
  g->nudge_ms -= ms;
  g->edge_ms -= ms;
  g->sim.lean = 0;
  if (!in->has_tilt) return;
  float x = (in->right - g->slow_x) * 1000, y = (in->down - g->slow_y) * 1000, jolt = sqrtf(x * x + y * y);
  float follow = 1 - expf(-6.2832f * 4 * ms / 1000); // a low pass at 4 Hz
  g->slow_x += (in->right - g->slow_x) * follow;
  g->slow_y += (in->down - g->slow_y) * follow;
  if (g->mode != PLAYING || !g->played) return; // before the launch the badge may move freely
  if (in->lean) g->sim.lean = fmaxf(-LEAN_MAX, fminf(LEAN_MAX, (g->slow_x - g->level_x) * LEAN_GAIN));
  float limit = (g->edge_ms > 0 ? JOLT_BUTTON : JOLT) * (const float[]){1.4f, 1, 0.75f}[in->sensitivity];
  if (jolt < limit || g->nudge_ms > 0) return;
  g->nudge_ms = NUDGE_REST_MS;
  float speed = fmaxf(NUDGE_MIN, fminf(NUDGE_MAX, jolt * NUDGE_SPEED));
  g->nudge_x = x / jolt, g->nudge_y = y / jolt;
  for (int i = 0; i < 3; i++) {
    ball_t *b = &g->sim.ball[i];
    if (b->state == LIVE) b->vx += g->nudge_x * speed, b->vy += g->nudge_y * speed;
  }
  g->tilt += fmaxf(TILT_MIN, fminf(TILT_MAX, jolt * TILT_MIN / JOLT));
  if (g->tilt < 100) return;
  g->tilt = 50;
  g->since_alert = 0;
  if (++g->alerts < ALERTS) { say(g, 7, AMBER, 1200, "IDS ALERT", g->alerts == ALERTS - 1 ? "LAST WARNING" : "STOP SHAKING"); return; }
  g->mode = PANIC;
  g->mode_ms = 0;
  g->serve = 0;
  g->storm = g->zero = false;
  g->lit = 0;
  g->super_lit = false;
  g->say_ms = 0;
  g->zero_lit = zero_ready(g);
}

// ---- Time ----

static void on_press(game_t *g, uint8_t pressed, uint8_t left, uint8_t right) {
  if (g->mode == CHOOSING && g->mode_ms < CHOOSE_TIME - 300) {
    if (pressed & left) start_incident(g, g->offer[0]);
    else if (pressed & (right | BTN_RIGHT)) start_incident(g, g->offer[1]);
    return;
  }
  if (g->mode == BONUS && pressed & (left | right | BTN_RIGHT)) g->mode_ms = 0;
  if (g->mode != PLAYING) return;
  if (pressed & left) g->letters = (g->letters >> 1 | g->letters << 2) & 7;
  if (pressed & right) g->letters = (g->letters << 1 | g->letters >> 2) & 7;
  if (!(pressed & BTN_DOWN)) return;
  for (int i = 0; i < 3; i++)
    if (g->sim.ball[i].state == WAITING && !g->sim.ball[i].automatic) { g->charging = true; g->meter = 0; return; }
  if (!g->pulse || !g->played) return;
  g->pulse = false;
  g->since_pulse = 0;
  say(g, 2, GOOD, SAY_TIME, "IPS PULSE", "");
  for (int i = 0; i < 3; i++) {
    ball_t *b = &g->sim.ball[i];
    if (b->state == LIVE && b->y > PULSE_BELOW && b->x < LANE_X) b->vy = -PULSE_SPEED;
  }
}

static void launches(game_t *g, int ms, bool down) {
  for (int i = 0; i < 3; i++) {
    ball_t *b = &g->sim.ball[i];
    if (b->state != WAITING) continue;
    if (b->automatic) {
      if ((b->hold += ms / 1000.0f) > 0.4f) b->hold = 0, sim_launch(b, 0.3f + rnd(40) / 100.0f);
    } else if (g->charging) {
      g->meter = fminf(1, g->meter + ms / 1000.0f / METER_TIME);
      if (!down) { g->charging = false; sim_launch(b, g->meter); }
    }
  }
  if (g->serve <= 0 || (g->serve_ms -= ms) > 0) return;
  g->serve_ms = 300; // also until the lane is free
  if (sim_serve(&g->sim, true) >= 0) g->serve--;
}

static void clocks(game_t *g, int ms) {
  if (!g->played) return;
  g->ball_ms += ms;
  if (g->save_ms > -SAVE_GRACE) g->save_ms -= ms;
  if (g->combo_ms > 0 && (g->combo_ms -= ms) <= 0) g->combo = 0, g->combo_shot = -1;
  if (g->bumper_ms > 0) g->bumper_ms -= ms;
  if (g->zero && (g->zero_ms -= ms) <= 0) {
    g->zero = false; // the targets light it again
    g->storm = sim_balls(&g->sim) + g->serve > 1;
    g->lit = g->storm ? ALL_SHOTS : 0;
    say(g, 6, BAD, 1500, "BREACHED", "PATCH TARGETS: TRY AGAIN");
  }
  if (g->incident < 0) return;
  bool rolling = false;
  for (int i = 0; i < 3; i++) rolling |= g->sim.ball[i].state >= LIVE && g->sim.ball[i].state <= RAIL_R && g->sim.ball[i].x < LANE_X;
  if (rolling && g->bumper_ms <= 0) g->left_ms -= ms;
  if (g->incident == WORM && (g->worm_ms -= ms) <= 0) {
    g->worm_ms = WORM_TIME;
    g->mark = (g->mark + (rnd(2) ? 1 : SHOTS - 1)) % SHOTS;
  }
  if (g->left_ms > 0) return;
  g->progress[g->incident] /= 2;
  g->incident = -1;
  say(g, 3, BAD, 1200, "TIME IS UP", "HALF THE PROGRESS IS KEPT");
}

static void start_sandbox(game_t *g) {
  g->mode = SANDBOX;
  g->mode_ms = SANDBOX_TIME;
  sim_reset(&g->sandbox, true);
}

static void sandbox_ball(sim_t *s) {
  if (!sim_balls(s)) s->ball[0] = (ball_t){.x = 40 + rnd(60), .y = 150, .vy = 20, .state = LIVE};
}

static void end_sandbox(game_t *g, bool won) {
  g->mode = PLAYING;
  if (won) jackpot(g, "ALL CLEAN", P_SANDBOX, 80);
  else say(g, 3, PLAIN, 1200, "TIME IS UP", "BACK TO THE TABLE");
}

void game_tick(game_t *g, const input_t *in, int ms) {
  if (ms > MAX_MS) ms = MAX_MS;
  int *const ages[] = {&g->since_jackpot, &g->since_alert, &g->since_orbit, &g->since_leak, &g->since_closed, &g->since_crack, &g->since_pulse};
  for (int i = 0; i < 7; i++) if (*ages[i] < LONG_AGO) *ages[i] += ms;
  if (g->say_ms > 0) g->say_ms -= ms;
  g->sim.events = g->sandbox.events = 0;
  feel(g, in, ms);

  const uint8_t left = BTN_UP, right = in->short_reach ? BTN_LEFT : BTN_LEFT | BTN_RIGHT;
  if (g->mode == CHOOSING && (g->mode_ms -= ms) <= 0) start_incident(g, g->offer[rnd(2)]);
  if (g->mode == BONUS && (g->mode_ms -= ms) <= 0) next_ball(g);
  if (g->mode == SANDBOX && (g->mode_ms -= ms) <= 0) end_sandbox(g, false);
  if (g->mode == PANIC) g->mode_ms += ms;
  if (g->sandbox_wait > 0 && g->mode == PLAYING && (g->sandbox_wait -= ms) <= 0) start_sandbox(g);
  bool frozen = g->freeze > 0 || g->sandbox_wait > 0;
  if (g->freeze > 0) g->freeze -= ms;
  sim_t *s = g->mode == SANDBOX ? &g->sandbox : &g->sim;
  if (g->mode == PLAYING && !frozen) launches(g, ms, in->held[ms - 1] & BTN_DOWN), clocks(g, ms);
  if (g->mode == SANDBOX) sandbox_ball(s);
  if (g->skill >= 0 && g->super_skill) g->skill = g->sim.steps * 1000 / STEPS / SKILL_RACE % 3;

  for (int i = 0; i < ms; i++) {
    uint8_t held = in->held[i], pressed = held & ~g->before;
    if (held != g->before) g->edge_ms = JOLT_BUTTON_MS;
    g->before = held;
    if (pressed) on_press(g, pressed, left, right);
    if (g->charging) g->super_skill = held & left;
    s->up[0] = held & left && g->mode != PANIC;
    s->up[1] = held & right && g->mode != PANIC;
    if (frozen || (g->mode != PLAYING && g->mode != PANIC && g->mode != SANDBOX)) continue;
    for (g->late += STEPS; g->late >= 1000; g->late -= 1000) {
      int seen = s->events;
      sim_step(s);
      for (; seen < s->events; seen++) {
        if (s->room) {
          if (!s->samples) { end_sandbox(g, true); return; }
        } else on_event(g, &s->event[seen]);
      }
      if (g->mode == CHOOSING || g->mode == BONUS || g->freeze > 0) return;
    }
  }
  if (g->mode != PANIC || (sim_balls(&g->sim) && g->mode_ms < 6000) || g->mode_ms < 2500) return;
  next_ball(g); // without the bonus
}
