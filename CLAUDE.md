# BSides Vilnius 2026 badge

Goal: turn the badge into a small Game Boy style console: welcome animation, menu, several games.
Done and confirmed on the real badge (2026-12-29): the hardware self test (LCD, LEDs, buttons, IMU).
Splash, menu and the first game, Tilt Maze, run on the badge too.
Bunny Run (second game, `bunny.c`, with railways, lily pads, foxes, carrots, ice, swamp, geysers, drawbridge, tractor, crocodile, police, night and wind), the scrolling menu, button reading in SysTick, saving the best score, maze ghosts, rotating rings, turnstiles, Blackjack (`blackjack.c`), Moon Cave (`moon.c`) and Cosy Room (`room.c`, temperature and humidity) and the menu's battery icon are written and tested on the PC, **not yet confirmed on the badge**.

## Layout

- `./`: badge repo fork (git, one upstream commit). The stock app needs CubeMX-generated
  ThreadX/USBX/LVGL code that is not in the repo, so it does not build as is.
- `./gamebox/` (was `selftest/`): our bare-metal firmware. Reuses pin, clock, SPI, DMA, LED and IMU
  code from `./Core`. `main.c` = splash and menu, `maze.c` = Tilt Maze, `bunny.c` = Bunny Run, `blackjack.c` = Blackjack, `moon.c` = Moon Cave, `room.c` = Cosy Room, `save.c` = best scores and maze level in flash, `selftest.c` + `ui.c` = self test,
  `lcd.c` = framebuffer and drawing, `badge.c` = all hardware access, `shim/tx_api.h` = ThreadX stand-in,
  `test/` = fake display, IMU and buttons that run the real code on the PC and write `build/*.ppm` screenshots.
- `./gamebox/stock-backup.bin`: full 2 MB dump of the stock firmware, the only way back to it.
  Never delete or overwrite. Restoring is untested. sha256 `d8542f2cfa845e8403db50350ea1ce60eef53991d5baed8d4bca20ed03fbcaf2`
- `./Other/circuit/bsv2026-v1.0.pdf`: schematic. `IMG_4577.jpg`: photo of the front.
- Our only change to upstream code: LED colour order in `Core/Src/led.c`.

## Adding a game

Write `mygame.c` with `void mygame_run(void)` that returns when MENU is pressed, declare it in `games.h`,
add a line to `games[]` in `main.c` (the menu scrolls) and add the file to
`SRC` in the Makefile and to the `check` rule. Each frame: read `badge_tilt()`, draw into `fb`, then call
`badge_frame()`, which sends the changed tiles, waits (50 fps cap) and returns newly pressed buttons
(collected by SysTick every 20 ms, so slow frames miss none). `rnd()` and its seed `rng` are shared from `maze.c`.

## Build and flash (from `./gamebox`)

The host has no ARM compiler; build in a container:

    podman build -t badge-toolchain .      # once
    podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox badge-toolchain make -j8
    make check                             # on the host
    sudo make flash                        # the user runs this, badge in DFU mode

DFU mode: USB in the "power+data" port, badge off, hold the left-most button (MENU = BOOT0), turn on.
Power cycle after flashing. The bootloader is in ROM, so a bad flash is always recoverable.
Backlight blinking: fast = crash (HardFault), slow = `Error_Handler`.

## Hardware

STM32H563RIT6: Cortex-M33 with FPU, 2 MB flash, 640 KB RAM. The code runs it at 64 MHz (HSI); the chip allows up to 250 MHz.

| Part                              | Connection                                                                                                   | Notes                                                                                                                                      |
| --------------------------------- | ------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------ |
| LCD ST7789T3                      | SPI3 at 20 MHz; SCK PC10, SDA PB2, CS PA15, DC PC0, RST PD2, backlight PB4 (high = on)                       | 320x240 landscape: MADCTL 0xA0, inversion on, RGB565 big-endian                                                                            |
| 14 LEDs (SK6805, WS2812 protocol) | SPI1 at 4 MHz + GPDMA1 channel 1, MOSI PA7                                                                   | #1 to #7 run down the left side, #8 to #14 **up** the right side. Sent as **G, R, B**; 4 SPI bits per LED bit; `show_led()`                |
| IMU LSM6DSV                       | SPI2 at 8 MHz; SCK PB13, MOSI PC1, MISO PC2, CS PA3                                                          | WHO_AM_I 0x70. Screen right = -Y, screen down = +X, flat = Z about -1000 mg (measured). Works, although the schematic says "FAULTY SENSOR" |
| Buttons, left to right            | MENU PB6 (active **high**), UP PC8, DOWN PC7, LEFT PB15, RIGHT PB14 (active low, pull-ups)                   | Bits 0 to 4 of `badge_buttons()`                                                                                                           |
| Temperature/humidity GXHT30       | I2C2 at 100 kHz, address 0x44; SCL PB10, SDA PB12, 4.7k pull-ups | `badge_air()`, via `Core/Src/environ.c`; not yet confirmed on the badge. The driver ignores the CRC |
| Battery | Voltage on PB0 (ADC1 channel 9) through a 10k/33k divider, PC4 low = divider on; PA4 low = charging (needs the pull-up) | `badge_battery()`; not yet confirmed on the badge. No fuel gauge chip and no USB detection: "full" and "unplugged" look the same on PA4 |
| Not used by our firmware          | add-on port I2C3 + SPI6, USB PA11/PA12 | Drivers in `Core/Src`, untested by us                                                                                                      |

## Gotchas

- ST's linker template gives 1 KB of stack and startup enforces it through MSPLIM, which crashed the first
  build. The Makefile raises it to 16 KB. `fb`, `shown` and `bg` use 460 of 640 KB RAM, everything together 509. Keep big buffers static; the PC test cannot catch stack overflows.
- A full-screen redraw takes at least 61 ms at 20 MHz (about 16 fps). `lcd_flush()` therefore sends only
  changed 16x8 tiles. A faster SPI3 clock is untested. `lcd.c` blocks while sending; the stock code sends pixels by DMA.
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
  LED levels are the sandbox's divided by about 3.5. `make check` flies 30 caves down to 750 m past both bosses; the autopilot ignores
  creatures, so it proves that the caves can be crossed, not that the difficulty is right. Things added while `step()` walks them must survive that step.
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
- The reached maze level, Bunny Run's and Moon Cave's best scores and Blackjack's chips and record survive power off: `save.c` appends records to the last
  flash sector (0x081FE000, empty in the stock dump), which `make flash` does not touch. `NMI_Handler` in `badge.c` must stay:
  reading a half-written record raises an ECC NMI, and without it the badge would hang at every such read.
