#pragma once
#include <stdbool.h>
#include <stdint.h>
// Each one runs until the player leaves it with the MENU button.
void maze_run(void);
void bunny_run(void);
void blackjack_run(void);
void moon_run(void);
void hover_run(void);
void owlwell_run(void);
void aether_run(void);
void patch_run(void);
void room_run(void);
void selftest_run(void);

// Numbers that survive power off.
typedef enum {
  SAVE_BUNNY, SAVE_MAZE, SAVE_CHIPS, SAVE_CHIPS_BEST, SAVE_MOON,
  SAVE_HOVER, SAVE_HOVER_CUP = SAVE_HOVER + 6 * 3, // Hover Havoc: per track and vehicle, then the Grand Prix per vehicle
  SAVE_OWL = SAVE_HOVER_CUP + 3, SAVE_OWL_RUN, SAVE_OWL_SETTINGS, // Owlwell: levels cleared, the run, unused (it keeps later records in place),
  SAVE_OWL_TOP, SAVE_OWL_BEST = SAVE_OWL_TOP + 2 * 4, // the four best runs of both modes, then a best score per level
  SAVE_ORB = SAVE_OWL_BEST + 24, // Aether Orb: best time and stars per level, then the most rooms in Endless and the settings
  SAVE_ORB_ROOMS = SAVE_ORB + 24, SAVE_ORB_SETTINGS,
  SAVE_PATCH_TOP, SAVE_PATCH_SETTINGS = SAVE_PATCH_TOP + 2 * 5, // Patch Night: the five best scores, each followed by its handle
  SAVE_COUNT
} save_t;
int save_load(save_t what); // 0 if none was saved
bool save_store(save_t what, int value);

// For use while a game is being played, instead of badge_frame() and badge_ms(). Holding MENU pauses, then leaves.
#define BTN_EXIT 32       // play_frame() returns this when the player leaves, BTN_MENU after a mere click
uint8_t play_frame(void);
uint32_t play_ms(void);   // stands still during a pause

extern uint32_t rng; // seed of rnd(), never 0
int rnd(int n);       // 0 to n - 1
void leds_rainbow(int phase);
void leds_all(uint8_t r, uint8_t g, uint8_t b);
void button_hints(const char *const labels[5], uint16_t color); // drawn right above the five buttons
