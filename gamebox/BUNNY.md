# How Bunny Run works: a guide for C beginners

Bunny Run is one C file, [`bunny.c`](bunny.c), of about 950 lines. This guide explains its ideas to someone who has just started learning C. You should know what a variable, an `if`, a loop and a function are; the rest is explained here, and the [glossary](#13-glossary-and-common-mistakes) repeats the short version.

**Play it first.** In the `gamebox` folder run `make web-serve` (it needs Podman), then open http://localhost:8000/#bunny-run. The arrow keys are the badge's arrow buttons, Esc is MENU. After you change the code, reload the page and it rebuilds.

**About the code shown here.** It is copied from the game. Long lines may be split, `...` marks something left out, and a block that is *not* from the game says so in its first line. To find a piece in the file, search for the function's name.

1. [What the game is](#1-what-the-game-is)
2. [The game loop](#2-the-game-loop)
3. [C basics, seen in this code](#3-c-basics-seen-in-this-code)
4. [An endless world in little memory](#4-an-endless-world-in-little-memory)
5. [Bits as sets](#5-bits-as-sets)
6. [Time instead of counters](#6-time-instead-of-counters)
7. [Where state lives](#7-where-state-lives)
8. [Fair randomness](#8-fair-randomness)
9. [Drawing](#9-drawing)
10. [Saving the best score](#10-saving-the-best-score)
11. [Testing](#11-testing)
12. [Exercises](#12-exercises)
13. [Glossary and common mistakes](#13-glossary-and-common-mistakes)

## 1. What the game is

You are a bunny, seen from behind. Each press of an arrow hops one cell: UP forward, DOWN back, LEFT and RIGHT sideways. The world is made of **rows** that never end. Every new row scores a point, every carrot five.

| Row | What to do |
| --- | --- |
| Grass | Rest, but not for long. It may have a fence with holes, or a fox that runs at you if you stay |
| Road | Dodge cars and trucks. Later also tractors that drop hay bales, and police cars |
| River | Ride the logs. Some are crocodiles: stay off the jaws |
| Trench | Step on the junk floating in it |
| Railway | Get off when the lights flash: a train comes about a second later |
| Pond | Lily pads sink one second after you land |
| Ice | Sideways hops slide until a rock stops you |
| Swamp | Hops take twice as long |
| Geysers | They bubble, then erupt |
| Drawbridge | Its lights blink, then it rises |

If you wait too long in the open, an eagle catches you. Farther on, wind pushes you sideways and night falls. Cars get faster the farther you go.

The code measures the world in **cells**, not pixels: `x` goes to the right with 0 in the middle, `z` goes forward, and `h` goes up. Only the drawing code turns cells into pixels.

## 2. The game loop

A film is a fast series of still pictures, and so is a game. Each picture is a **frame**. The function `play()` repeats four steps for every frame:

1. Read the input.
2. Update the world.
3. Draw it into `fb`, an array that holds the picture.
4. Call `play_frame()`, which shows the picture and waits for the next frame.

This is its skeleton:

```c
  uint32_t last = play_ms();
  while (after < 1.3f) {
    uint32_t t = play_ms();
    float dt = fminf((t - last) / 1000.0f, 0.1f);
    last = t;
    ...
      step(dt / n);
    ...
    draw_world(best, after);
    ...
    uint8_t pressed = play_frame();
    if (pressed & BTN_EXIT) return false;
    if (pressed & ~BTN_MENU) queued = pressed;
  }
```

`play_frame()` does two jobs: it shows the picture *and* returns the buttons pressed since the last frame. So the input is read at the bottom of the loop and used at the top of the next round. In between it waits in `queued`. That also helps the player: a press during a hop is remembered and carried out after landing.

`after` counts the seconds since the bunny met its fate. The loop runs for another 1.3 seconds, so you can see what happened.

### Delta time

`dt` ("delta time") is the number of seconds since the last frame. Everything that moves multiplies its speed by it:

```c
    b.x += l->speed * dt;
```

With `b.x += 0.02f` instead, a slow screen would mean a slow game. With `dt` the bunny drifts equally far per second at 20 or at 50 frames per second.

Large steps are dangerous, though: a fast train could jump over the bunny between two frames. So `play()` cuts `dt` into steps of about 0.02 seconds and calls `step()` for each one. `fminf(..., 0.1f)` picks the smaller value, so even a very slow frame counts as 0.1 seconds at most.

### Pausing

Holding MENU pauses the game, yet `bunny.c` has no code for it. `play_frame()` simply does not return until the pause is over, and [`pause.c`](pause.c) adds up how long that took:

```c
uint32_t play_ms(void) { return badge_ms() - stopped; }
```

`badge_ms()` is the real clock: milliseconds since the badge was switched on. `play_ms()` subtracts all the time spent paused, so it stands still during a pause. The game takes its time only from `play_ms()`, and therefore stands still too.

## 3. C basics, seen in this code

### `#define`: a name for a value

```c
#define HOP 0.16f         // seconds per hop
#define CAR_SPEED 1.3f    // cells/s at the start...
#define PAD_TIME 1.0f     // seconds until a lily pad sinks under the bunny
```

Before compiling, C replaces each name with the text behind it. A name explains itself, and the value can be changed in one place. There is no `=` and no `;`. The `f` marks a `float`, a number with a fraction.

Because it is pure text replacement, put calculations in brackets:

```c
#define WIND_FROM (START + 30)
```

Without the brackets, `2 * WIND_FROM` would become `2 * START + 30`, which is a different number.

### `enum`: a list of names

```c
typedef enum { GRASS, ROAD, RIVER, TRENCH, RAIL, POND, ICE, SWAMP, GEYSER, BRIDGE } ground_t;
typedef enum { ALIVE, HIT, DROWNED, SWEPT, CAUGHT, EATEN, BITTEN, BLASTED } fate_t;
```

The compiler numbers the names from 0: `GRASS` is 0, `ROAD` is 1. `typedef` gives the new type a name, here `ground_t`.

`ALIVE` comes first on purpose. It is 0, and in C 0 means false while everything else means true. So `if (b.fate)` reads as "if something has happened to the bunny".

### `struct`: several values in one

This describes one row of the world, slightly shortened:

```c
typedef struct {
  ground_t kind;
  ...
  bool fence;     // along the edge nearest to the player
  ...
  uint16_t open;  // columns to stand on: planks, lily pads, the bridge, no rock, no hay bale
  float speed;    // of the cars, logs or train, cells/s
  int count;
  float x[MAX_THINGS]; // geysers and bridges: x[0] shifts their rhythm
  float len[MAX_THINGS];
  ...
} row_t;
```

A struct is a box with named compartments, called members. You reach them with a dot: `b.x` is the member `x` of the bunny `b`.

### Arrays: many values of one type

`float x[MAX_THINGS]` holds 10 numbers, `x[0]` to `x[9]`. Counting starts at 0, so there is no `x[10]`. An array does not know how many of its places are in use, which is why the row also has `count`. Car number `i` has its middle at `x[i]` and is `len[i]` long:

```c
  for (int i = 0; i < l->count; i++)
    if (fabsf(thing_x(l, i) - x) < l->len[i] / 2 + margin) return true;
```

This loop asks for each car or log: is the distance to its middle less than half its length? If so, it touches the bunny. `fabsf` removes a minus sign.

### Pointers: where something lives

A pointer holds the **address** of a value, like a note that says where a house is.

| Code | Meaning |
| --- | --- |
| `row_t *l` | `l` can hold the address of a row |
| `&rows[3]` | The address of row slot 3 |
| `*l` | The row at that address |
| `l->kind` | The `kind` of that row, short for `(*l).kind` |

```c
static row_t *add_row(ground_t kind) {
  row_t *l = row_at(made++);
  memset(l, 0, sizeof *l);
  l->kind = kind;
  l->open = ALL;
  return l;
}
```

Line by line: get the address of the next slot and count it as made; fill the whole row with zeros; set its kind; let the bunny stand anywhere on it; return the address, so that the caller can change more.

`made++` uses the old value of `made` first and adds 1 afterwards. `const row_t *l` is a promise not to change the row through this pointer; the compiler checks it.

### `static`: two meanings

| Where | Meaning | Example |
| --- | --- | --- |
| Outside functions | Only this file can use it | `static float now, cam;` |
| Before a variable inside a function | It keeps its value between calls | `static int best = -1;` in `play()` |

Both kinds of `static` variable exist as long as the program runs. They start at 0 unless you give another value.

### `.h` and `.c` files

A `.h` file (header) says what exists. The `.c` file contains how it works. [`games.h`](games.h) has these lines:

```c
void bunny_run(void);
int save_load(save_t what); // 0 if none was saved
int rnd(int n);       // 0 to n - 1
```

`bunny.c` starts with `#include "games.h"`, so it may call `rnd()`, although the code of `rnd()` is in `maze.c`. In the other direction, `bunny_run()` is the only function of `bunny.c` that other files can call. All others are `static`.

| File | What Bunny Run uses from it |
| --- | --- |
| [`badge.h`](badge.h) | The buttons and the clock |
| [`games.h`](games.h) | `play_frame()`, `rnd()`, saving, LEDs |
| [`lcd.h`](lcd.h) | The picture `fb`, colours, rectangles, text |

C reads a file from top to bottom, and a function must be declared before it is used. So small helpers come first and the main function comes last. To get an overview, start reading at the **bottom** of `bunny.c`.

## 4. An endless world in little memory

The world never ends, but the badge has only 640 KB of memory. The trick: you never see more than 16 rows at once. Only 32 are kept, and the slots of old rows are used again for new ones.

```c
#define ROWS_KEPT 32
static row_t rows[ROWS_KEPT];
static row_t *row_at(int r) { return &rows[r & (ROWS_KEPT - 1)]; }
```

Read `row_at()` from the inside out:

1. `r` is the row's number in the world. It can be 7 or 5000.
2. `r & (ROWS_KEPT - 1)` turns it into a slot number from 0 to 31.
3. `rows[...]` is that slot, and `&` in front gives its address.

The two `&` are different operators. With one value behind it, as in `&rows[3]`, it means "address of". Between two numbers, as in `r & 31`, it is **bitwise AND**: a bit of the result is 1 only if it is 1 in both numbers.

```text
  40 = 101000
  31 = 011111
  40 & 31 = 001000 = 8
```

So row 40 uses slot 8, as row 8 did before, and as row 72 will later. This is called a **ring buffer**: after the last slot comes the first one again.

### Why a power of two?

32 is a power of two, so 31 is `11111` in binary. AND with it keeps the last five bits and drops the rest, which is the same as the remainder of a division by 32.

With 30 slots this breaks. 29 is `11101`, which has a 0 in the middle. Row 0 and row 2 would both get slot 0, and some slots would never be used. For such a size you would write `r % 30`, which works for any size as long as `r` is not negative.

### Are 32 rows enough?

The bunny may go back 6 rows (`BACK`), and the screen shows 2 more behind it. Ahead, `land()` keeps the world built:

```c
  while (made < b.best + 14) add_section();
```

A section is one obstacle with the grass behind it, at most 8 rows. So the newest row is at most 20 ahead. From 8 behind to 20 ahead is 29 rows, and 29 fit into 32. If you raise `BACK` or make longer sections, do this sum again. Too few slots would overwrite rows that are still in use.

## 5. Bits as sets

A number is a row of bits, and each bit can answer one yes-or-no question. The buttons in [`badge.h`](badge.h) use this:

```c
enum { BTN_MENU = 1, BTN_UP = 2, BTN_DOWN = 4, BTN_LEFT = 8, BTN_RIGHT = 16 };
```

Each value is double the one before, so each has exactly one bit set, and always a different one:

| Button | Value | Bits |
| --- | --- | --- |
| MENU | 1 | `00001` |
| UP | 2 | `00010` |
| DOWN | 4 | `00100` |
| LEFT | 8 | `01000` |
| RIGHT | 16 | `10000` |

UP and LEFT together are `BTN_UP | BTN_LEFT`, which is `01010` or 10. One small number thus holds a whole set of buttons.

| Task | Code | How it works |
| --- | --- | --- |
| Combine | `a \| b` | A bit is 1 if it is 1 in either number |
| Test | `a & BTN_UP` | Not 0 if UP is in the set |
| Leave one out | `a & ~BTN_MENU` | `~` flips all bits, so this keeps everything except MENU |

```c
        if (queued & BTN_UP) jump(0, 1);
        else if (queued & BTN_DOWN) jump(0, -1);
        else if (queued & BTN_LEFT) jump(-1, 0);
        else jump(1, 0);
```

Do not write `queued == BTN_UP` here. It would be false when UP and LEFT are pressed together.

### The same trick for columns

The bunny can use 9 columns, -4 to 4. Each row keeps the columns it can stand on as 9 bits in `open`. Bit 0 is column -4, so column `c` is bit `c + EDGE`, because `EDGE` is 4.

```c
#define ALL ((1 << (2 * EDGE + 1)) - 1)
```

`1 << 9` moves a 1 nine places to the left, which gives 512. Minus 1 is 511, or `111111111`: all nine columns.

```c
static bool in_mask(uint16_t mask, float x) { return mask >> (clampi(lroundf(x), -EDGE, EDGE) + EDGE) & 1; }
```

This asks whether column `x` is in the set. It rounds `x` to a column, keeps it from -4 to 4, moves that column's bit to the right end with `>>`, and looks at only that bit with `& 1`.

Sets of bits also make some questions very short. `l->holes & ways` gives the columns that are in *both* sets.

## 6. Time instead of counters

How would you program a geyser that is quiet, bubbles, then erupts? A first idea is a counter in each geyser that is increased in every frame. The game does something simpler. It has one clock, `now`, in seconds, and **calculates** the state when someone asks:

```c
// 0 = quiet, 1 = bubbling, 2 = erupting
static int geyser(const row_t *l) {
  float t = fmodf(now + l->x[0], 3);
  return t < 1.4f ? 0 : t < 2 ? 1 : 2;
}
```

`fmodf(a, 3)` is the remainder after dividing by 3, for numbers with a fraction. As `now` grows, `t` runs from 0 to 3 again and again, like the hand of a clock. `x[0]` is a random head start, so that not all geysers erupt together. `condition ? a : b` means "if the condition is true `a`, else `b`".

Nothing has to be updated, and nothing can get out of step: the rules and the picture both call `geyser()` and always get the same answer. The whole world stops when `now` stops.

| Thing | How it follows from `now` |
| --- | --- |
| Cars, logs, trains | `l->x[i] + l->speed * now`, wrapped around at the end of the lane, in `thing_x()` |
| Drawbridge | `fmodf(now + l->x[0], 7)`: after 5 seconds it is up for 2 |
| Hay bales | A bale lies where the tractor has already been, in `has_bale()` |
| Wind | `fmodf(now, WIND_EVERY)`: the last 1.5 of every 14 seconds are the warning |
| A fox on patrol | `fox_patrol()` walks back and forth |

The hay is the nicest example. The game stores no list of dropped bales. `open` says from the start which columns stay free, and comparing a column with the tractor's position tells whether its bale is there yet.

Some things cannot be calculated from the clock, because they depend on what the player did. They are the next topic.

## 7. Where state lives

**State** is everything a game must remember from one frame to the next. Bunny Run keeps it in few places:

| Variable | What it holds |
| --- | --- |
| `rows`, `made` | The world: what was built |
| `now`, `cam` | The clock and the camera |
| `b` | The bunny, and everything that reacts to it |

```c
static struct {
  float x, z, from_x, to_x, hop, hop_time; // hop runs from 0 to 1, 1 = sitting
  ...
  float patience, eagle; // eagle: 0 = away, 1 = has the bunny
  float sink;            // 0 to 1, how far the lily pad under the bunny has sunk
  int fox_row;           // the last fox met; all others just patrol
  float fox_x, alert;    // alert: seconds since that fox saw the bunny
  ...
  fate_t fate;
} b;
```

Why is the sinking of a lily pad in the bunny and not in the pond's row? Because it depends on what *this* bunny did. In the tests, thousands of bunnies try different ways through one world. The test copies `b`, lets the copy try a move, and keeps the result:

```c
        b = states[a][i];
        ...
        now = begin;
        ...
        if (move) jump(dx[move], dz[move]);
```

(from [`test/test_bunny.c`](test/test_bunny.c).) One assignment, `b = ...`, switches to another bunny, including its fox and its lily pad. If the pad kept `sink` in the row, one bunny would sink it for all the others.

The same bunny needs only one `sink`, because it can only sit on one pad at a time. Likewise, one fox is enough: all others walk their patrol, which follows from `now`.

There is one exception. An eaten carrot is removed from its row (`l->carrot = 0` in `land()`). In the tests the other bunnies then miss it, which does no harm: a carrot gives points but never decides whether a row can be crossed.

## 8. Fair randomness

A computer cannot invent random numbers; it calculates numbers that look random. `rnd()` is in `maze.c` and all games share it:

```c
int rnd(int n) {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng % n;
}
```

It stirs the bits of `rng` and returns a number from 0 to `n - 1`. So `rnd(2)` is a coin toss, and `!rnd(3)` is true one time in three. You do not need to follow each bit, only this:

- The first value of `rng` is the **seed**. The same seed gives the same numbers, and so the same choices in the same order.
- `play()` takes the seed from the clock, `rng = badge_ms() | 1`, so each game differs.
- The seed must not be 0, because stirring 0 gives 0 forever. `| 1` sets the last bit, so the number cannot be 0.
- The tests set a fixed seed. If world 17 fails, it fails again in the next run and can be studied.

### Random, but with rules

Pure chance would sometimes build a row that nobody can cross. So the generator rolls the dice *within rules*. This builds a river:

```c
  } else if (pick < 9) { // neighbours drift in opposite directions, so their logs always meet
    for (int i = 0, lanes = 1 + rnd(2 + (int)(2 * hard)); i < lanes; i++)
      fill_lane(add_row(RIVER), LOG_SPEED + LOG_SPEED_UP * hard, left ^ (i & 1));
```

`i & 1` is 0 for even and 1 for odd numbers. `^` is "exclusive or": with a 1 it flips `left`, with a 0 it keeps it. So every second lane drifts the other way. If two lanes drifted the same way at the same speed, a gap could stay in front of your log forever.

More rules of this kind:

| Rule | Why |
| --- | --- |
| Neighbouring rows of lily pads share a column | There is always a pad to go to |
| One column of the ice has no rocks at all | There is always a way through |
| A fence never follows water or a fox's row | You would have to search for the hole while sinking or being hunted |
| A fence next to hay has a hole that hay cannot block | Otherwise the two together could close the way |
| Two tractors never drive in neighbouring lanes | Their hay together could close the way |

The pond does it with a wandering `path`:

```c
      l->open = random_columns(2) | 1 << path;
      path = clampi(path + rnd(3) - 1, 0, 2 * EDGE);
      l->open |= 1 << path;
```

`rnd(3) - 1` is -1, 0 or 1. Each row gets a pad at the old and at the new position of the path, and the next row starts from the new one.

The game gets harder with the distance, but never endlessly:

```c
static float hardness(int r) { return r <= START ? 0 : (r - START) / (r - START + 80.0f); } // 0 to 1
```

After 80 rows it is 0.5, after 240 rows 0.75, and it never quite reaches 1.

## 9. Drawing

### The framebuffer

The picture is an array called `fb`, short for **framebuffer**:

```c
extern uint16_t fb[LCD_H][LCD_W];
```

It has 240 lines of 320 pixels. `extern` means "this exists in another file", here `lcd.c`. The line comes first: `fb[y][x]`. Changing a number in `fb` changes nothing on the screen until the frame is sent.

### Colours in 16 bits

Each pixel is one 16-bit number in the format **RGB565**: 5 bits red, 6 bits green, 5 bits blue. Green gets one more, because our eyes see it best. This macro from [`lcd.h`](lcd.h) packs the usual values from 0 to 255:

```c
#define RGB(r, g, b) ((uint16_t)(((r) & 0xF8) << 8 | ((g) & 0xFC) << 3 | (b) >> 3))
```

`& 0xF8` keeps the top 5 bits of red, and `<< 8` moves them to the left end. Blue loses its lowest 3 bits with `>> 3`. A `#define` can thus have inputs, like a function.

### From cells to pixels

Far things look smaller. Dividing by the distance does this:

```c
static int sx(float x, float z) { return LCD_W / 2 + (int)floorf(x * WIDE / (z - cam + NEAR)); }
```

`z - cam + NEAR` is the distance from the camera. Twice as far away means half as far from the middle of the screen. `sy()` does the same for the height. Everything else is built from three shapes: `flat()` lies on the ground, `front()` stands facing you, and `box()` combines them with a side.

`draw_world()` paints from the farthest row to the nearest one, so near things cover far ones. This is called the **painter's algorithm**.

### Haze and night: `shade()`

```c
static uint16_t shade(uint16_t color) {
  color = mix(color, SKY, haze);
  return lit ? color : mix(color, RGB(8, 10, 40), night);
}
```

`mix(a, b, t)` blends two colours: `t` = 0 gives `a`, 32 gives `b`. Every colour of the three shapes goes through `shade()`. Far rows fade into the sky, and at night everything turns dark blue. No car or tree needs to know about it. That is the advantage of having one place that all colours pass through.

### Things that glow: `light()`

Headlights must stay bright at night:

```c
static void light(float x0, float x1, float z, float h0, float h1, uint16_t color) {
  lit = true;
  front(x0, x1, z, h0, h1, color);
  lit = false;
}
```

It switches the night off, draws one rectangle and switches the night on again. Do not forget that last line when you write something like this, or everything after it will glow.

### Sending only what changed

A whole picture takes at least 31 ms to send to the screen. At 50 frames per second there are only 20 ms per frame. So `lcd.c` divides the screen into tiles of 16x8 pixels and keeps a copy, `shown`, of what the screen displays. `lcd_flush()` compares them and sends only tiles that differ:

```c
      while (end < LCD_W && (all || tile_changed(end, y))) end += TILE_W;
```

Bunny Run still redraws all of `fb` in each frame, because that is simple. In the PC test about 10% of the screen is sent while the bunny sits, and about 52% while the picture scrolls. That is also why the camera moves quickly and then stops, instead of gliding slowly.

## 10. Saving the best score

`play()` loads the best score once, the first time you play:

```c
  static int best = -1;
  if (best < 0) best = save_load(SAVE_BUNNY);
```

`static` keeps `best` between games, and -1 means "not loaded yet", because no real score is negative. After a game it is stored if it was beaten:

```c
  bool record = score() > best;
  if (record) best = score();
  return game_over(best, record, record && save_store(SAVE_BUNNY, best));
```

`&&` stops at the first false value, so `save_store()` is only called for a record. It returns whether saving worked. If not, the screen says "NEW BEST! (not saved)".

### Why records are appended

Normal memory (RAM) forgets everything without power. **Flash** remembers, but it has a rule: you can write into an empty place once, and then you can only erase a whole **sector**, here 8 KB. Each erase also wears the chip a little.

So [`save.c`](save.c) does not replace the old score. It writes a new record behind it, as in a diary, and the last valid record counts:

```c
  const uint32_t record[4] = {name, value, ~(uint32_t)value, 0};
```

| Number | Purpose |
| --- | --- |
| `name` | Which value this is. Bunny Run's is the letters "BUNY" as a number |
| `value` | The score |
| `~value` | The score with all bits flipped, as a check |
| 0 | Unused; flash is written in groups of four such numbers |

If the power fails while writing, `value` and `~value` do not match, the record is ignored, and the older one still counts. A sector has room for 512 records. When it is full, the newest values are copied to a second sector, and the old sector is erased only when its turn comes again. At no moment is the only copy gone.

## 11. Testing

Run this in the `gamebox` folder (it needs `make` and `gcc`, and takes a minute or two):

```bash
make check
```

It compiles the real game for your PC, with a fake screen, fake buttons and a fake clock. For Bunny Run, [`test/test_bunny.c`](test/test_bunny.c) checks two kinds of things.

**Single rules.** A test builds a small situation and checks the result with `assert`, which stops the program if its condition is false:

```c
  new_game();
  *row_at(START + 1) = (row_t){.kind = ROAD, .speed = 2, .count = 1, .x = {-4}, .len = {1.6f}};
  jump(0, 1); wait(0.5f);
  assert(!b.fate);
  wait(2);
  assert(b.fate == HIT);
```

A road with one car; the bunny hops onto it and lives; two seconds later the car has hit it.

**Whole worlds.** `explore()` proves that 40 random worlds can be crossed for 400 rows:

```c
  for (int seed = 1; seed <= 40; seed++) {
    int reached = explore(seed * 7919, START + 400);
    if (reached < START + 400) { printf("bunny world %d: stuck at row %d\n", seed, reached - START); exit(1); }
  }
```

It does not play one bunny but all of them. Every 0.3 seconds, each living bunny tries five things: wait, or hop in one of four directions. Bunnies that die are dropped. Of those that end up at nearly the same place only the best is kept, or there would soon be billions. If one of them gets to row 400, there is a way.

Know what a test proves and what it does not. This one shows that a *perfect* player can cross these 40 worlds. It does not show that every world can be crossed, or that the game is fun or easy enough. For example, it still passes with `CAR_SPEED` at 4.0, and even if all river lanes drift the same way. Whether a game feels fair is found out by playing.

## 12. Exercises

Work on a Git branch (`git switch -c my-bunny`), so you can always go back. After each change, try it in the browser and run `make check`.

### A. Change a number

1. Set `CAR_SPEED` from `1.3f` to `4.0f`. Does the test still pass? Can *you* still cross?
2. Set `HOP` to `0.12f`, then to `0.32f`. One of the two makes `make check` fail. Which line does it name, and is the game or the test wrong?
3. Set `NIGHT_EVERY` to `10` and `NIGHT_ROWS` to `8`, to see the night without hopping 100 rows first.

<details><summary>Answers</summary>

1. Yes, the test passes: it never gets nervous.
2. `0.32f` fails in `test_rules()`, at an `assert` about the ice. The tests wait 0.3 seconds after a hop, and this hop is not finished by then. The game works; the test relies on hops being shorter than that.
3. Night falls after 10 rows and lasts 8. It is milder than the real one, because it gets darker by only 3 of 32 steps per row and has just 4 rows to do so. See the line that sets `night` in `draw_world()`.

</details>

### B. Change a colour

4. The grass has two colours, so you can see the rows. They are in `draw_ground()`:

   ```c
    flat(-EDGE - 0.5f, EDGE + 0.5f, z0, z1, 0, r & 1 ? RGB(136, 214, 84) : RGB(122, 200, 76));
   ```

   Make the grass pink. What does `r & 1` do here?
5. Give the bunny another fur, in `draw_bunny()`.
6. In `draw_car()`, replace one `light(` by `front(`. Then look at the car at night.

<details><summary>Answers</summary>

4. For example `RGB(240, 170, 200) : RGB(225, 150, 185)`. `r & 1` is the last bit of the row's number: 1 for odd rows, 0 for even ones.
5. `fur = RGB(...)`, in the second line of the function.
6. The lamp gets as dark as the rest. Both functions take the same inputs, so nothing else has to change.

</details>

### C. Add an obstacle: cacti

A cactus blocks the way like a rock on the ice, but the ground is sand and nothing slides. There are five small changes, all in `bunny.c`.

**1. Name it.** Add `CACTUS` to `ground_t`, *before* `BRIDGE`:

```c
// New code, not in the game
typedef enum { GRASS, ROAD, RIVER, TRENCH, RAIL, POND, ICE, SWAMP, GEYSER, CACTUS, BRIDGE } ground_t;
```

Why before? The test has an array with `BRIDGE + 1` places, one for each kind. If `CACTUS` came after `BRIDGE`, the test would write behind the end of that array.

**2. Build it.** At the top of `add_section()`, change `19` to `20`, so that the dice can also show 19:

```c
// New code, not in the game
  int pick = made < START + 4 ? 0 : rnd(made < START + 20 ? 15 : 20), first = made;
```

Then put this between the `pick == 18` part and the last `} else`, which builds railways:

```c
// New code, not in the game
  } else if (pick == 19) {
    int path = rnd(2 * EDGE + 1); // free of cacti all the way
    for (int n = 2 + rnd(2); n; n--) add_row(CACTUS)->open = random_columns(6) | 1 << path;
```

**3. Block the bunny.** In `blocked()`, treat it like ice. Mind the extra brackets:

```c
// New code, not in the game
  return ((l->kind == ICE || l->kind == CACTUS) && !is_open(l, x)) || has_bale(l, x) ||
         (l->kind == BRIDGE && is_open(l, x) && bridge_lift(l) > 0);
```

**4. Draw the sand.** In `draw_ground()`, before `} else if (l->kind == RAIL) {`:

```c
// New code, not in the game
  } else if (l->kind == CACTUS) {
    flat(-16, 16, z0, z1, 0, r & 1 ? RGB(236, 206, 140) : RGB(226, 196, 130));
```

**5. Draw the cacti.** In `draw_things()`, inside the first `for` loop, before `if (has_bale(l, c)) {`:

```c
// New code, not in the game
    if (l->kind == CACTUS && !is_open(l, c)) {
      box(c - 0.12f, c + 0.12f, r - 0.12f, r + 0.12f, 0, 0.9f, RGB(40, 140, 70));
      box(c - 0.34f, c + 0.34f, r - 0.08f, r + 0.08f, 0.4f, 0.55f, RGB(40, 140, 70));
    }
```

Like the ice, cacti appear only after about 20 rows. To meet them at once while trying, write `int pick = 19, first = made;` for a while.

Run `make check`. It should pass, because `path` always leaves a way. The test also wants to meet every kind of row more than 200 times. With only one row of cacti per section it failed for that reason.

**Questions**

7. What happens if you forget step 4?
8. What could go wrong if you leave out `| 1 << path`?
9. Harder: let cacti sting instead of block. You need a new name in `fate_t`, a check in `land()`, and a text in `why[]` in `game_over()`. What happens without the text?

<details><summary>Answers</summary>

7. The last `else` in `draw_ground()` draws water, so the cacti stand in a river.
8. Two rows could have no free columns that connect, and the world would end there. `random_columns(6)` picks six times but may pick the same column twice, so even the number of free columns varies.
9. The missing place in `why[]` holds a null pointer, an address of nothing. `strlen()` would try to read text there, which is undefined behaviour: probably a crash on the PC.

</details>

## 13. Glossary and common mistakes

### Common mistakes

**Dividing whole numbers.** `int / int` drops the fraction: `1 / 2` is 0. In `hardness()`, `80.0f` makes the calculation a `float`:

```c
// Not from the game
(r - START) / (r - START + 80)      // wrong: always 0
(r - START) / (r - START + 80.0f)   // right: 0 to 1
```

**Leaving an array.** `x[MAX_THINGS]` has places 0 to 9. Writing to `x[10]` changes some other variable, often without any error message. That is why `fill_lane()` checks `l->count < MAX_THINGS` in its loop.

**`=` instead of `==`.** One `=` stores, two compare:

```c
// Not from the game
if (b.fate = HIT)    // wrong: kills the bunny, and is always true
if (b.fate == HIT)   // right: asks
```

The tests are compiled with `-Wall`, which warns about this. Read the warnings.

**Large local arrays.** Ordinary variables in a function live on the **stack**, and the badge has 16 KB for it. One full picture needs 320 x 240 x 2 = 153,600 bytes:

```c
// Not from the game
void my_game_run(void) {
  uint16_t copy[LCD_H][LCD_W];          // wrong: crashes on the badge
  static uint16_t copy2[LCD_H][LCD_W];  // not on the stack, but 150 KB of RAM: more than is free
}
```

`static` moves an array off the stack. `pause.c` does this with the 27,200 bytes behind its panel: `static uint16_t under[H][W];`. Your PC has a much larger stack, so `make check` does not find this mistake. On the badge the backlight blinks fast.

**Smaller ones**

| Mistake | Right |
| --- | --- |
| `queued && BTN_UP` is true for *any* button | `queued & BTN_UP` |
| `mask & 1 == 0` means `mask & (1 == 0)` | `(mask & 1) == 0` |
| `fb[x][y]` | `fb[y][x]`, the line first |
| Drawing outside the screen with `fb[y][x] = ...` | `lcd_pixel()` and `lcd_fill()` check the edges for you |
| Moving by a fixed amount per frame | Multiply by `dt`, or calculate from `now` |

### Glossary

| Word | Meaning |
| --- | --- |
| Address | The place of a value in memory |
| Array | A fixed number of values of one type, side by side, counted from 0 |
| Bit | One 0 or 1 |
| Bitwise AND, OR | `&` and `\|`: combine two numbers bit by bit |
| Delta time | `dt`, the seconds since the last frame |
| Enum | A list of names that stand for numbers |
| Flash | Memory that keeps its content without power |
| Float | A number with a fraction |
| Frame | One picture, and one trip around the game loop |
| Framebuffer | The array that holds the picture before it is sent, here `fb` |
| Header | A `.h` file that says what other files may use |
| Macro | A name or short form made with `#define` |
| Mask | A number whose bits are used as a set |
| Member | One value inside a struct |
| Null pointer | A pointer that points to nothing |
| Pointer | A variable that holds an address |
| RGB565 | A colour in 16 bits: 5 red, 6 green, 5 blue |
| Ring buffer | An array whose slots are used again from the start |
| Seed | The first value of a random number generator |
| Sector | The smallest part of the flash that can be erased |
| Stack | The memory for a function's ordinary variables, free again when it returns |
| State | Everything the game must remember between frames |
| Struct | Several named values in one |
| Undefined behaviour | After such a mistake C promises nothing: it may crash, or seem to work |

**Next:** [`BLACKJACK.md`](BLACKJACK.md) explains a very different game in the same way. To make your own, see "Adding a game" in [`CLAUDE.md`](../CLAUDE.md).
