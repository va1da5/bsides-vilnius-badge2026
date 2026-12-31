// Every number that sets how Owlwell plays: pixels, seconds, degrees and points.
// What differs per level (colours, speed, goal, target time, tracks) is in owlwell_levels.txt.
#pragma once

#define STEP 0.01f // s, the fixed timestep

// ---- Seeds and shots ----
#define SEED 14.0f          // diameter, also the distance between touching seeds
#define HIT 13.0f           // a shot this close to a seed's centre touches it; below SEED, so that narrow gaps can be threaded
#define SHOT_SPEED 400.0f
#define FOCUS_SPEED 800.0f  // while Focus lasts
#define RELOAD 0.18f        // between two shots
#define SLIDE_TIME 0.1f     // neighbours make room for a new seed
#define GROUP 3             // touching seeds of one colour that burst

// ---- Owl ----
#define TURN_SLOW 81.0f     // degrees per second when an arrow goes down...
#define TURN_FAST 243.0f    // ...and once it has been held for
#define TURN_RAMP 0.7f      // seconds

#define LIGHTS 0.5f         // brightness of the LEDs, 0 to 1

// ---- Chain ----
#define RUSH_SPEED 260.0f   // the opening rush
#define RUSH_TO 0.33f       // part of the track that it fills
#define RUSH_EASE 3.0f      // higher = settles later and harder
#define END_ZONE 0.85f      // from here to the well...
#define END_SPEED 0.5f      // ...the chain moves at this part of its speed
#define DANGER 0.8f         // the warning starts here
#define PULL_ACCEL 400.0f   // matching ends of a gap attract each other
#define PULL_SPEED 260.0f
#define KNOCK_SPEED 60.0f   // a combo pushes the chain back
#define KNOCK_TIME 0.2f
#define ROLL_BACK_SPEED 90.0f // the bar is full
#define ROLL_BACK_TIME 1.3f
#define SAME_AGAIN 50       // % chance that the next seed repeats the colour, never more than twice

// ---- Power-ups ----
#define MARK_EVERY 11.0f    // average time between marked seeds
#define MARK_TIME 10.0f
#define MARK_FADE 2.0f      // it blinks at the end
#define REWIND_TIME 2.0f
#define REWIND_SPEED 70.0f
#define SLOW_TIME 6.0f
#define SLOW_SPEED 0.5f
#define FOCUS_TIME 8.0f
#define BLAST_RADIUS 40.0f

// ---- Points ----
#define SEED_POINTS 10
#define COMBO_POINTS 100    // times the step
#define STREAK_FROM 5       // bursting shots in a row
#define STREAK_POINTS 50
#define STREAK_EACH 10      // per shot in the streak
#define GAP_MAX 500         // for a gap as narrow as a seed
#define GAP_MIN 50
#define GAP_WIDE 90.0f      // free space from which a gap pays the least, up to twice this
#define COIN_POINTS 500
#define COIN_TIME 6.0f
#define COIN_EVERY 20.0f    // average
#define COIN_RADIUS 8.0f
#define TIME_POINTS 100     // for beating the target time...
#define TIME_EACH 10        // ...and per second left
#define LIVES 3
#define MAX_LIVES 9
#define LIFE_EVERY 50000

// ---- Endless ----
#define WAVE_FASTER 1.08f   // per wave
#define WAVE_TOP_SPEED 30.0f

// ---- Handheld ----
#define SLEPT_MS 500        // a frame this long means that the game was suspended, so it pauses
