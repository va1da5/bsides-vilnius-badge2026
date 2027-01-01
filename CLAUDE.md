# BSides Vilnius 2026 badge

Goal: turn the badge into a small Game Boy style console: welcome animation, menu, several games.
Done and confirmed on the real badge (2026-12-29): the hardware self test (LCD, LEDs, buttons, IMU).
Splash, menu and all seven games are tested and working (confirmed by the user, 2027-01-01): Tilt Maze, Bunny Run, Blackjack, Moon Cave, Hover Havoc,
Owlwell and Aether Orb. Frame rates on the badge are not measured.
**Not yet confirmed on the badge**: Patch Night (`patch.c`, pinball, written 2027-01-01), the button history in SysTick (`badge_held_at()`), Cosy Room (`room.c`, temperature and humidity), the menu's battery icon and the add-on text.

## Layout

- `./`: badge repo fork (git, one upstream commit). The stock app needs CubeMX-generated
  ThreadX/USBX/LVGL code that is not in the repo, so it does not build as is.
- `./gamebox/` (was `selftest/`): our bare-metal firmware. Reuses pin, clock, SPI, DMA, LED and IMU
  code from `./Core`. `main.c` = splash and menu, `maze.c` = Tilt Maze, `bunny.c` = Bunny Run, `blackjack.c` = Blackjack, `moon.c` = Moon Cave, `hover.c` = Hover Havoc (`hover_rings.h` = its track data, generated once from the sandbox's `rings.ts`), `owlwell.c` = Owlwell (`OWLWELL.md` = its design document, `owlwell_tuning.h`, `owlwell_levels.txt`, `owlwell_font.h`), `aether.c` = Aether Orb (`AETHER.md` = its design document, `aether_levels.txt`), `patch.c` = Patch Night's pictures and screens with `patch_physics.c`, `patch_rules.c`, `patch_table.h` and `patch_tuning.h` (`PATCH_NIGHT.md` = its design document), `room.c` = Cosy Room, `pause.c` = holding MENU pauses, then leaves, `save.c` = best scores and maze level in flash, `selftest.c` + `ui.c` = self test,
  `lcd.c` = framebuffer and drawing, `badge.c` = all hardware access, `shim/tx_api.h` = ThreadX stand-in,
  `test/` = fake display, IMU and buttons that run the real code on the PC and write `build/*.ppm` screenshots.
  `web/` = browser build (Emscripten): `web.c` replaces `badge.c`, `badge.js` is the page's side, `serve.py` rebuilds on every page load.
- `./gamebox/stock-backup.bin`: full 2 MB dump of the stock firmware, the only way back to it.
  Never delete or overwrite. Restoring is untested. sha256 `d8542f2cfa845e8403db50350ea1ce60eef53991d5baed8d4bca20ed03fbcaf2`
- `./Other/circuit/bsv2026-v1.0.pdf`: schematic. `IMG_4577.jpg`: photo of the front.
- Our only change to upstream code: LED colour order in `Core/Src/led.c`.

## Adding a game

Write `mygame.c` with `void mygame_run(void)` that returns when `play_frame()` reports `BTN_EXIT`, declare it in `games.h`,
add a line to `games[]` in `main.c` (the menu scrolls) and add the file to
`SRC` in the Makefile and to the `check` rule. Each frame: read `badge_tilt()`, draw into `fb`, then call
`play_frame()`. It blocks while MENU is held or the game is paused, returns `BTN_EXIT` to leave and `BTN_MENU` after a click (no game uses
clicks yet). Take game time from `play_ms()`, which stands still meanwhile. Title and result screens use plain `badge_frame()`, which sends the changed tiles, waits (50 fps cap) and returns newly pressed buttons
(collected by SysTick every 20 ms, so slow frames miss none). `rnd()` and its seed `rng` are shared from `maze.c`.

The badge's buttons carry no names. So every screen, also during play, must show what each button does in a label right above that button, and no text on screen
may name a button: write "HOLD BRAKE", not "HOLD RIGHT". Leave out buttons that do nothing, and change the labels when a setting changes the controls. Use `button_hints()` (`games.h`), or the game's
own style as in `key_box()` of `patch.c` and `aether.c`. The names MENU, UP, DOWN, LEFT and RIGHT are only for code and documents.

Create a game design document that tracks its specifications, mechanics, and any other relevant information required in case the game needs to be recreated from it.

Add the game to `gamebox/GALLERY.md`, at its place in the menu: a short description and three screenshots that show play, not only menus. Save them in the game's test
with `save("build/mygame_x.ppm")`, link them as `imgs/gallery/mygame_x.png`, run `make check`, then `make gallery`, look at the PNGs and commit them too.
Do the same when a game's look changes or a game is renamed, moved in the menu or removed (then also delete its PNGs).

## Build and flash (from `./gamebox`)

The host has no ARM compiler; build in a container:

    podman build -t badge-toolchain .      # once
    podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox badge-toolchain make -j8
    make check                             # on the host
    make gallery                           # on the host, after make check: refreshes the pictures in GALLERY.md
    make web-serve                         # on the host: browser build at http://localhost:8000
    make web-phone                         # the same for phones in the network, HTTPS on port 8443
    make web-deploy                        # the user runs this: publishes the browser build on Cloudflare Pages
    podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox docker.io/emscripten/emsdk:7.0.5 make web-check  # browser build, random play in every game
    sudo make flash                        # the user runs this, badge in DFU mode

DFU mode: USB in the "power+data" port, badge off, hold the left-most button (MENU = BOOT0), turn on.
Power cycle after flashing. The bootloader is in ROM, so a bad flash is always recoverable.
Backlight blinking: fast = crash (HardFault), slow = `Error_Handler`.

The PC test makes the screenshots: native code, `test/panel.c` plays the display. QEMU only counts instructions per frame, on a generic Cortex-M33 board with the
display stubbed; it cannot run `gamebox.bin` (no STM32H5 model) and its harness is not in the repo. Both are described under "Test without the badge" in `gamebox/README.md`.

## Hardware

STM32H563RIT6: Cortex-M33 with FPU, 2 MB flash, 640 KB RAM. Our firmware runs it at 120 MHz (to save battery; PLL1 from CSI, set in `badge.c`, confirmed on the badge 2026-12-30; stock: 64 MHz); the chip allows up to 250 MHz.

| Part                              | Connection                                                                                                              | Notes                                                                                                                                      |
| --------------------------------- | ----------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------ |
| LCD ST7789T3                      | SPI3 at 40 MHz (stock: 20); SCK PC10, SDA PB2, CS PA15, DC PC0, RST PD2, backlight PB4 (high = on)                      | 320x240 landscape: MADCTL 0xA0, inversion on, RGB565 big-endian                                                                            |
| 14 LEDs (SK6805, WS2812 protocol) | SPI1 at 4 MHz + GPDMA1 channel 1, MOSI PA7                                                                              | #1 to #7 run down the left side, #8 to #14 **up** the right side. Sent as **G, R, B**; 4 SPI bits per LED bit; `show_led()`                |
| IMU LSM6DSV                       | SPI2 at 8 MHz; SCK PB13, MOSI PC1, MISO PC2, CS PA3                                                                     | WHO_AM_I 0x70. Screen right = -Y, screen down = +X, flat = Z about -1000 mg (measured). Works, although the schematic says "FAULTY SENSOR" |
| Buttons, left to right            | MENU PB6 (active **high**), UP PC8, DOWN PC7, LEFT PB15, RIGHT PB14 (active low, pull-ups)                              | Bits 0 to 4 of `badge_buttons()`                                                                                                           |
| Temperature/humidity GXHT30       | I2C2 at 100 kHz, address 0x44; SCL PB10, SDA PB12, 4.7k pull-ups                                                        | `badge_air()`, via `Core/Src/environ.c`; not yet confirmed on the badge. The driver ignores the CRC                                        |
| Battery                           | Voltage on PB0 (ADC1 channel 9) through a 10k/33k divider, PC4 low = divider on; PA4 low = charging (needs the pull-up) | `badge_battery()`; not yet confirmed on the badge. No fuel gauge chip and no USB detection: "full" and "unplugged" look the same on PA4    |
| Add-on port (J2)                  | I2C3 at 100 kHz: SDA PC9, SCL PA8; SPI6: MOSI PB5, SCK PC12; no pull-ups on the badge, we turn on the chip's weak ones  | Segment add-on: HT16K33A at 0x70, 6 digits of 14 segments, last digit at RAM address 0 (all from `Core/Src/segment.c`). Stock also expects an EEPROM at 0x50. `badge_addon_text()`; not yet confirmed on the badge |
| Not used by our firmware          | add-on port SPI6, USB PA11/PA12                                                                                  | Drivers in `Core/Src`, untested by us                                                                                                      |

## Gotchas

- Browser build: see "Try it in the browser" in `gamebox/README.md`. It takes its files from `SRC`, so new games need nothing extra. A new function in `badge.h`
  needs a twin in `web/web.c` (and in the fake badge in `test/`). `test/panel.c`, the fake ST7789, is shared with `make check`. CPU speed is not simulated. Its 16 KB
  stack check is only a hint: WebAssembly keeps most locals elsewhere.
- ST's linker template gives 1 KB of stack and startup enforces it through MSPLIM, which crashed the first
  build. The Makefile raises it to 16 KB. `fb`, `shown` and `bg` use 460 of 640 KB RAM, everything together 653.4 of 655.4 thousand bytes: **2.0 KB are free**, so the next game must share memory with another one. Keep big buffers static; the PC test cannot catch stack overflows.
- A full-screen redraw takes at least 31 ms at 40 MHz (61 ms at the stock 20). `lcd_flush()` therefore sends only
  changed 16x8 tiles. 40 MHz is confirmed on one badge; if another shows a corrupted picture, set `PLLQ` to 12 in `badge.c` for 20 MHz. `lcd.c` blocks while sending; the stock code sends pixels by DMA.
- `imu_probe()` in `badge.c` keeps CS and SCK driven between transfers and tries SPI mode 0, then 3.
- `shim/tx_api.h` sleeps 10 ms per tick, like the stock firmware: `environ.c` needs its 2 ticks to outlast the sensor's 15 ms measurement.
- On the STM32H5, reading the factory area (0x08FFF800: calibration, chip ID) with ICACHE on is a HardFault. `battery_init()` reads it before `MX_ICACHE_Init()`.
- `%f` prints nothing in the firmware (newlib-nano) but works in the PC test: print tenths with integers.
- The backlight uses the most power (about 80 mA by the schematic). `badge_backlight()` dims it with TIM3 PWM and `badge_idle()` sleeps (WFI) for slow
  screens; Cosy Room uses both. `badge_frame()` sleeps between frames too. None of this is confirmed or measured on the badge yet.
- newlib-nano's `memcpy` copies single bytes, and GCC turns plain copy loops into it. `lcd_restore()` avoids both; do the same for big copies made every frame.
- Blackjack is a port of `/media/vaidas/storage/development/javascript/bsides2026-badge-games-sandbox/src/games/blackjack`, whose `DESIGN.md` has the rules,
  timings and decisions. It redraws `fb` fully each frame: about 1.0 million instructions, 1.4 at worst (counted in QEMU, not timed on the badge).
  It saves 1 to 4 records per round, so it fills the save sector far sooner than the other games.
- Moon Cave is a port of `src/games/moon-cave` in the same sandbox; its `DESIGN.md` has the rules, cave generator and numbers. Feel is set by the
  defines at the top of `moon.c`. It redraws `fb` fully each frame: about 1.0 million instructions including the tile comparison, 1.4 at worst (counted in
  QEMU, not timed on the badge), and sends about 20% of the screen. If too slow, drop the far wall in `draw_cave()` first.
  The sentinel is easier than in the sandbox, because the user found its missiles nearly impossible to evade: missiles fly at 50 px/s (not 78), turn by 1.1 rad/s
  and live 12 s, at most two are in the air (the user chose two over one), and touching the eye pushes but costs no hull. Keep speed / turn at about 45 px, or they circle inside the eye.
  LED levels are the sandbox's divided by about 3.5. `make check` flies 30 caves down to 750 m past both bosses; the autopilot ignores
  creatures, so it proves that the caves can be crossed, not that the difficulty is right. Things added while `step()` walks them must survive that step.
- Hover Havoc is a port of `src/games/hover-havoc` in the same sandbox; its `DESIGN.md` has the rules, tracks and numbers, also what the user asked for or rejected.
  C and TypeScript frames were compared pixel by pixel on all tracks: only half-pixel text positions and haze rounding differ. Feel is set by the defines at the
  top of `hover.c`. It redraws `fb` fully each frame: about 0.8 to 1.2 million instructions without the tile comparison
  (sampled in QEMU, not timed on the badge), and sends 49 to 57% of the screen (PC measurement). If too slow, lower `VIEW` or skip far things in `draw_scene()`.
  What stands beside the road is computed by `things_at()` from a hash, not stored. The user wants no real circuit named anywhere, and the
  notice in `hover_rings.h` must stay (also in `LICENSES.txt`). Its 21 saved scores depend on the order of `tracks[]` and `vehicles[]`.
- Owlwell: read `gamebox/OWLWELL.md` first. It has its own pause menu and does not use `pause.c`; the user rejected tilt for aiming. Levels are data (`owlwell_levels.txt`, embedded with `#embed`, which needs GCC 15 or newer); `make check` tests their geometry and lets
  an automatic player win each one. It redraws `fb` fully each frame: 1.3 million instructions with 70 seeds, 2.3 at worst with 150 (QEMU, not timed on the badge).
- Aether Orb: read `gamebox/AETHER.md` first. It has its own pause menu and does not use `pause.c`. Its whole world lives in `bg` (`world_t`), so a level has at most 560 tiles. Levels are data
  (`aether_levels.txt`, `#embed`); after changing them or the defines at the top of `aether.c`, `make check` must still finish every level. The user's brief asks that the held angle becomes level at each start, unlike Tilt Maze;
  the settings can turn that off. It redraws `fb` fully each frame: about 1.5 million instructions, 2.2 at worst (QEMU, not timed on the badge).
- Patch Night: read `gamebox/PATCH_NIGHT.md` first. It has its own pause menu and does not use `pause.c`. Its world, with a 200 px wide picture of the table, lives in `bg`. After changing
  `patch_table.h` or the physics numbers, `make check` must still reach every shot, lose no ball and give the outlanes at most half of the drains. Shots have only 14 to 30 ms of timing,
  so the flippers use `badge_held_at()` (buttons per ms), not `badge_frame()`'s presses. It uses `badge_tilt()`; the handoff's derived tilt signs were the opposite of the measured ones.
- IMU interrupts are unused. The schematic puts INT1 on PA1, but `main.h` says PA0: check before relying on taps.
- `./Core/Src/main.c` has CRLF line endings, and `NOTICE_ME` in it is a conference CTF challenge.
- `Drivers/` and `build/` are gitignored; `make` re-downloads the latest ST HAL (built with 1.7.0).
- Maze feel is set by `ACCEL`, `DRAG`, `BOUNCE`, `DEAD_ZONE` at the top of `maze.c`. Changing the maze generator
  or ball and hole sizes needs `make check`: an automatic player
  plays levels 1 to 200 through the real physics; 1 to 100 must all finish (142 and 180 beat it, by its own clumsiness
  or not is unknown).
- Maze machines (`RING`, `TURNSTILE`) fill 2x2-cell chambers that `carve()` forces onto the route. Ghost tracks hug
  one side of the corridor so the ball can pass. `draw_scene()` restores the floor from `bg`, then redraws what moves.
- In Tilt Maze flat is always level; the user disliked automatic calibration to the holding angle. Holding an arrow for a second re-levels;
  a tap used to, and accidental taps made the ball pull to one side for the rest of the session.
- Bunny Run feel is set by the defines at the top of `bunny.c`; `make check` proves that 40 random worlds can be crossed for
  400 rows with one move per 0.3 s. Neighbouring river lanes must drift in opposite directions, fences never follow water or a fox's row,
  and a fence next to a tractor lane keeps a hole that hay cannot block (`add_fence()`; tractors never drive in neighbouring lanes).
  Anything that reacts to the bunny (fox, sinking pad) keeps its state in `b`, not in the rows: the test explores many bunnies in one world.
  Everything on a timer (geyser, bridge, bales, wind) is computed from `now`. In a row, `open` = columns to stand on,
  `holes` = fence holes or geyser vents. Colours go through `shade()` (haze and night); use `light()` for things that glow.
- Bunny Run redraws `fb` fully each frame, but about 11% of the screen is sent while standing and 53% while scrolling (PC measurement).
- The reached maze level, Bunny Run's, Moon Cave's and Hover Havoc's best scores and Blackjack's chips and record survive power off: `save.c` appends records to one of the last
  two flash sectors (0x081FC000, empty in the stock dump) and copies them to the other when it is full; `make flash` touches neither. `NMI_Handler` in `badge.c` must stay:
  reading a half-written record raises an ECC NMI, and without it the badge would hang at every such read.
