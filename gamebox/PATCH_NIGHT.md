# Patch Night

Pinball for an on-call night: the network is breached, the ball is a packet, and every good shot takes back a part. Enough detail to rebuild the game.
Built from a design handed over on 2027-01-01. [Changes from that design](#changes-from-the-design) lists where the result differs, and why.

| File | Holds |
| --- | --- |
| `patch_tuning.h` | every number of physics and rules |
| `patch_table.h` | walls, arcs, ramp path, Sandbox; physics and pictures both use it |
| `patch_physics.c` | ball, flippers, parts; reports events, never touches the score |
| `patch_rules.c` | score, incidents, multiball, nudge, clocks |
| `patch.c` | pictures, LEDs, screens, input; the only file that uses the badge |
| `test/test_patch.c` | acceptance tests, part of `make check` |

## Controls

The badge's buttons carry no names, so every screen shows each button's function right above it (`keys()`, `key_box()`), and no text on screen may name a button. The names below, left to right, are only for the code.

| Button | In play | In menus |
| --- | --- | --- |
| MENU | hold 300 ms: pause; a tap is ignored | back; on the title: settings |
| UP | left flipper | up |
| DOWN | hold and release: launch; tap: IPS Pulse | down |
| LEFT | right flipper too | lower; on the title: exit |
| RIGHT | right flipper | accept, higher |

Settings: right flipper (fourth and fifth button, or only the fourth), nudge sensitivity, lean, LED brightness, reduced flashing, Workbench (sliders for gravity, bounce, flipper time, fan-out; lost at
power off, and a changed table sets no high scores).

## Rules

Three balls. Five **major shots**: VPN orbit (left), Uplink ramp, Core, Downlink ramp, Backbone orbit (right).

- **Launch:** the meter fills in 1.2 s. One C-I-A lane flashes: landing in it is the skill shot. Hold UP while letting go and the flash races through the lanes (0.4 s each) for the super skill shot.
- **C-I-A lanes:** each lights its letter; a flipper press shifts the lit letters. All three: Uptime +1 (up to 5, kept between balls) and the Pulse is charged.
- **Combo:** major shots within 4 s: SYN 1x, SYN-ACK 2x, ACK 3x, ESTABLISHED 5x. Multiplies ramps and orbits only.
- **Incidents:** three patch targets light the Terminal. Shooting it offers two open incidents (8 s to pick). 40 s each; the clock rests while the ball is held or within 1 s of a server hit.
  Running out keeps half the progress.

  | Incident | Goal | Region |
  | --- | --- | --- |
  | Phishing | the marked message, 3 times; it moves after each hit | Mail |
  | Botnet | 25 server hits, a ramp counts as 3 | Web |
  | Worm | 3 hits; it moves to a neighbouring shot every 4 s | Office LAN |
  | Data leak | left and right orbits in turn, 4 in all | Database |

  Each one closed relights the kickback and shows a defence tip. The second lights an extra ball at the Terminal, the third opens the Sandbox.
- **Packet Storm:** 3 hits crack the core's lock (later 5). The open core holds the ball 1 s, then three are in play with 12 s of Rollback. Each of the five shots pays a jackpot once;
  then the core pays the super jackpot and all light again. It ends with one ball left.
- **Sandbox:** own room, 30 s, 12 drifting samples, lost balls come back. All 12: 500,000.
- **Zero Day:** all four incidents closed and one storm played, then the Terminal. Three balls, 45 s, every lost ball returns. Each shot twice wins: the network resets and incidents get 5 s shorter
  (never below 20 s). If time runs out, dropping the patch targets lights it again.
- **Fairness:** Rollback for 12 s of play plus a hidden 2 s. Mercy: one ball per game that lasted under 15 s without a major shot. Pulse: once per charge, balls below y = 150 fly up at 260 px/s.
  Kickback in the left outlane. A ball at rest for 4 s is kicked, after 8 s it goes back to the launch lane.
- **Bonus:** 1,000 x major shots x Uptime after each ball. Points: the `P_` lines in `patch_tuning.h`. Ranks: `rank_of()`.
- **Nudge:** tilt minus its 4 Hz average above 350 mg (600 within 60 ms of a button edge) pushes all balls by 50 to 110 px/s and adds 35 to 60% to a meter that loses 20% per second. 100% is an IDS
  Alert; the third on one ball is the Kernel Panic: dead flippers, no bonus. **Lean:** up to 60 px/s² sideways against the angle held at launch.

## Physics

480 steps per second, at most 16 per frame. Walls are lines and parts of circles. A ball is pushed out along the normal and its approach speed reversed times the bounce (none below 25 px/s).
Flippers are capsules, 29 px long, from 34° below to 24° above level, up in 50 ms; contact uses the speed of their surface. When the ball leaves a rising flipper, its angle
from vertical is multiplied by 1.35. A ramp catches the ball and moves it along `ramp_path` with gravity only, so 180 px/s is what it takes to get over the top.

`badge_held_at()` gives the buttons for every millisecond, so a press counts at its true time although pictures are 20 ms apart. Shots need that: see the timing below.

## Pictures

`world` lies in `bg`: the 200 px wide table picture, a bit per pixel for parts that hide the ball (ramps, rails, arches), the game and the sparks. `table_draw()` paints any rectangle of the table
from `world.look`, back to front; `table_update()` repaints only parts whose look changed, some per frame. Ball, flippers, worm, sparks and text are drawn onto `fb` each frame.
Heights are drawn upwards (a wall's top is 5 px above its base); physics uses the base. Amber means "shoot here now".

## Measured (`make check`, 2027-01-01)

| Design's test | Result |
| --- | --- |
| No ball leaves the table, 1,000 balls thrown about at top speed | none |
| No ball rests 8 s | longest rest 0.6 s |
| Each C-I-A lane has a meter window of 7% | C 11%, I 13%, A 8% |
| Timing per shot from a ball rolling down the inlane | left: Core 79 ms, Downlink 14, Backbone 27, Terminal 25; right: Core 79, Uplink 14, VPN 20, patch targets 29 |
| Outlanes take at most half of the drains | 27% |
| A ball lasts 25 s on average | 33 s with an automatic player that often misses; no person has been measured |
| Ordinary flipping never nudges | holds for shakes up to 0.5 g; real shakes are not measured |
| 60 frames per second | not possible: `badge_frame()` stops at 50 |

QEMU: 0.9 million instructions per frame, 1.1 with three balls, 1.6 in the Sandbox, 2.4 at worst; the first picture of the table takes 9.5. About 2% of the screen is sent per frame.
Nothing is timed on the badge.

## Changes from the design

The design said its table had not been simulated. These changes came out of the measurements:

- Flippers 29 px instead of 30: with both raised, 8 px balls could not pass between them.
- Outlane divider starts at y = 167 instead of 170 and the kinks are 6 px: the outlanes took nearly every ball before.
- Ramp entrances 22 px wide instead of 18, for more timing.
- The gaps around the honeypots and above the ramps are closed (balls got stuck); inlane floors reach up to the flippers; the launch gate slopes.
- The curved walls at the top do not bounce, so that a launched ball follows them.
- Labels above the buttons replace the design's "HOLD DOWN" and "RIGHT: START SHIFT" (the user's wish), and the title has its own EXIT.
- Tilt uses the signs measured on this badge (`badge_tilt()`), the opposite of those derived in the design.
- The design left open what the super skill shot is, where a Zero Day goes that ran out, and whether a storm has Rollback. The rules above are our choice.
- The tilt sensor is read once per frame (50 Hz, not 200): a very short jolt may be missed.
- A nudge shifts only ball and flippers, the design's fallback: shifting the whole table would resend 60% of the screen.
