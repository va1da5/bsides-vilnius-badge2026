# Badge game box

Bare-metal firmware for the BSides Vilnius 2026 badge: a welcome animation, a game menu, Tilt Maze, Bunny Run, Blackjack,
Moon Cave, Cosy Room (temperature and humidity) and a hardware self test. No CubeMX, ThreadX or LVGL needed; pin, clock, SPI and DMA setup is reused from `../Core`.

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

- **Menu**: UP and DOWN choose, RIGHT plays. The battery icon is a rough estimate from the voltage; a lightning bolt means charging, when it reads high.
- **Tilt Maze**: tilt to roll the ball to the rainbow target. Falling into a hole or touching a ghost sends it back to the start. Lying flat is level;
  to play at another angle, hold the badge that way and keep any arrow button pressed for a second until "ANGLE SET" appears (lasts until you leave). MENU leaves; the level you reached is saved.
  Next time, RIGHT goes on from there and LEFT starts over; the saved level is replaced once you clear level 1. Level 2 adds a ghost, 3 a rotating ring
  (slip in through the opening, avoid the pit, leave by another corner), 4 a turnstile (ride it round); from 7 on,
  levels mix everything.
- **Bunny Run**: the four arrows hop forward, back, left and right; one point per new row, five per carrot. Dodge cars, ride logs across rivers,
  cross trenches on the junk floating in them, pass fences through their holes. Railway lights flash
  about a second before a fast train fills the row. Lily pads sink a second after you land. A fox runs at you if you stay on its row. Staying on grass, a trench or a pond too long
  brings the eagle: move on to a new row, a road, a track or a log. Cars get faster and gaps smaller the farther you go. MENU leaves.
  Farther on: sideways hops on ice slide until a rock stops them; hops in a swamp take twice as long; geysers bubble before they
  erupt; a drawbridge blinks before it rises; some logs are crocodiles (stay off the jaws); tractors drop hay bales; police cars
  race down empty-looking lanes; gusts of wind push you one column; and every 100 rows night falls for 40 rows.
  The best score survives power off and `make flash`; restoring the stock firmware erases it.
- **Blackjack**: against a masked jester. While betting, UP and DOWN change the bet (hold to repeat), LEFT goes all in (up to 200) and RIGHT deals.
  Then LEFT stands, RIGHT hits and UP doubles: twice the bet, one more card. The dealer stands on every 17, a win pays 1:1, blackjack 3:2.
  Any arrow speeds up the animations. Chips and the record survive power off; leaving or switching off during a round loses the bet.
  If you run out of chips, the jester laughs and gives you 100.
- **Moon Cave**: sink as deep as you can into an endless cave. UP fires the left thruster (up and to the right), RIGHT the right one (up and to
  the left), both lift straight up. Artifacts score, but each one makes the ship heavier; land on a pad to bank them (5 x n x n points for n artifacts)
  and refuel. A new pad also repairs one hull. Touch rock gently: a fast hit costs one of 3 hull points, like most creatures. Laser gates are harmless
  while green or flickering. Lure the sentinel's missiles into its eye, and outrun the worm. The best score survives power off. MENU leaves.
- **Cosy Room**: temperature and humidity with charts of the last 10 minutes, recorded while it is open. The cat, the message and the weather in the window
  follow the air: below 19 °C is chilly, above 26 °C toasty, below 30 % dry, above 60 % damp. To save battery and stay cool, the picture
  changes once a second, the sensor is read every 10 seconds, and the backlight dims 30 seconds after the last button press (any arrow
  brightens it). The LEDs stay off while the air is fine and slowly fade in and out every 10 seconds when it is not. The badge's own warmth may still raise
  the reading a little. MENU leaves.
- **Self test**: hold MENU for a second to leave.

A blinking backlight is an error: slow means a peripheral failed, fast means the firmware crashed.
