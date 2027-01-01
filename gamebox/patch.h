// Patch Night's physics (patch_physics.c) and rules (patch_rules.c). Neither touches the hardware; patch.c draws and reads the badge.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// ---- Physics ----
enum { OFF, WAITING, LIVE, RAIL_L, RAIL_R, IN_SCOOP, IN_CORE };
typedef struct {
  float x, y, vx, vy;
  float along, speed;      // on a rail
  float hold;              // seconds left in the scoop or the core
  float still, rest_x, rest_y;
  uint8_t state, flipped, side;
  bool low;                // was below the orbits' mouths, so passing one counts
  bool automatic;          // the game launches it
  uint8_t cool;            // steps until a kicking part fires again
} ball_t;

enum { LAUNCHED = 1, SLING, SPIN, BUMPER, LANE, HONEY, PATCH, ORBIT, RAMP, CORE, CORE_IN, SCOOP, OUTLANE, DRAIN, SAMPLE, UNSTUCK };
typedef struct { uint8_t what, which, ball; float x, y; } event_t; // which: 0 is left, or the number of the part
#define MAX_EVENTS 48

typedef struct {
  ball_t ball[3];
  float angle[2];          // of the flippers, radians above horizontal
  float turn[2];           // radians per step right now
  bool up[2];              // flipper buttons
  bool room;               // the Sandbox instead of the table
  bool core_open;
  uint8_t patches;         // bits of the targets that are down
  float lean;              // px/s2 to the right
  float spin, spin_speed;  // turns, turns per second
  uint16_t samples;        // bits of those left
  uint32_t steps;
  int events;
  event_t event[MAX_EVENTS];
} sim_t;

typedef struct { float gravity, bounce, flip_ms, fan_out; } tune_t; // the settings' sliders
extern tune_t tune;
extern const tune_t tune_default;

void sim_reset(sim_t *s, bool room);
void sim_step(sim_t *s);                 // 1/480 s
int sim_serve(sim_t *s, bool automatic); // puts a ball into the launch lane; -1 if that is taken or no ball is left
void sim_launch(ball_t *b, float meter); // 0 to 1
int sim_balls(const sim_t *s);           // how many are not gone
void sim_rail(const ball_t *b, float *x, float *y, float *height); // where a ball on a rail is
void sample_at(const sim_t *s, int i, float *x, float *y);
uint8_t sim_pilot(const sim_t *s);       // plays by itself: which buttons to hold

// ---- Rules ----
enum { PHISHING, BOTNET, WORM, EXFILTRATION, INCIDENTS }; // also the regions: Mail, Web, Office LAN, Database
enum { VPN, UPLINK, CORE_SHOT, DOWNLINK, BACKBONE, SHOTS };
typedef enum { PLAYING, CHOOSING, SANDBOX, PANIC, BONUS, OVER } play_t;
enum { PLAIN, GOOD, AMBER, BAD, PRIZE }; // colour of a callout

typedef struct {
  sim_t sim, sandbox;
  play_t mode;
  int mode_ms;              // left in CHOOSING, SANDBOX and BONUS, spent in PANIC
  int score, number, extra; // number: of the ball, from 1
  int uptime, majors, bonus;
  int combo, combo_ms, best_combo; // 1 to 4
  int combo_shot;           // the shot that is lit to go on, -1 = none
  float meter;              // launch power
  bool charging, pulse, kickback, terminal, extra_lit, mercy_used;
  int letters, skill;       // bits of C, I, A; the flashing lane, -1 = none
  bool super_skill;
  int honey;                // the lit one
  int save_ms, ball_ms;     // Rollback left, down to -SAVE_GRACE; how long this ball has been played
  bool played;              // the ball has left the launch lane
  int serve, serve_ms;      // balls still to be launched by the game
  int incident, left_ms, mark, worm_ms, last_orbit, bumper_ms; // incident: -1 = none; mark: the shot with the worm or the fake message
  int progress[INCIDENTS], offer[2], shifts; // shifts: how often Zero Day was won
  uint8_t closed;           // bits of the regions secured
  int closed_total, zero_won;
  int lock_hits, lock_need;
  bool storm, storm_done, super_lit, zero, zero_lit;
  uint8_t lit;              // bits of the shots that pay a jackpot
  int zero_hits[SHOTS], zero_ms;
  int sandbox_wait, freeze; // ms the table stands still
  float level_x, slow_x, slow_y, tilt; // lean and nudge
  int alerts, nudge_ms, edge_ms;
  uint8_t before;           // buttons
  int late;                 // 1/1000 steps not yet simulated
  float nudge_x, nudge_y;   // not 0 in the frame of a nudge
  char say[16], say_more[34];
  int say_ms, say_colour, say_rank;
  // For the pictures and LEDs: ms since these happened.
  int since_jackpot, since_alert, since_orbit, orbit_side, since_leak, leak_side, since_closed, last_closed, since_crack, since_pulse;
} game_t;

#define MAX_MS 33 // per tick
typedef struct {
  uint8_t held[MAX_MS];  // the buttons in each ms of this tick
  bool has_tilt, lean, short_reach; // short_reach: LEFT is the right flipper and RIGHT does nothing
  float right, down;     // tilt in g
  int sensitivity;       // to nudges, 0 to 2
} input_t;

void game_start(game_t *g);
void game_tick(game_t *g, const input_t *in, int ms);
int incident_goal(int incident);
int incident_time(const game_t *g);
uint8_t shots_lit(const game_t *g); // bits of the shots to hit now
int rank_of(int score);
extern const char *const rank_names[6], *const incident_names[INCIDENTS], *const combo_names[5];
