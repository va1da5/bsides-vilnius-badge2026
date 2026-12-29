# Badge game box

Bare-metal firmware for the BSides Vilnius 2026 badge: a welcome animation, a game menu, Tilt Maze and a
hardware self test. No CubeMX, ThreadX or LVGL needed; pin, clock, SPI and DMA setup is reused from `../Core`.

    sudo dnf install arm-none-eabi-gcc-cs arm-none-eabi-newlib dfu-util   # Fedora
    make            # build/gamebox.bin (first run downloads ST's HAL)
    make check      # runs the screen and game code on the PC

No ARM compiler installed? `Containerfile` has one:

    podman build -t badge-toolchain .
    podman run --rm --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox badge-toolchain make -j8

## Flashing

1. Connect USB to the "power+data" port. Turn the badge off, hold the left-most button, turn it on. The screen stays blank.
2. `sudo make backup` once, to save the stock firmware as `stock-backup.bin`.
3. `sudo make flash`, then turn the badge off and on.

Restore stock: `sudo dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D stock-backup.bin`

DFU mode lives in the chip's ROM, so a bad firmware can always be replaced this way.

## Playing

- **Menu**: UP and DOWN choose, RIGHT plays.
- **Tilt Maze**: tilt to roll the ball to the rainbow target. Falling into a hole or touching a ghost sends it back to the start. Lying flat is level;
  to play at another angle, hold the badge that way and press any arrow button (lasts until you leave). MENU leaves. Level 2 adds a ghost, 3 a rotating ring
  (slip in through the opening, avoid the pit, leave by another corner), 4 a turnstile (ride it round); from 7 on,
  levels mix everything.
- **Self test**: hold MENU for a second to leave.

A blinking backlight is an error: slow means a peripheral failed, fast means the firmware crashed.
