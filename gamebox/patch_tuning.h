// Patch Night: every number worth changing. PATCH_NIGHT.md says what they do. Units: pixels, seconds, points, unless noted.
#pragma once

// ---- Ball and flippers ----
#define STEPS 480              // of physics per second
#define MAX_STEPS 16           // per frame; a slower frame slows the game down instead
#define BALL_R 4.0f
#define GRAVITY 280.0f
#define DRAG 0.05f             // share of speed lost per second
#define TOP_SPEED 900.0f
#define WALL_BOUNCE 0.35f
#define LIVELY_BOUNCE 0.48f    // core, honeypots, sling sides, malware samples
#define FLIP_BOUNCE 0.30f
#define BALL_BOUNCE 0.90f
#define REST_SPEED 25.0f       // slower than this into a surface: no bounce
#define BUMPER_KICK 240.0f
#define SLING_KICK 220.0f
#define SLING_FROM 30.0f       // softer touches do not fire a sling
#define FLIP_REST 34.0f        // degrees below horizontal
#define FLIP_TOP 24.0f         // degrees above
#define FLIP_UP_MS 50.0f
#define FLIP_DOWN_MS 80.0f
#define FAN_OUT 1.35f          // widens the angle of a flipped ball
#define CATCH_MS 8.0f          // contact this late in the upswing does not bounce
#define RAIL_TOP 170.0f        // speed limit on the ramps' return rails
#define SPIN_PER_SPEED 0.025f  // spinner turns per second for each px/s
#define SPIN_DRAG 1.3f
#define METER_TIME 1.2f        // holding DOWN from empty to full
#define LAUNCH_MIN 40.0f       // speed left over at the top
#define LAUNCH_MAX 300.0f
#define LAUNCH_LOSS 1.02f      // makes up for what the curve at the top takes
#define SCOOP_HOLD 0.8f
#define SCOOP_VX -150.0f
#define SCOOP_VY -60.0f
#define CORE_HOLD 1.0f
#define KICKBACK 480.0f
#define PULSE_SPEED 260.0f
#define PULSE_BELOW 150.0f
#define STILL_KICK 4.0f        // a ball that rests this long is kicked...
#define STILL_LOST 8.0f        // ...and this long goes back to the launch lane

// ---- Nudge and lean (mg) ----
#define JOLT 350.0f
#define JOLT_BUTTON 600.0f     // for 60 ms after any button edge: pressing shakes the badge too
#define JOLT_BUTTON_MS 60
#define NUDGE_SPEED 0.15f      // px/s per mg
#define NUDGE_MIN 50.0f
#define NUDGE_MAX 110.0f
#define NUDGE_REST_MS 250
#define TILT_MIN 35.0f         // % per nudge
#define TILT_MAX 60.0f
#define TILT_DRAIN 20.0f       // % per second
#define ALERTS 3               // the last one is the Kernel Panic
#define LEAN_MAX 60.0f         // px/s2
#define LEAN_GAIN 200.0f       // px/s2 per g

// ---- Rules (ms) ----
#define BALLS 3
#define SAVE_TIME 12000
#define SAVE_GRACE 2000
#define MERCY_TIME 15000
#define COMBO_TIME 4000
#define INCIDENT_TIME 40000
#define INCIDENT_LESS 5000     // shorter after each Zero Day won...
#define INCIDENT_LEAST 20000   // ...but never below this
#define CHOOSE_TIME 8000
#define WORM_TIME 4000
#define TIP_TIME 2000
#define SAY_TIME 900
#define ZERO_TIME 45000
#define SANDBOX_TIME 30000
#define BONUS_TIME 3000
#define BOTNET_HITS 25
#define BOTNET_RAMP 3
#define LOCK_FIRST 3
#define LOCK_LATER 5
#define SKILL_RACE 400         // the super skill shot's lane changes this often

#define P_SLING 50
#define P_SPIN 250
#define P_BUMPER 500
#define P_TARGET 1000          // C-I-A lane, honeypot, patch target
#define P_ORBIT 5000
#define P_CORE 5000
#define P_RAMP 7500
#define P_SET 10000            // all lanes, all patch targets
#define P_SKILL 25000
#define P_SUPER_SKILL 75000
#define P_JACKPOT 200000
#define P_INCIDENT 250000
#define P_SUPER 1000000
#define P_ZERO_SHOT 150000
#define P_ZERO_WIN 2500000
#define P_SANDBOX 500000
#define P_BONUS 1000           // per major shot and Uptime
