# Aether Orb: design document

Tilt a metal orb through mazes hung over a void. Brake it, hop it, take the energy cores and reach the portal before gold time.
This document, the defines at the top of `aether.c` (every number) and `aether_levels.txt` (every level and Endless room, with the format explained on top) are enough to rebuild the game.
The look follows the user's storyboard (16 screens of 320x240); nine of its levels were rebuilt tile by tile from it: First Roll, Gatekeeper, Thin Ice, Glassworks, Leap Second, Flow State, Conservation, Polarity and the title.

**State:** complete, tested on the PC and in the browser build, and confirmed on the badge by the user (2027-01-01). Frame rates there are not measured.

## Where it differs from the brief

- **Not 60 fps.** `badge_frame()` caps all games at 50, and a full redraw takes the LCD 31 ms. Levels of one screen should reach 50; the six that scroll and Endless expect 25 to 35 while scrolling.
  The rules run at 120 Hz whatever the frame rate.
- **Starting a level takes about 65 ms** (110 for the big ones), not under 50. Trying again after a fall repaints nothing and is immediate.
- **Overhang of 55%** and "once the centre is over the edge" are not the same point. The orb falls at 55%, 0.6 px past its centre.
- **Lasers** flicker before they switch *on*, which is the moment that matters, not before they go off.
- **Green plates** open their blocks and lasers for good, so nobody can lock themselves in. Blue and orange plates swap each time they are entered.
- **No sound**: the badge has no speaker. The LEDs glow with speed and flash in the colour of what happened.

## Controls

| Button | Playing | D-pad steers (setting) |
| --- | --- | --- |
| Tilt | rolls the orb | nothing |
| UP | hop | steer |
| RIGHT (hold) | brake | steer; two opposite arrows at once brake |
| DOWN, LEFT | nothing | steer |
| MENU | pause menu, where LEFT restarts at once | click: hop; hold for 0.5 s: pause menu |

Every menu shows what the five buttons do in a row at the bottom, each label right above its button (`key_labels()`); the user found a list of button names hard to follow
and chose UP for the hop and RIGHT for the brake. The screen before a level shows the playing buttons the same way, and while playing they stay visible as
smaller boxes over the lowest 15 px (`play_keys()`, `key_box()`; the user's wish, as in Patch Night). The level's tip appears above them.

The pause menu has resume, restart, recalibrate tilt, exit to map (Endless: to title) and exit game, which goes straight to the badge's menu. The title's MENU button leaves too.

The game has its own pause menu, so it uses `badge_frame()` and `badge_ms()`, not `pause.c`. Without a working sensor the D-pad steers.

**Level angle.** When a level starts, the way the badge is held becomes level ("set at start", on by default, as the brief asks). Trying again keeps it. "Set neutral now" in the settings
measures for a second and turns "set at start" off, so that the angle stays; the pause menu's "recalibrate tilt" holds until the next level starts. Lying flat = level: set it once on a table.
Dead zone 3 degrees, full speed at 25, and half of the difference is taken over per frame against trembling hands.

## Rules

- **Orb:** 6 px radius, 300 px/s2 at full tilt, drag 1.1 per second, at most 340 px/s.
- **Walls** give back 0.35 of the speed, nothing below 25 px/s. The deepest contact is solved first, so seams between walls never catch the orb, and corners are round.
- **Edge:** from 20% overhang the orb is pulled out by 70 px/s2, far less than tilt can do; at 55% it falls. Two sides of a narrow bridge (10 px) cancel out.
- **Brake:** stops within 30 px, holds on belts and slopes; weak on ice.
- **Hop:** 0.35 s in the air, 1.2 s from one to the next; a press up to 0.15 s early counts. It clears one tile from about 45 px/s, beams and saws, but not walls, blocks or bumpers. 35% control in the air.
- **Dying** (void, beam, saw) takes 0.42 s, then the level starts over with its clock and cores.
- **Glass** breaks 0.7 s after the first touch and is back 3 s later. **Boost pads** set 300 px/s in their direction and damp the rest. **Belts** pull towards 90 px/s.
  **Bumpers** give back 1.3 times the speed plus 90 px/s. **Warps** keep the velocity. **Wells** pull at most at their centre, 40% of that at the rim; repulsors push.
- **Blocks** rise only once the orb is off them.

## Progress

24 levels in four sectors; clearing one opens the next. Three stars, which may come from different runs: cleared, all three cores, gold time. Gold times are the storyboard's where it shows one, otherwise in proportion.
The automatic player needs 2 to 21 s for levels with 15 to 40 s, so gold should suit people who know the level; change `gold` if they turn out too easy or too hard.

**Endless Gauntlet**, open after sector 1: rooms of 20x10 tiles, mirrored at random, harder kinds joining every second room. The void rises at 15 px/s, 1.3 faster per room, up to 42, and is never
more than 190 px behind. A core pushes it back by 26 px. The score is the room reached.

Saved with `save.c`: per level best time in 1/100 s x 8 + stars, the best room, and the settings (neutral angles, two switches).

## How it is built

`aether.c` has these layers, top to bottom: tuning, levels, rules, pictures, input, screens. The rules know neither screen nor buttons: `step(ax, ay, brake, hop)` changes `sim` and reports events,
from which sparks, rings, shaking and LED flashes are made. A copy of `sim` is a saved game.

- **Memory:** the whole world lives in `bg` (`world_t`), because only 1.8 KB of RAM are free: a picture of the level with one byte per pixel (theme colour number, 0 = void), `sim`, things and effects.
  That limits a level to 560 tiles. Endless uses the picture and the tiles as a ring of 28 rows.
- **A frame:** the picture is copied through the palette over a grid that drifts at half speed, then everything that moves is drawn on top.

Instructions counted in QEMU (Cortex-M33), not timed on the badge. Milliseconds assume 1.3 cycles per instruction at 120 MHz.

| Per frame | Instructions | CPU | LCD transfer |
| --- | --- | --- | --- |
| typical | 1.4 to 1.7 million (rules: 0.01) | 15 to 18 ms | 2 to 13% of the screen, up to 4 ms |
| worst seen | 2.2 million | 24 ms | |
| scrolling | 1.4 million | 15 ms | 53% of the screen, 16 ms; 31 ms at most |

If it is too slow, first drop the glows round cores (`draw_core()`) and bumpers' shadows.

## Tests (`make check`, `test/test_aether.c`)

The level file's format; walls, bumpers, teetering, hopping, brake, glass, bridges, warps and blocks; wild shaking in every level; all screens; and an automatic player that must finish every level both
directly and with all cores, in under four fifths of gold time. It plans 1.5 s ahead with exact knowledge of the rules, so it proves that levels can be done, not that they are fair. `AETHER_TRACE=1` prints its attempts.
