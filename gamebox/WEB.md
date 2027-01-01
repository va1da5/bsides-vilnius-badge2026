# One C codebase, two targets: badge and browser

The games run on the badge (STM32H563 and an ST7789 LCD) and in a web page (WebAssembly and a canvas) from the same C files.
This document explains how that works, how to use it to develop faster, what the browser cannot tell you, and how to handle
buttons, sensors and buses so that both builds keep working.

For the commands alone, see "Try it in the browser" in [README.md](README.md).

## The idea

Games never touch hardware. They call the functions in [badge.h](badge.h) and draw into an array in memory, `fb`.
Each target links its own implementation of `badge.h`:

```
  main.c  maze.c  bunny.c  moon.c  ...      games and menu     same source
  pause.c  save.c  ui.c                     shared helpers     same source
  lcd.c                                     drawing, LCD       same source
 ───────────── badge.h ────────────────────── spi.h ─────────────────────────
  badge: badge.c                            Core/Inc/spi.h and ST's HAL
         pins, clocks, IMU, I2C, ADC, flash real SPI3, real ST7789
  web:   web/web.c                          test/spi.h and test/panel.c
         asks the page (web/badge.js)       fake SPI, fake ST7789
  PC:    fakes in test/test_games.c         test/spi.h and test/panel.c
```

The choice is made when building, not with `#ifdef`. No game contains `__EMSCRIPTEN__`, and none should.

It is a recompilation, not an emulation. The browser does not run `gamebox.bin`: the C code is compiled a second time, to WebAssembly.
So the game logic is really tested in the browser, and `badge.c`, the HAL and the chip's behaviour are not tested at all.

| | Badge | Browser |
|---|---|---|
| Compiler | `arm-none-eabi-gcc`, `-mcpu=cortex-m33` | `emcc` (Clang), WebAssembly |
| Output | `build/gamebox.bin` | `build/web/gamebox.wasm` and `gamebox.js` |
| Hardware layer | `badge.c`, `Core/Src/*.c`, ST's HAL | `web/web.c`, `web/badge.js`, `web/phone.js` |
| Screen | ST7789 over SPI at 40 MHz | `panel[][]`, then a `<canvas>` |
| Waiting | `__WFI()` until the next SysTick | `emscripten_sleep()`, which returns to the browser |
| Saved scores | last two flash sectors | `localStorage` |

Both builds take their files from `SRC` in the [Makefile](Makefile). The web build drops `main.c`, `badge.c`, `Core/` and the HAL, then adds
`web/web.c` and `test/panel.c`. `web.c` includes `main.c` itself, with `main` renamed to `firmware_main`, so that it can set up the page first.
A game added to `SRC` is therefore in both builds.

## One frame, step by step

1. The game draws into `fb`, 320 x 240 pixels of RGB565, and calls `play_frame()`, which calls `badge_frame()`.
2. `lcd_flush()` compares `fb` with what the panel shows and sends only the changed 16 x 8 tiles. This is the same code on both targets.
   It sends real ST7789 commands (`0x2A` columns, `0x2B` rows, `0x2C` pixels) through `HAL_SPI_Transmit()`.
3. **Badge:** the HAL clocks the bytes out on SPI3.
   **Browser:** `HAL_SPI_Transmit()` is a function in [test/panel.c](test/panel.c). It decodes the commands, asserts that the window is valid
   and that no more pixels arrive than fit, writes them to `panel[][]` and counts them in `pixels_sent`.
4. **Browser only:** `page_show()` hands `panel` to `badge.show()` in [web/badge.js](web/badge.js), which converts RGB565 to RGBA and calls `putImageData()`.
5. `badge_frame()` waits until 20 ms have passed since the last frame (50 fps at most), then returns the newly pressed buttons.

Because the fake sits below `lcd.c`, a mistake in tile comparison, window or byte order shows in the browser as it would on the badge.

### Waiting without freezing the page

Firmware is one endless loop. A browser tab has one thread, and it must return to the browser to draw and to receive key presses.
Asyncify (`-sASYNCIFY`) solves this: at `emscripten_sleep()` it saves the C call stack, returns to the browser, and later restores the stack
and goes on. The games keep their simple `while` loops. The price is a larger and somewhat slower `.wasm`.

### Time

`badge_ms()` is the SysTick counter on the badge and `emscripten_get_now()` in the browser, both in milliseconds. `web.c` also adds the time the real
LCD would need: 0.0004 ms per pixel sent (16 bits at 40 MHz), about 31 ms for a full screen. A game that redraws too much is slow
in the browser too. CPU time is **not** simulated.

### Between C and JavaScript

- C calls the page through the `EM_JS` functions at the top of [web/web.c](web/web.c). The page never calls C.
  Event handlers only store state (`badge.held`, `badge.pressed`, the tilt), and C reads it when it wants to, as it would read a register.
  Keep it that way: calling C while Asyncify has it asleep breaks it.
- Pointers arrive in JavaScript as byte offsets. `HEAPU16.subarray(pixels >> 1, ...)` is a view of C's memory, not a copy: use it at once, do not keep it.

## Developing faster

### What each step costs

Measured on the development PC on 2027-01-01, with the containers already downloaded:

| Step | Time | What it proves |
|---|---|---|
| Rebuild the web version after changing one game | 2.6 s | it compiles, and you can play it |
| `make web-check` | 21 s | 73 minutes of random play in all games: no crash, each can be left |
| `make check` | 75 s | rules, levels, physics, saving; writes screenshots |
| Rebuild the firmware after changing one game | 1.6 s | it compiles for ARM and fits into flash and RAM |
| Flash it | by hand | the real thing |

The compilers are equally fast. What the browser saves is the flashing: connect USB, power off, hold MENU, power on, `make flash`, power cycle, and
walk through the menu to the place you changed. It also spares the badge's flash, and gives you `printf` and readable crashes.

### The loop

1. Once: run `make web-serve` and leave it running.
2. Open the game directly: http://localhost:8000/#moon-cave (the menu name, with `-` for spaces).
3. Edit, save, reload the page. The server rebuilds what changed; compiler errors appear in the page.
4. Play until it feels right. Watch the line with fps and "LCD ms per frame".
5. Before every flash, run the two checks and the ARM build. They write different files, so run them side by side (75 s for all three):

       make check
       podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox docker.io/emscripten/emsdk:7.0.5 make web-check
       podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox badge-toolchain make -j8

6. Flash a batch of changes, not each one, and go through the [badge checklist](#what-to-check-on-the-badge).

### Habits that help

- **Put what you tune in `#define`s at the top of the file**, as `maze.c` and `moon.c` do. Then trying a value is edit and reload.
- **Jump to the hard part.** Start temporarily at level 20 or beside the boss. Remove it before committing.
- **Use `printf`** in the browser; it goes to the console. Remove it afterwards: on the badge it prints nowhere, but still costs flash and time.
- **Make bugs repeatable.** Games seed `rng` from the clock when they start. Put a fixed number there for a while, and `rnd()` gives the same sequence every time.
- **Let a program play.** The automatic players in `test/` find impossible levels faster than people do. Add one for each game.
- **Try tilt on a phone** with `make web-phone`. WASD and dragging are good enough for logic, not for judging how tilt feels.
- **Test failures with the sliders**: sensor not answering, battery low, extreme temperatures.
- **Start with empty saves** sometimes: `localStorage.clear()` in the console, then reload.

### When to go to the badge early

Do not wait for a finished game if it depends on something the browser cannot show. Flash a rough version first when the game
computes a lot per frame, uses tilt as its main control, relies on LED colours or brightness, or needs a new peripheral.

## Limitations

### The browser hides these problems

| Topic | Browser | Badge |
|---|---|---|
| CPU speed | many times faster, not simulated | 120 MHz. Smooth in the browser says nothing about the badge |
| `double` | fast | computed in software: the FPU is single precision. Write `1.5f`, `sinf()`, `sqrtf()` |
| RAM | about 17 MB | 640 KB, about 2.5 KB of it free. Only the ARM build reports an overflow |
| Stack | 16 KB is checked, but WebAssembly keeps most locals elsewhere | 16 KB, enforced by MSPLIM: a crash. Keep big buffers `static` |
| `NULL` pointer | address 0 can be read and written without an error (tested) | may crash or read nonsense |
| Unaligned access through a cast pointer | works | some instructions raise a fault. Use `memcpy()` |
| `printf("%f")` | works | prints nothing (newlib-nano). Print tenths as integers |
| `memcpy()` of big blocks | fast | copies single bytes (newlib-nano); see `lcd_restore()` |
| Interrupts | none; C runs alone between sleeps | SysTick and DMA interrupt at any moment. Shared variables need atomics |
| Peripheral faults, clocks, DMA, cache, pins | do not exist | all in `badge.c` and `Core/` |
| Power use and heat | not visible | the backlight and a busy CPU drain the battery |

### The same C, different results

Checked with both compilers:

- **Enums** take 4 bytes in the browser, but as few as fit on ARM (1 byte for small ones). A struct with a `char` and an enum is 8 bytes in one
  and 2 in the other. Never save or send raw structs; `save.c` writes 32-bit words.
- **Float results can differ in the last bits.** GCC merges `a * b + c` into one instruction with one rounding; WebAssembly rounds twice. A long
  simulation drifts apart, so do not expect a recorded game to replay identically on both, and never compare floats with `==`.
- **`long double`** is 16 bytes in the browser and 8 on ARM. Do not use it.
- **`char` is unsigned on both** only because the Makefile passes `-funsigned-char` to `emcc`. On the PC (`make check`) it is signed. Use `int8_t` or `uint8_t` when it matters.
- Pointers, `int` and `long` are 32 bits and little-endian on both. On the PC pointers and `long` are 64 bits.
- **Undefined behaviour** (signed overflow, division by zero, out-of-range float to int, reading past an array) may look fine in one and fail in the other.

### The browser has problems of its own

- A loop that never calls `badge_frame()`, `play_frame()` or `badge_idle()` freezes the tab. `while (!badge_buttons()) {}` works on the badge and
  hangs forever in the browser, because key events arrive only while C sleeps.
- Browsers slow down the timers of hidden tabs, so a game crawls in the background.
- Frames are paced by a timer, not by the monitor, and timers are not exact. Small stutters may be the browser's.
- Colours, contrast, viewing angle and LED glow are approximations. Small text looks clearer on a monitor.
- Keys do not feel like the badge's buttons, and some keyboards cannot report certain three-key combinations.

### What to check on the badge

- [ ] It starts, and nothing blinks (fast backlight blinking: crash; slow: a peripheral failed).
- [ ] The busiest scene is smooth.
- [ ] Tilt: direction, strength and dead zone, held the way people hold a badge.
- [ ] Buttons: quick taps and two at once.
- [ ] Text is readable and colours can be told apart on the LCD; the LEDs are not too bright.
- [ ] Scores are still there after switching off and on.
- [ ] Sensors, with real values and with the add-on unplugged.

## Peripherals

### Rules for all of them

1. **Games ask for meaning, not for registers.** `badge_tilt()` returns g towards the screen's edges, `badge_air()` tenths of a degree, `badge_battery()`
   millivolts. Axis mapping, calibration, addresses and ADC arithmetic stay in `badge.c`. A function that returns raw register values would force the browser to fake a chip.
2. **Every function can report failure**, and games handle it (`if (!badge_tilt(&right, &down)) ...`). Real sensors fail, phones refuse
   permission, desktops have no sensor.
3. **The page stores the newest value, C polls it.** Reading must return at once. Anything slow or asynchronous (permission, connection) happens in
   JavaScript events.
4. **Give the page a control for each input**, including one for failure, like the "Answers" checkbox of the air sensor.
5. **Keep the limits of the chip** where a game could come to depend on them. The browser's flash refuses a second write to a slot, as the real one does.
6. **Write the delay down** in `badge.h` ("blocks for about 20 ms"). The browser answers immediately, so nobody would notice it there.
7. **If the browser cannot do it, return "not present"**, do not invent data. `badge_addon_text()` returns `false`.

### One by one

| Peripheral | On the badge | In the browser | Keep in mind |
|---|---|---|---|
| **Buttons** (GPIO) | SysTick reads the pins every 20 ms, which also debounces | key and pointer events set the same bits, `BTN_*` | Use the returned "newly pressed" bits for actions and `badge_buttons()` for holding. Very short taps and bouncing exist only on the badge. Losing focus releases all keys. |
| **IMU** (SPI2) | LSM6DSV: acceleration and rotation, noisy | drag or WASD; on phones `devicemotion` | See below. |
| **Air sensor** (I2C2) | GXHT30, blocks about 20 ms, may fail | two sliders and "Answers" | Do not read it in every frame: Cosy Room reads every 10 s. |
| **Battery** (ADC1, GPIO) | divider and internal reference, noisy | slider in mV and "Charging" | Return millivolts, not ADC counts. Ignore small changes, as `battery_update()` in `main.c` does; the slider has no noise. 0 means unknown. |
| **Add-on port** (I2C3) | 14-segment display at 0x70, often unplugged | reported as absent | Use short timeouts and re-initialise the bus after an error, as `badge_addon_text()` does. |
| **LEDs** (SPI1, DMA) | 14 SK6805, linear and very bright | SVG shapes with a glow | `badge.leds()` brightens the levels for a monitor. Judge brightness on the badge. Colour order on the wire is `led.c`'s business. |
| **LCD** (SPI3) | ST7789, blocks while sending | fake panel and canvas | Watch "LCD ms per frame". Above 20 ms you lose frames even without counting the CPU. |
| **Backlight** (TIM3 PWM) | percent of brightness | CSS `brightness()` | Set it back to 100 when leaving. |
| **Flash** | two 8 KB sectors, written once per erase | array kept in `localStorage` | Use `save_load()` and `save_store()`. Power cuts and ECC errors exist only on the badge, wear too. |
| **Sleep** | `badge_idle()` waits with `__WFI()` | `emscripten_sleep()` in short steps | It does not flush the screen: call `lcd_flush()` first. |
| **Clock** | SysTick, 1 ms | `performance.now()` | Move things by elapsed time, not per frame, and limit the step after a long pause. In games use `play_ms()`. |

### IMU in detail

- **Units and axes.** C gets g towards the screen's right and bottom edges. `badge.c` maps the chip's axes (right = -Y, down = +X);
  [web/tilt.js](web/tilt.js) does the same for phones. `web-check` tests it for every screen rotation.
- **Phones differ.** Apple reports the opposite sign of everyone else. Axes belong to the phone, not to the picture, so they must be turned by `screen.orientation.angle`.
- **HTTPS only.** Phones give motion data only to secure pages: hence `make web-phone` with its own certificate. `localhost` also counts as secure.
- **Permission.** iPhones ask only in answer to a tap. Until then there is no data, and the game must still be playable by dragging.
- **The mouse is too perfect.** It has no noise and returns to exactly zero. Keep a dead zone and smoothing, and tune them on a phone, then on the badge.
- **Mouse tilt ends at 45 degrees**, WASD gives 15. The badge can be turned further, even upside down.
- **The gyroscope is always 0** in the browser, and the Z axis is computed from the tilt. A game that uses rotation, shaking or taps needs new code in `phone.js` and
  `web.c` first. So do not build on `badge_imu()` without extending them.

### Real I2C, SPI or ADC from a browser?

Not possible: web pages have no access to such buses. Some browsers can talk to USB or serial devices (WebUSB, Web Serial), so a badge running
special firmware could send real sensor values to the page. Nothing here does that. Sliders are simpler, work everywhere and can produce values that
are hard to get on a table, such as -10 °C.

### Adding a peripheral

Example: a light sensor on the add-on port. It is made up; the steps are real.

1. **`badge.h`**: the meaning, the unit, the failure and the delay.

   ```c
   bool badge_light(int *lux); // blocks for about 2 ms; false if it does not answer
   ```

2. **`badge.c`**: the driver, with a timeout, and bus recovery after an error.

3. **`web/web.c`**: the twin.

   ```c
   EM_JS(int, page_light, (void), { return badge.light(); }) // -1 = no answer

   bool badge_light(int *lux) {
     int v = page_light();
     if (v < 0) return false;
     *lux = v;
     return true;
   }
   ```

4. **`web/badge.js`** and **`web/index.html`**: the value and its controls.

   ```js
   light: () => ($('#light-ok').checked ? $('#light').valueAsNumber : -1),
   ```

5. **`web/check.js`**: add `light: () => 300` to its fake page, or `make web-check` fails when a game calls it.
6. **`test/test_games.c`**: a fake for the PC, which should also be able to fail. Without it `make check` does not link.
7. **Self test**: show the value, so the real sensor can be checked without a game.

Try the driver (step 2) on the badge with the self test first. Everything above it can then be developed in the browser.

## If something goes wrong

| Symptom | Likely cause |
|---|---|
| Page shows compiler output | The build failed. Fix it and reload |
| `undefined symbol: badge_...` while linking | The function has no twin in `web/web.c` |
| `badge.xyz is not a function` | `web.c` calls it, but `badge.js` (or `check.js`) lacks it |
| The tab hangs | A loop without `badge_frame()`, `play_frame()` or `badge_idle()` |
| "Crashed, see the console" | Trap, failed `assert` or stack overflow. The console names the C functions |
| Fine in the browser, slow on the badge | CPU time: `double`, full redraws, big `memcpy()`, per-pixel `sqrtf()` |
| Fine in the browser, fast blinking on the badge | HardFault: stack overflow, bad pointer, unaligned access |
| Firmware does not link, "region RAM overflowed" | Out of RAM. Share a buffer with another game |
| Phone: no tilt | No HTTPS, or permission refused |
