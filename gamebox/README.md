# Badge Game Box

> **Disclaimer**: This was mostly made with Claude Code.

Bare-metal firmware for the BSides Vilnius 2026 badge: a welcome animation, a game menu, Tilt Maze, Bunny Run, Blackjack,
Moon Cave, Hover Havoc, Owlwell, Aether Orb, Patch Night (pinball), Cosy Room (temperature and humidity) and a hardware self test. No CubeMX, ThreadX or LVGL needed; pin, clock, SPI and DMA setup is reused from `../Core`.

**Status:** the first seven games are tested and working. Patch Night is tested on the PC and in the browser build only. It, Cosy Room, the battery icon and the add-on text are not yet confirmed on the badge.

**What do the games look like?** See the [gallery](GALLERY.md).

**Want to make your own game?** [MAKE_A_GAME.md](MAKE_A_GAME.md) leads from the idea to the badge with the help of AI, no programming knowledge needed.

**Downloaded `gamebox.bin` from GitHub?** Skip the build and go to [Load it onto the badge](#load-it-onto-the-badge).

## Build

There is one build, already optimised (`-O2`), so it is the release build. The ARM compiler runs in a container; your computer
only needs Git, Podman and dfu-util. The first build needs internet access: it downloads ST's chip libraries.

1. Install the tools:

   sudo dnf install git podman dfu-util # Fedora
   sudo apt install git podman dfu-util # Debian, Ubuntu
   brew install git podman dfu-util && podman machine init && podman machine start # macOS, not tested

2. Get the code. The submodule and STM32CubeMX from the main README are not needed.

   git clone https://github.com/va1da5/bsides-vilnius-badge2026.git
   cd bsides-vilnius-badge2026/gamebox

3. Create the compiler image, once (about 2.4 GB):

   podman build -t badge-toolchain .

4. Build:

   podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox badge-toolchain make -j8

The result is `build/gamebox.bin`, about 250 KB. Compiler warnings about `imu.c` and `_close`, `_read` and similar are harmless.
After changing the code, repeat only step 4.

Without a container, on Fedora: `sudo dnf install make gcc arm-none-eabi-gcc-cs arm-none-eabi-newlib`, then `make`.
`make check` runs the screen and game code on the PC (needs `make` and `gcc`, takes about a minute).

## Try it in the browser

The same C code also builds for the browser, so a change can be tried without loading it onto the badge. From `gamebox/`:

    make web-serve

Open http://localhost:8000 and leave the command running. After changing the code, just reload the page: it rebuilds what changed in a few seconds, and
shows the compiler's errors instead if there are any. http://localhost:8000/#bunny-run starts that game directly (its name in the menu, with `-` for spaces).

- Keys: arrows, Esc or M for MENU, WASD to tilt. Or click the buttons and drag the board. The sliders set the air sensor and the battery.
- `printf` goes to the browser's console, and so does a crash, with the names of the C functions. A loop without `badge_frame()` or `play_frame()` freezes the tab.
- Scores are kept in the browser. To erase them, run `localStorage.clear()` in the console and reload.
- Sending pixels takes as long as on the badge, but the CPU is much faster: a game that computes a lot can be smooth here and slow on the badge.
- It does not emulate the chip: `badge.c` (pins, clocks, sensors, flash) is replaced by `web/web.c`, so test changes to it on the badge.

How this works, its limits and how to add sensors: [WEB.md](WEB.md).

### On a phone

    make web-phone

It prints an address such as `https://192.168.1.20:8443`. Open it on a phone in the same Wi-Fi and accept the certificate warning: the certificate is
made on this computer, and phones give the motion sensor to HTTPS pages only. An iPhone asks for the sensor after the first tap. Tilting the phone then tilts
the badge. Lock the phone's rotation, or the picture turns while you play. Reloading rebuilds, as on the computer. Anyone in the network can open the page while this runs; Ctrl+C stops it.
If the phone cannot connect, the computer's firewall may block port 8443, or the Wi-Fi may keep devices apart (guest networks often do).

### Publish it

`make web-deploy` runs `make web-check` and, if that passes, puts the page on [Cloudflare Pages](https://pages.cloudflare.com/), where anyone can open it.
It needs Node.js (for `npx`) and a Cloudflare account. Once, before the first time:

    npx wrangler@4 login
    npx wrangler@4 pages project create bsides-vilnius-badge2026 --production-branch main

Then, for every new version:

    make web-deploy

It prints the address of this version; the lasting one is normally https://bsides-vilnius-badge2026.pages.dev (Cloudflare adds a few letters if the name is taken).
Phones get the motion sensor there without a certificate warning. For another project: `make web-deploy PAGES_PROJECT=name`.

### Without the server

Two more targets run inside the container: `make web` only builds (any web host can serve `build/web`), `make web-check` plays every game with random buttons:

    podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox docker.io/emscripten/emsdk:7.0.5 make web-check

## Test without the badge

Two tools, each faking a different part of the badge. Neither runs `gamebox.bin` itself: QEMU has no model of the STM32H5 or of this board.

|                     | `make check`                                   | QEMU                                  |
| ------------------- | ---------------------------------------------- | ------------------------------------- |
| Answers             | Do the games work, and what do they look like? | How much work is a frame for the CPU? |
| Processor           | none: the C code is compiled for the PC        | emulated Cortex-M33, the badge's core |
| LCD                 | fake ST7789 that keeps the picture             | stub that only counts pixels          |
| Buttons, tilt, time | scripted or automatic players, fake clock      | fixed values or a scripted tilt       |
| Result              | pass or fail, screenshots in `build/*.ppm`     | instructions per frame                |

### Screenshots and the fake LCD

`make check` runs the real menu, games and `lcd.c`, and replaces what is below them:

1. A game draws into the framebuffer `fb`, and `lcd_flush()` sends the changed 16x8 tiles, as on the badge.
2. `lcd.c` includes `test/spi.h` instead of ST's `spi.h`, so `HAL_SPI_Transmit()` and the DC pin lead to `test/panel.c`.
3. `panel.c` acts as the ST7789: DC low is a command, DC high its data. It understands the column and row window (`0x2A`, `0x2B`) and pixel writes
   (`0x2C`, `0x3C`), and stores the pixels in `panel[240][320]`. It stops the test if a window is off the screen or gets too many pixels.
   Other commands, such as rotation and inversion, are ignored.
4. `save()` in `test/test_games.c` writes `panel` as a PPM picture. It shows what the display received, not what the game meant to draw, so a
   tile that was not sent is visible as a mistake.

For a new screenshot, call `save("build/mygame.ppm")` in a test after `badge_frame()` or `lcd_flush()`. To get a PNG: `magick build/mygame.ppm mygame.png` (ImageMagick).
`make gallery` does that for every picture named in [GALLERY.md](GALLERY.md): `imgs/gallery/mygame.png` comes from `build/mygame.ppm`. Run it after `make check`.

### Counting instructions in QEMU

QEMU's `mps2-an505` is a generic ARM board with a Cortex-M33. It stands in for the processor only, so a small test program is built around
one game. That program is **not in the repo**; it was written anew for each game. It needs:

- **Game:** `#include "mygame.c"`, linked with the real `lcd.c` and built with the firmware's CPU options and `-O2`.
- **LCD:** `HAL_SPI_Transmit()` that adds up the pixels and throws them away. The tile comparison is thus counted, the transfer is not. No picture comes out.
- **Other hardware:** empty `badge_...()` functions, and `save_load()`, `save_store()` and `rnd()` if the game uses them.
- **Start-up:** own vector table and linker script, with code at `0x10000000` and RAM at `0x38000000`. Switch on the FPU, copy `.data` and clear `.bss` before `main()`.
- **Measuring:** read SysTick before and after a frame. With `-icount shift=0` each instruction takes 1 ns of emulated time and the board's clock runs at 20 MHz,
  so one tick is 50 instructions. SysTick has 24 bits: take differences modulo 2^24, about 800 million instructions at most.
- **Output:** `printf` through semihosting (`--specs=rdimon.specs`, and call `initialise_monitor_handles()` first).

Build it in the toolchain container, then run it on the PC (Fedora: `sudo dnf install qemu-system-arm`):

    qemu-system-arm -M mps2-an505 -nographic -semihosting -icount shift=0 -kernel bench.elf

To estimate the time on the badge we assume 1.3 cycles per instruction at 120 MHz: 1.5 million instructions are about 16 ms. Add the LCD transfer, at least 31 ms for a
full screen. QEMU does not model flash wait states, the cache or SPI speed, so only the badge gives real frame rates. Results: [OWLWELL.md](OWLWELL.md), [AETHER.md](AETHER.md), [PATCH_NIGHT.md](PATCH_NIGHT.md).

## Load it onto the badge

You only need the file `gamebox.bin`: no source code, no compiler.

1.  Install dfu-util, the program that writes to the badge:

    sudo dnf install dfu-util # Fedora
    sudo apt install dfu-util # Debian, Ubuntu
    brew install dfu-util # macOS, not tested; leave out "sudo" below

2.  Open a terminal in the folder with `gamebox.bin`:

    cd ~/Downloads # downloaded from GitHub
    cd build # built it yourself, from gamebox/

3.  Start the badge in DFU (firmware update) mode: connect USB to the port marked "power+data", turn the badge off, hold the left-most
    button and turn it on. The screen stays blank.
4.  Check that the computer sees it. The list must contain `[0483:df11]`:

        sudo dfu-util -l

    Nothing there? Repeat step 3, and try another cable: some only charge.

5.  Recommended the first time: save what is on your badge now, to be able to go back.

    sudo dfu-util -d 0483:df11 -a 0 -s 0x08000000:0x200000 -U ~/my-badge.bin

6.  Write the firmware. Do not change the address, and do not unplug the badge until it finishes:

    sudo dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D gamebox.bin

7.  Turn the badge off and on. The welcome animation appears, then the menu.

To update later, repeat steps 2 to 4, 6 and 7; saved scores stay.

On Windows, [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html) should do it without dfu-util: after step 3 choose
USB, connect, open `gamebox.bin`, set the start address to `0x08000000`, download. Not tested.

To go back, write `~/my-badge.bin` instead of `gamebox.bin` in step 6. No backup? Use [stock-backup.bin](stock-backup.bin), a copy of
the stock firmware from another badge. Not tested yet; both also replace the saved scores.

DFU mode lives in the chip's ROM, so a bad firmware can always be replaced this way.

## Playing

- **Menu**: UP and DOWN choose, RIGHT plays. The battery icon is a rough estimate from the voltage; a lightning bolt means charging, when it reads high.
- **MENU in the games**: hold it and a bar fills while the game stands still. Let go in the first half (0.5 s) and the game goes on, let go in the
  second half to pause (any arrow continues), keep holding to the end (1 s) to leave. On title and result screens a click leaves. Owlwell, Aether Orb and Patch Night have their own pause menus instead.
- **Tilt Maze**: tilt to roll the ball to the rainbow target. Falling into a hole or touching a ghost sends it back to the start. Lying flat is level;
  to play at another angle, hold the badge that way and keep any arrow button pressed for a second until "ANGLE SET" appears (lasts until you leave). The level you reached is saved.
  Next time, RIGHT goes on from there and LEFT starts over; the saved level is replaced once you clear level 1. Level 2 adds a ghost, 3 a rotating ring
  (slip in through the opening, avoid the pit, leave by another corner), 4 a turnstile (ride it round); from 7 on,
  levels mix everything.
- **Bunny Run**: the four arrows hop forward, back, left and right; one point per new row, five per carrot. Dodge cars, ride logs across rivers,
  cross trenches on the junk floating in them, pass fences through their holes. Railway lights flash
  about a second before a fast train fills the row. Lily pads sink a second after you land. A fox runs at you if you stay on its row. Staying on grass, a trench or a pond too long
  brings the eagle: move on to a new row, a road, a track or a log. Cars get faster and gaps smaller the farther you go.
  Farther on: sideways hops on ice slide until a rock stops them; hops in a swamp take twice as long; geysers bubble before they
  erupt; a drawbridge blinks before it rises; some logs are crocodiles (stay off the jaws); tractors drop hay bales; police cars
  race down empty-looking lanes; gusts of wind push you one column; and every 100 rows night falls for 40 rows.
  The best score survives power off and `make flash`; restoring the stock firmware erases it. How it works, explained for C beginners: [BUNNY.md](BUNNY.md).
- **Blackjack**: against a masked jester. While betting, UP and DOWN change the bet (hold to repeat), LEFT goes all in (up to 200) and RIGHT deals.
  Then LEFT stands, RIGHT hits and UP doubles: twice the bet, one more card. The dealer stands on every 17, a win pays 1:1, blackjack 3:2.
  Any arrow speeds up the animations. Chips and the record survive power off; leaving or switching off during a round loses the bet.
  If you run out of chips, the jester laughs and gives you 100.
- **Moon Cave**: sink as deep as you can into an endless cave. UP fires the left thruster (up and to the right), RIGHT the right one (up and to
  the left), both lift straight up. Artifacts score, but each one makes the ship heavier; land on a pad to bank them (5 x n x n points for n artifacts)
  and refuel. A new pad also repairs one hull. Touch rock gently: a fast hit costs one of 3 hull points, like most creatures. Laser gates are harmless
  while green or flickering. Lure the sentinel's missiles into its eye, and outrun the worm. The best score survives power off.
- **Hover Havoc**: race a hover car against four rivals. Tilt to steer (flat is straight ahead); it accelerates and brakes by itself. UP jumps, RIGHT uses
  the power-up shown above it. On the title, UP changes the track, DOWN the car (and the difficulty), LEFT switches to the Grand Prix: all six
  tracks in a row with ever faster rivals, and only the top 3 goes on. Press RIGHT just as the third light turns green for a rocket start. Coins, overtaking, hits and jumps score,
  and a row of them multiplies the points up to five times; leaving the road or a bump ends that. When the LEDs flash red a comet is coming: jump at "JUMP NOW!",
  or use SHIELD or PULSE. The best score of each track and car survives power off.
- **Owlwell**: a stone owl bursts seeds that roll towards a well. LEFT and RIGHT turn it, UP fires, DOWN swaps
  its two seeds. Three or more touching seeds of a colour burst; if the seeds on both sides of a gap match, it closes and may burst again as a combo. Fill the bar,
  then clear what is left. Burst marked seeds for Rewind, Slow, Focus or Blast, hit coins, and thread gaps for extra points. MENU opens a pause menu, where LEFT restarts the level.
  24 levels, and on the map DOWN switches to Endless. Progress and scores survive power off. How it works: [OWLWELL.md](OWLWELL.md).
- **Aether Orb**: tilt an orb through mazes over a void. UP hops, holding RIGHT brakes, MENU pauses (and the pause menu has EXIT GAME). 24 levels with three stars each,
  then the Endless Gauntlet. Each level starts with the badge level at the angle you hold it; the settings can fix that angle or let the arrows steer. How it works: [AETHER.md](AETHER.md).
- **Patch Night**: pinball on a breached network. Hold DOWN and let go to launch; UP is the left flipper, RIGHT or LEFT the right one. Hit what flashes: drop the three patch
  targets, shoot the terminal and close the incident you pick; three hits crack the core's padlock for a 3-ball storm. A tap on DOWN pushes low balls up once per charge,
  a quick shove nudges the ball, and too much shaking ends it. Hold MENU to pause. Every screen shows what the buttons do right above them. How it works: [PATCH_NIGHT.md](PATCH_NIGHT.md).
- **Cosy Room**: temperature and humidity with charts of the last 10 minutes, recorded while it is open. The cat, the message and the weather in the window
  follow the air: below 19 °C is chilly, above 26 °C toasty, below 30 % dry, above 60 % damp. To save battery and stay cool, the picture
  changes once a second, the sensor is read every 10 seconds, and the backlight dims 30 seconds after the last button press (any arrow
  brightens it). The LEDs stay off while the air is fine and slowly fade in and out every 10 seconds when it is not. The badge's own warmth may still raise
  the reading a little. MENU leaves.
- **Self test**: hold MENU for a second to leave. With the 14-segment add-on plugged in it shows changing texts there, and the ADD-ON line lists the I2C addresses that answer.
  In the menu the add-on says BSIDES.

A blinking backlight is an error: slow means a peripheral failed, fast means the firmware crashed.

## Badge Layout

```
  LEFT LEDs                                     RIGHT LEDs
              320 px
        +------------------------------------------+
(#1)    | (0,0)                            (319,0) |   (#14)
        |                                          |
(#2)    |                                          |   (#13)
        |                                          |
(#3)    |                                          |   (#12)
        |               LCD  ST7789T3              |
(#4)    |            320 x 240 landscape           |   (#11)   240 px
        |                                          |
(#5)    |                                          |   (#10)
        |                                          |
(#6)    |                                          |   (#9)
        |                                          |
(#7)    | (0,239)                        (319,239) |   (#8)
        +------------------------------------------+

          [MENU]   [ UP ]   [DOWN]   [LEFT]   [RIGHT]
  bit       0        1        2        3         4
  value     1        2        4        8        16
  pin      PB6      PC8      PC7      PB15      PB14

```

- LEDs: #1 to #7 run down the left side, and #8 to #14 run up the right side, so #1 and #14 are both at the top.
- Buttons: all five sit in one row, not in a cross. MENU is active high, and the others are active low. Holding MENU while turning the badge on starts DFU mode.
- Labels on screen: in Aether Orb, button i (0 to 4) has its label centred at about x = 36 + 62 × i, right above the button.
- Tilt: screen right is the IMU's -Y, and screen down is +X. Lying flat, Z reads about -1000 mg.

## Licences

`LICENSES.txt` has the licences of all code inside `gamebox.bin`. Publish it together with the binary.
