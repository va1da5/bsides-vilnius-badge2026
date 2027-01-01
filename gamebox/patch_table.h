// Patch Night's table. Physics and pictures both use it, so what is seen is what the ball hits. Screen pixels.
#pragma once
#include <stdint.h>

enum { WALL, LIVELY, SLING_L, SLING_R, HONEY_L, HONEY_R, PATCH_1, PATCH_2, PATCH_3, CORE_FACE, GATE };
typedef struct { float x1, y1, x2, y2; uint8_t kind; } wall_t;

#define TWIN(x) (308 - (x)) // the lower table mirrors around x = 154
#define BOTH(x1, y1, x2, y2, kind) {x1, y1, x2, y2, kind}, {TWIN(x1), y1, TWIN(x2), y2, kind}

#define LEFT_X 64
#define RIGHT_X 259
#define LANE_X 245           // wall between the table and the launch lane
#define START_X 252
#define START_Y 215
#define PIVOT_L 120
#define PIVOT_R 188
#define PIVOT_Y 206
#define FLIP_LENGTH 29
#define FLIP_R 3
#define SCOOP_X 245
#define SCOOP_Y 138
#define SCOOP_R 8            // from its centre to the ball's
#define CORE_X 154
#define CORE_Y 124
#define RAMP_HALF 11         // half the entrance
#define RAMP_L 108           // middle of the entrance
#define RAMP_Y 112
#define LANE_FIRST 127       // the C-I-A lanes: three of 18
#define LANE_W 18
#define SPIN_Y 96

#define DIV_X 75  // the outlanes' inner wall...
#define DIV_Y 167 // ...and its top: 3 px lower, and the outlanes take far more balls
#define KINK 6
static const wall_t table_walls[] = {
  {LEFT_X, 64, LEFT_X, 250, WALL}, {124, 4, 199, 4, WALL}, {RIGHT_X, 64, RIGHT_X, 250, WALL}, {LANE_X, 64, LANE_X, 250, WALL},
  {245, 63, 259, 54, GATE},
  {127, 28, 127, 42, WALL}, {145, 28, 145, 42, WALL}, {163, 28, 163, 42, WALL}, {181, 28, 181, 42, WALL},
  BOTH(78, 64, 78, 98, WALL),                                   // the orbits' inner walls
  BOTH(91.5f, 31.5f, 111, 56, WALL), BOTH(111, 56, RAMP_L + RAMP_HALF, 112, WALL), // over the rails to the ramp, and its inner side
  BOTH(RAMP_L - RAMP_HALF, 105, RAMP_L - RAMP_HALF, 112, WALL),                              // the ramp's outer side
  BOTH(78, 98, 83, 105, WALL),
  {83, 105, RAMP_L - RAMP_HALF, 105, HONEY_L}, {TWIN(83), 105, TWIN(RAMP_L - RAMP_HALF), 105, HONEY_R},
  {138, 110, 154, 103, LIVELY}, {154, 103, 170, 110, LIVELY}, {138, 110, 138, 124, LIVELY}, {170, 110, 170, 124, LIVELY},
  {138, 124, 170, 124, CORE_FACE},
  {64, 118, 67, 122, WALL}, {67, 122, 67, 130, PATCH_1}, {67, 131, 67, 139, PATCH_2}, {67, 140, 67, 148, PATCH_3},
  {64, 148, 64+KINK, 156, WALL}, {64+KINK, 156, 64, 164, WALL}, {245, 148, 244-KINK, 156, WALL}, {244-KINK, 156, 245, 164, WALL},
  {92, 164, 109, 186, SLING_L}, {TWIN(92), 164, TWIN(109), 186, SLING_R},
  BOTH(92, 164, 92, 179, LIVELY), BOTH(92, 179, 109, 186, LIVELY),
  BOTH(DIV_X, DIV_Y, DIV_X, 250, WALL), BOTH(DIV_X, 186, 118, 201, WALL), BOTH(115, 200, 115, 250, WALL),
};

// Parts of circles above `cy`: the whole quarter on one side, or only its lower half.
static const struct { float cx, cy, r; int8_t side; bool half; } table_arcs[] = {
  {124, 64, 60, -1, false}, {199, 64, 60, 1, false}, {124, 64, 46, -1, true}, {184, 64, 46, 1, true},
};

#define BUMPER_R 10
static const float bumpers[3][2] = {{134, 68}, {174, 68}, {154, 90}}; // WEB, DB, MAIL

// The left ramp and its return rail; the right one is its twin. A ball needs 180 px/s to get over the top.
static const float ramp_path[][2] = {{108, 112}, {105, 58}, {103, 50}, {98, 45}, {91, 44}, {85, 48}, {83, 56}, {83, 172}};
#define RAMP_POINTS 8

// The Sandbox, in the table's coordinates: 320 px wide from x = -6.
#define ROOM_X 6
static const wall_t room_walls[] = {
  {-6, 28, 314, 28, WALL}, {-6, 28, -6, 250, WALL}, {314, 28, 314, 250, WALL},
  BOTH(-6, 158, 118, 201, WALL), BOTH(115, 200, 115, 250, WALL),
};
#define SAMPLES 12
#define SAMPLE_R 10
