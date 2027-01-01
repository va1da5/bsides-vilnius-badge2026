# Owlwell: design document

A stone owl in a sunken, moonlit observatory shoots glowing seeds into a chain that rolls along a groove towards a dark well.
Clear the chain before it gets there. Names, art and levels are original. This document, `owlwell_tuning.h` (every number)
and `owlwell_levels.txt` (every level) are enough to rebuild the game.

**Language and engine:** plain C on the badge's existing bare-metal firmware, because the device is known (STM32H563, 120 MHz, 640 KB RAM) and `badge.h`
and `lcd.h` already are the thin platform layer. The same code also runs in the browser and in the PC tests, so SDL2 would only add a second port.

## Progress

| Milestone | State |
| --- | --- |
| 1 Track, chain, aiming, firing, insertion | done |
| 2 Bursts, gaps, pullback, combos, winning, losing | done |
| 3 Scoring, bar, power-ups, coins, lives | done |
| 4 Level file, 24 levels, both modes, saving | done |
| 5 Art, menus (the settings were dropped again later) | done |
| 6 Tuning, performance, bugs | done. Tested and working (2027-01-01); frame rates on the badge not measured, not tuned with people |

## Where the badge differs from the brief

- **No sound.** The badge has no speaker. LEDs flash in the colour of each burst and beat red like a heart in danger; every cue is also on the screen.
  With nothing to set for sound, there is no settings screen: turning speed and LED brightness are fixed in `owlwell_tuning.h` at what play-testing on 5 of 10 found right.
- **At most 50 fps**, the cap of `badge_frame()` for all games. The rules run in fixed steps of 10 ms, so the speed of play never depends on it.
- **No lid and no sleep signal.** If a frame takes over half a second (a hidden browser tab), the game pauses by itself. The badge's switch cuts the power; progress is saved.

## Controls

| Button | Playing | Menus |
| --- | --- | --- |
| LEFT, RIGHT | turn the owl: 81 degrees/s, 243 after 0.7 s | choose, change |
| UP | fire (a press while reloading counts) | play, go on |
| DOWN | swap the two seeds | mode on the map |
| MENU | pause menu: resume, restart, map, leave; LEFT restarts at once | back; on the title, leaves |

Two things were tried and dropped at the user's request: tilting to turn faster (not intuitive, little effect), and the "hold MENU to pause or exit" bar of the
other games (`pause.c`), which this pause menu makes needless. So the game uses `badge_frame()` and `badge_ms()`, not `play_frame()` and `play_ms()`.

## Rules

- The owl holds a current and a next seed. New ones only have colours that are on the track; a held colour that dies out changes to one that is left.
- A shot is lost off the screen or on a tunnel slab. Otherwise it settles before or behind the seed it touches, whichever is nearer. Three or more touching seeds of a colour burst.
- Points fill the bar. When full, the chain rolls back, no seeds enter any more, and clearing the rest wins. If the chain is cleared earlier, more seeds rush in.
- The first seed in a well costs a life and restarts the level. If the last seed bursts in the same step, the level is won.
- **Streak:** bursting shots in a row. Losing a shot or landing without a burst ends it, unless the landing starts a pull.

## Chain

A track is a centripetal Catmull-Rom curve, stored as one spot (position in 16ths of a pixel, heading, flags) per pixel of length. A seed has one distance `d`
along it. Seeds are ordered from the front; `linked` means touching the one behind, so a segment is a run of linked seeds. Per step, from the rear to the front:

1. The last seed moves on (or all move back: Rewind, full bar, combo push).
2. A linked seed is placed right before the one behind it. Distance = half of both widths; a new seed's width grows from 0 to 14 px in 0.1 s, which slides the neighbours apart.
3. The last seed of any other segment stands still, or accelerates backwards if the seed behind the gap has its colour. On contact they link, and a group of three bursts as a combo.
   The gap remembers the combo's step, so separate gaps count separately.

Shots are swept: distance to every seed's circle along the ray, so speed does not matter. A shot touches at 13 px, less than a seed, to let it thread narrow gaps.
Where tracks cross, the later part is a bridge. Seeds below bridges and slabs are clipped by a bit mask and cannot be hit.

## Points

Seed 10. Combo 100 x step. Streak from the 5th shot: 50 + 10 x shots. Gap 500 (as narrow as a seed) to 50 (90 px or more), paid when the shot lands. Coin 500; the shot flies on.
Beating the target time: 100 + 10 per second. An extra life per 50,000 points: in the adventure counted over cleared levels, when a level is cleared; in Endless at once.

## Power-ups

About every 11 s one seed is marked for 10 s; bursting it helps. Rewind: back at 70 px/s for 2 s. Slow: half speed for 6 s. Focus: 800 px/s shots and an exact line for 8 s.
Blast: everything within 40 px, which also sets off other marks. Rings round the owl count down.

## Modes

- **Adventure:** 24 levels in 4 chapters; clearing one unlocks the next. Lives and points carry over. Without lives the run ends, and the next one starts at the same level. The finales have two tracks and are slower, since twice the seeds arrive.
- **Endless:** any unlocked level. Each full bar is a wave: 8% faster (up to 30 px/s) and one more colour, up to six. A lost life restarts the wave and keeps the score. Restarting or leaving ends the run and its score counts.

## Levels

The format is explained at the top of `owlwell_levels.txt`, which `#embed` puts into the firmware. `make check` enforces: length 900 to 1,400 px, bends of at least 14 px radius, 37 px between owl and track, entry from
outside, colours per chapter, rising goals from 1,000 to 4,000, and that an automatic player can win every level.

Two automatic players tuned the difficulty: a skilled one (0.3 s to think, 1.2 degrees off) wins nearly always, in 35 to 120 s; a beginner (0.9 s, 2.5 degrees) wins chapter 1, most of chapter 2, some of
chapter 3 and hardly any of chapter 4. `OWLWELL_RUNS=20 make check` plays more games. Real people are slower at finding a shot, so expect 1 to 3 minutes.

## Look

Dark blue-grey stone per chapter: rings of slabs, bricks with brass rings, mossy slabs, cracked slabs with constellations. The background is drawn once per level into `bg`.
Seeds are drawn from a small table (pixel to place on the ball) with the symbol moved round by the distance rolled; four symbols go round a seed. Colours and symbols: gold star, red ring, blue bar, green leaf,
purple cross, white dot. The front three seeds of each chain are drawn last, so nothing hides them. The typeface is 9 px high.

The title follows the user's picture "Aztec A Sun wheel": OWLWELL in bronze blocks of 5 px over a stone sun wheel, 100 px in radius around (160, 150). From the outside in: 40 teeth (every fifth
gold), the groove at radius 77 in which the seeds roll with a soft light around them, 20 fields with signs (pyramid, dots, ray, bars, diamond, in turn), and the owl's face, built from steps, whose eyes
wander and blink. The PLAY sign hides where the seeds come from and go to. `draw_wheel()` works it all out per pixel from radius and angle.
The owl to aim with is the same stone face (`make_owl()`), beak towards the shot, with the next seed between its ears; it turns on a small sun wheel of 20 teeth. The icon in the badge's menu is the wheel in miniature.

## Saving

`save.c`: levels cleared, the run (lives, level, points), the four best runs per mode, a best score per level. Written after every level and lost life. Full flash sectors are
copied to a second one, which counts only once it is complete; `test_bunny.c` cuts the power at every step of that.

## Performance

Instructions counted in QEMU (Cortex-M33), not timed on the badge. The milliseconds assume 1.3 cycles per instruction at 120 MHz.

| Per frame | Instructions | CPU | LCD transfer |
| --- | --- | --- | --- |
| 70 seeds | 1.3 million | 14 ms | less than below |
| 150 seeds, Slow, alarm and a blast at once | 2.3 million | 25 ms | 16 ms (52% of the screen) |

So the extreme case is about 24 fps, **below the 30 fps asked for**. The automatic players never had more than about 110 seeds. If it is too slow on the badge, first drop `draw_glow()` (0.4 million); 240 MHz (see `badge.c`) would also do.
Opening a new level takes about 1 s (up to 100 million instructions). A press on the map takes 5 to 7 million, about 70 ms: `find_stars()` avoids loading the chapter's
other levels, `find_bridges()` skips stretches that are too far apart, and the sky is worked out for every eighth pixel. RAM: about 78 KB; the whole firmware leaves only 2.5 KB free.
