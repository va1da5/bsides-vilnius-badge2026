# How the Blackjack game works: a guide for C beginners

Jan 1, 2027 · @Vaidas

## Start here

The Blackjack game is one C file, `gamebox/blackjack.c`, of about 1,000 lines. Roughly 30 of them are the rules; most of the rest draws, animates and talks. You can understand the rules in an afternoon, even if C is new to you.

You need to know what a variable, an `if` and a loop are. Everything else is explained when it first appears, and the glossary at the end repeats the short version.

**Play it first.** From the `gamebox` folder, run:

```bash
make web-serve
```

Then open `http://localhost:8000/#blackjack`. This needs Podman, a tool that runs programs in containers. The arrow keys are the badge’s buttons, and holding Esc leaves the game. After you change the code, reload the page and it rebuilds.

**How to read this guide**

1. Read the rules, the big picture and the C basics in order.
2. Keep `blackjack.c` open beside you. The guide names functions, such as `hand_total`; search for the name to find the code.
3. Skip the drawing section the first time if it feels heavy. Nothing later depends on it.
4. Do the exercises. Changing code teaches more than reading it.

Long lines from the game are sometimes split here to fit the page, and comments starting with `//` may be added. Where a snippet is simplified, the text says so.

## The rules of the game

You try to get closer to 21 than the dealer without going over. Going over 21 is called a **bust**, and it loses at once.

| Card              | Worth                                      |
| ----------------- | ------------------------------------------ |
| 2 to 10           | Its number                                 |
| Jack, queen, king | 10                                         |
| Ace               | 11, or 1 if 11 would take the hand over 21 |

A round goes like this:

1. You bet between 10 and 200 chips, in steps of 10.
2. You and the dealer get two cards each. One of the dealer’s cards lies face down.
3. You **hit** (take a card), **stand** (stop) or **double** (twice the bet, exactly one more card, then stop). Reaching 21 stops your turn by itself.
4. The dealer turns over the hidden card and draws until they have 17 or more.
5. The higher total wins.

| Result                                  | You get back for a bet of 10 | Profit |
| --------------------------------------- | ---------------------------- | ------ |
| Blackjack: 21 with your first two cards | 25                           | +15    |
| Win                                     | 20                           | +10    |
| Tie, also when both have blackjack      | 10                           | 0      |
| Loss                                    | 0                            | -10    |

You start with 100 chips. With fewer than 10 left you cannot bet, so the jester laughs and gives you a fresh 100.

### Why these rules make a good game

- **You act first.** If you bust, you lose even if the dealer would have busted too. This is the dealer’s main advantage.
- **The dealer has no choices.** A fixed rule (“draw below 17”) is easy to program and lets the player plan.
- **One card is hidden.** You decide with incomplete information, which is where the tension comes from.
- **Doubling is a risk you choose.** You may bet more exactly when your hand looks strong.

## The big picture

Every game repeats the same three steps many times a second: draw a picture, read the buttons, update the world. One repetition is a **frame**. This game shows at most 50 frames a second.

### The files

| File                    | What it gives the game                                                    |
| ----------------------- | ------------------------------------------------------------------------- |
| `blackjack.c`           | The whole game                                                            |
| `games.h`               | The list of games, plus shared helpers such as `rnd()` and `play_frame()` |
| `lcd.h`, `lcd.c`        | Drawing: rectangles, text, colours                                        |
| `badge.h`, `badge.c`    | The hardware: screen, buttons, lights, tilt sensor                        |
| `save.c`                | Numbers that survive switching off                                        |
| `pause.c`               | Holding MENU to pause or leave                                            |
| `test/test_blackjack.c` | Automatic checks of the rules and whole rounds                            |

A `.h` file is a **header**. It says which functions exist; the `.c` file holds their code. `#include "lcd.h"` tells the compiler about `lcd_fill()` without showing how it works.

`blackjack.c` is organised from simple to complex: constants, types, jokes, rules, shapes, pictures, state, one frame, animations, one round. C reads a file from top to bottom, and a function must be declared before it is used. So the best place to start reading is often the **bottom**.

### The main function of the game

This is the last function in the file, and it is the whole game in 14 lines:

```c
void blackjack_run(void) {
  rng = badge_ms() | 1;   // start the random numbers
  sit_down();             // reset everything
  say(SAY_HELLO);
  pause_for(1300);        // 1.3 seconds
  while (!quit) {
    if (chips < MIN_BET) broke();
    else {
      if (deck_left < RESHUFFLE_BELOW) shuffle();
      place_bet();
      if (!quit) play_round();
    }
  }
}
```

Read it aloud: until the player quits, give chips to a broke player; otherwise shuffle if needed, take a bet and play a round. Good function names make code read like a sentence.

`!quit` means “not quit”. `quit` becomes true when the player holds MENU.

### One frame

The function `frame()` does the three steps. This version is simplified:

```c
static uint8_t frame(void) {
  if (quit) return 0;
  draw();                          // 1. draw the picture
  light_up();                      //    and set the lights
  uint8_t pressed = play_frame();  // 2. show it, wait, read the buttons
  game_ms += dt;                   // 3. move the game's clock
  if (pressed & BTN_EXIT) quit = true;
  return pressed;
}
```

`dt` is the time since the last frame, in milliseconds. Many games keep one big loop and a variable saying which phase they are in. This one is simpler to follow: each phase, such as betting, has its own loop that calls `frame()`.

## C basics, seen in this code

### Types: what kind of value is stored

Every C variable has a type, and the type never changes.

| Type           | Holds                                        | Example in the game           |
| -------------- | -------------------------------------------- | ----------------------------- |
| `int`          | Whole numbers                                | `static int chips;`           |
| `float`        | Numbers with a fraction                      | The position of a flying card |
| `bool`         | `true` or `false`                            | `static bool quit;`           |
| `uint8_t`      | 0 to 255 (8 bits)                            | The pressed buttons           |
| `uint16_t`     | 0 to 65,535 (16 bits)                        | The colour of one pixel       |
| `uint32_t`     | 0 to about 4.3 billion (32 bits)             | Time in milliseconds          |
| `const char *` | The address of text that must not be changed | A joke                        |

Chips are `int`, never `float`, because fractions in a `float` are rounded. Money should be counted in whole units.

### Constants with `#define`

```c
#define MIN_BET 10
#define MAX_BET 200
#define START_CHIPS 100
```

Before compiling, C replaces each name with its value, as plain text. `MAX_BET` explains itself, while a bare `200` in the middle of the code does not. It also means a change is made in one place.

### Lists of names with `enum`

```c
typedef enum { CALM, SMUG, NERVOUS, SHOCKED, LAUGH, SULK } mood_t;
```

The compiler numbers these from 0: `CALM` is 0, `SMUG` is 1 and so on. `typedef` gives the new type a name, `mood_t`. Now `mood = LAUGH;` is valid and readable.

### Grouping values with `struct`

```c
typedef struct {
  int card;                 // which card, 0 to 51
  float x, y, turn, lift;   // where it is and how far it has turned
  bool moving;              // still flying?
} card_t;

typedef struct {
  card_t cards[MAX_HAND];   // room for 12 cards
  int count;                // how many are really there
} hand_t;
```

A struct is a box with named compartments. A hand is a struct that contains an array of other structs. You reach inside with a dot: `player.count`, `player.cards[0].card`.

A C array has a fixed size and does not know how many of its places are in use. That is why `hand_t` needs `count`. You will see this pair, an array and its count, in nearly every C program.

### Arrays start at 0

`int deck[52]` has places `deck[0]` to `deck[51]`. There is no `deck[52]`, and C will **not** warn you reliably if you use it. This loop is the standard way to visit every place:

```c
for (int i = 0; i < 52; i++) deck[i] = i;
```

### Functions

```c
static int max_bet(int chips) {
  return chips > MAX_BET ? MAX_BET : chips - chips % MIN_BET;
}
```

From left to right: `static` keeps the function private to this file, `int` is the type of the answer, `max_bet` is the name and `int chips` is the input.

Two operators are worth learning here:

- `condition ? a : b` means “if the condition is true then `a`, else `b`”.
- `%` is the remainder of a division. `115 % 10` is 5, so with 115 chips the highest bet is 115 - 5 = 110.

### Pointers: where something lives

A pointer holds the **address** of a value instead of the value itself. Compare a house with a note saying where the house is.

| Code        | Meaning                                              |
| ----------- | ---------------------------------------------------- |
| `&player`   | The address of `player`                              |
| `hand_t *h` | `h` holds the address of a hand                      |
| `*h`        | The hand at that address                             |
| `h->count`  | The `count` inside that hand, short for `(*h).count` |

The game uses pointers so that one function works for both hands:

```c
deal(&player, PLAYER_Y, true);    // a card for you, face up
deal(&dealer, DEALER_Y, false);   // a card for the dealer, face down
```

C gives a function **copies** of its inputs. If `deal` received the hand itself, it would add a card to a copy and the real hand would stay unchanged. With the address, it changes the original.

A function that only looks promises so with `const`, as in `hand_total(const hand_t *h, bool all)`. The compiler then rejects code that tries to change the hand.

### Three meanings of `static`

| Where                               | Effect                                                                     |
| ----------------------------------- | -------------------------------------------------------------------------- |
| Before a function                   | Only this file can call it                                                 |
| Before a variable outside functions | Only this file can use it; it lives as long as the program and starts at 0 |
| Before a variable inside a function | It keeps its value between calls                                           |

Most of the game’s state is in variables of the second kind, such as `chips`, `deck` and `mood`. That is convenient in a small game, because every function can reach them. In a large program it becomes hard to know who changed what, so there you pass values to functions instead.

## Cards, deck and luck

### A card is one number

The game stores a card as a number from 0 to 51. Two calculations recover the rest:

```c
int rank = card % 13;   // 0 = ace, 1 = two, ... 9 = ten, 10 = jack, 11 = queen, 12 = king
int suit = card / 13;   // 0 = spades, 1 = hearts, 2 = clubs, 3 = diamonds
```

Dividing two `int` values drops the fraction, so `30 / 13` is 2. Card 30 has rank 4 (a five) and suit 2 (clubs): the five of clubs.

Choosing a compact form like this is called **data representation**. A good choice makes later code short: a full deck is simply the numbers 0 to 51.

### Shuffling

```c
static void new_deck(void) {
  for (int i = 0; i < 52; i++) deck[i] = i;   // a sorted deck
  for (int i = 51; i > 0; i--) {
    int j = rnd(i + 1), swap = deck[i];       // pick a place from 0 to i
    deck[i] = deck[j];                        // swap the two cards
    deck[j] = swap;
  }
  deck_left = 52;
}
```

This is the **Fisher-Yates shuffle**. Imagine picking a random card from a pile and putting it at the end, then repeating with the cards not yet picked. Given good random numbers, every order is equally likely.

The third variable, `swap`, is needed because `deck[i] = deck[j]` destroys the old value of `deck[i]`.

The `+ 1` matters. `rnd(n)` returns 0 to n - 1, so `rnd(i + 1)` can also return `i`, which leaves the card in place. With `rnd(i)` no card could ever stay where it was, and some orders would never appear.

### Taking a card

```c
deck[--deck_left]
```

`--deck_left` first subtracts 1 and then uses the result. With 52 cards left, this takes `deck[51]` and leaves 51. Nothing is erased; the counter only marks how much of the array still counts as the deck. A structure where you always take the last item is called a **stack**.

The game never checks for an empty deck while dealing. It does not have to: it reshuffles between rounds when fewer than 20 cards are left, and one round can never use that many.

### Where luck comes from

A computer follows instructions, so it cannot really be random. It calculates numbers that only look random. This function is in `maze.c` and all games share it:

```c
int rnd(int n) {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng % n;
}
```

The method is called **xorshift**. `<<` and `>>` move the bits of a number left or right, and `^=` mixes the moved copy back in. You do not need to follow each bit. Remember three things:

- The starting value of `rng`, called the **seed**, decides the whole sequence. The same seed gives the same cards.
- The game takes the seed from the clock: `rng = badge_ms() | 1`. You start at a slightly different millisecond each time, so the cards differ.
- The seed must never be 0, because shifting and mixing zeros gives 0 forever. `| 1` switches on the lowest bit, which makes any number non-zero.

This is fine for a game with play chips. For real money or passwords it would be unsafe, because someone who knows the method can work out the next numbers.

## Counting a hand and paying out

### The total of a hand

```c
static int hand_total(const hand_t *h, bool all) {
  int total = 0;
  bool ace = false;
  for (int i = 0; i < h->count; i++) {
    if (!all && (h->cards[i].moving || h->cards[i].turn != 1)) continue;
    int rank = h->cards[i].card % 13;
    total += rank < 9 ? rank + 1 : 10;
    ace |= rank == 0;
  }
  return ace && total <= 11 ? total + 10 : total;
}
```

Line by line:

1. Start with a total of 0 and no ace seen.
2. Visit each card in the hand.
3. If `all` is false, `continue` skips cards that are still flying or face down. The number shown beside the dealer’s hand uses this, so it never gives away the hidden card.
4. Ranks 0 to 8 are ace to nine and are worth `rank + 1`. Ten, jack, queen and king are worth 10.
5. `ace |= rank == 0` means “`ace` becomes true if this card is an ace, and stays true afterwards”.
6. Each ace was counted as 1. If there is an ace and 10 more still fits under 21, add 10, which turns that ace into 11.

Why is one bonus enough? Two aces at 11 would be 22, a bust, so at most one ace can ever count as 11.

| Hand           | Every ace as 1 | Add 10?            | Total    |
| -------------- | -------------- | ------------------ | -------- |
| Ace, 6         | 7              | Yes                | 17       |
| Ace, 6, 10     | 17             | No, it would be 27 | 17       |
| Ace, ace, 9    | 11             | Yes                | 21       |
| King, queen, 2 | 22             | No ace             | 22, bust |

### Who wins

```c
static int payout(int bet, const hand_t *player, const hand_t *dealer) {
  int p = hand_total(player, true), d = hand_total(dealer, true);
  if (p > 21) return 0;
  if (is_blackjack(player) != is_blackjack(dealer))
    return is_blackjack(player) ? bet * 5 / 2 : 0;
  if (d > 21 || p > d) return bet * 2;
  return p == d ? bet : 0;
}
```

The answer is the number of chips handed back, including the bet. `return` ends the function at once, so each line may assume that the earlier cases did not happen. **The order of the lines is part of the rules:**

1. The player busts: nothing back, whatever the dealer has.
2. Exactly one side has blackjack: that side wins. `!=` between two true-or-false values means “they differ”.
3. The dealer busts or has less: twice the bet.
4. A tie returns the bet; otherwise it is lost.

If lines 1 and 3 changed places, a player with 22 could win against a dealer with 20.

### Why `bet * 5 / 2` and not `bet * 2.5`

A blackjack pays 3 for every 2 chips bet, plus the bet itself: 2.5 times the bet. With whole numbers, the order of the calculation matters:

- `10 * 5 / 2` is `50 / 2`, which is 25. Correct.
- `5 / 2 * 10` is `2 * 10`, which is 20. Wrong, because `5 / 2` drops its fraction first.

Multiply first, divide last. Bets are multiples of 10, so the result is always whole.

## One round, step by step

`play_round()` is the director: it calls the other functions in the right order.

![Diagram: A blackjack or a bust skips part of the round (one round · 2 decisions)](imgs/chart-blackjack.png.png)

- Take the bet · place_bet, pay_in
- Deal four cards · deal, four times
- Any blackjack?
- You hit, stand or double (highlighted) · player_turn
- Over 21?
- Turn the hidden card · reveal, nobody draws
- Dealer draws to 17 · reveal, then deal in a loop
- Pay and clear the table · settle, clear_table
- Take the bet → Deal four cards
- Deal four cards → Any blackjack?
- Any blackjack? → You hit, stand or double: no
- You hit, stand or double → Over 21?
- Over 21? → Dealer draws to 17: no
- Dealer draws to 17 → Pay and clear the table
- Any blackjack? → Turn the hidden card: yes
- Turn the hidden card → Pay and clear the table
- Over 21? → Pay and clear the table: yes

The grey names are the functions to look for in `blackjack.c`.

### Betting: reading buttons

`place_bet()` repeats `frame()` and changes the bet until you press RIGHT:

```c
if (pressed & BTN_UP) bet += MIN_BET;
if (pressed & BTN_DOWN) bet -= MIN_BET;
if (pressed & BTN_LEFT) bet = max_bet(chips);
bet = clamp(bet, MIN_BET, max_bet(chips));
```

Five buttons fit in one number, because each has its own **bit**, a single 0 or 1:

| Button | Value | In binary |
| ------ | ----- | --------- |
| MENU   | 1     | 00001     |
| UP     | 2     | 00010     |
| DOWN   | 4     | 00100     |
| LEFT   | 8     | 01000     |
| RIGHT  | 16    | 10000     |

`&` keeps only the bits that are 1 on both sides. If UP and RIGHT are pressed, `pressed` is 18, or 10010. Then `pressed & BTN_UP` is 2, which C treats as true, and `pressed & BTN_DOWN` is 0, which is false. `|` does the opposite job and combines bits: `BTN_LEFT | BTN_RIGHT` means “either of these”.

Do not confuse them with `&&` (and) and `||` (or), which work on whole true-or-false values.

The last line, `clamp`, forces the bet into the allowed range. Changing first and correcting once afterwards is shorter than checking before every change.

### Your turn

This is `player_turn()`, simplified:

```c
while (!quit && hand_total(&player, true) < 21) {
  bool can_double = player.count == 2 && chips >= bet;
  // ... wait until an allowed button is pressed ...
  if (quit || pressed & BTN_LEFT) return;     // stand
  if (pressed & BTN_RIGHT) {                  // hit
    deal(&player, PLAYER_Y, true);
    continue;                                 // back to the top of the loop
  }
  pay_in(bet);                                // double: pay the same again
  stack.amount = bet *= 2;
  deal(&player, PLAYER_Y, true);              // exactly one more card
  return;
}
```

The loop’s condition does two jobs. At 21 your turn ends by itself, and above 21 it ends because you are bust.

`can_double` gives a rule a name. It is used twice: to decide whether the word DOUBLE is shown, and whether the UP button counts.

### The dealer’s turn

```c
while (!over && !quit && hand_total(&dealer, true) < 17) {
  pause_for(300);
  deal(&dealer, DEALER_Y, true);
}
```

The dealer’s whole strategy is `< 17`. The jester seems clever, but his moods and jokes are decoration. They never influence the cards.

### Presses during animations

Players get impatient and tap while cards fly. If such a tap counted as a hit, it could cost chips. So while `busy` is true, a press only makes the animation faster. This is a small rule with a large effect: the game feels quick and still never punishes you for it.

### Paying

`settle()` calls `payout()`, adds the chips and saves them. Only then does it choose the mood, lights, joke and banner. Results first, show second: if you leave during the celebration, your winnings are already safe.

## Drawing and animation

### The screen is an array

```c
extern uint16_t fb[LCD_H][LCD_W];   // 240 rows of 320 pixels
```

`fb` means **framebuffer**: one number per pixel, holding its colour. Writing `fb[10][50] = RED;` colours the pixel in row 10, column 50. The row comes first. Row 0 is at the **top**, so larger `y` values are further down.

Nothing appears until the finished picture is sent to the screen. That way you never see a half-drawn table.

### Colours in 16 bits

`RGB(r, g, b)` packs red, green and blue into one 16-bit number: 5 bits red, 6 green, 5 blue. Green gets the extra bit because our eyes are most sensitive to it. Two bytes per pixel instead of three saves a third of the memory.

### Painting from back to front

`draw()` paints like an artist: table first, then the jester, cards, chips, text and confetti. Later things cover earlier ones, so the order decides what is in front.

The table never changes, yet it is slow to draw because every pixel’s colour is calculated. So `draw_table()` draws it once and keeps a copy in a second array, `bg`. Each frame starts by copying `bg` back. Doing slow work once and keeping the result is called **caching**.

### Everything is made of rectangles

`lcd_fill(x, y, w, h, color)` fills a rectangle. An ellipse is a pile of one-pixel-high rectangles of different widths. A curve is a row of ellipses. The jester is built from these three.

Small pictures are text, which you can edit by eye. This is the heart:

```c
{".##.##.",
 "#######",
 "#######",
 "#######",
 ".#####.",
 "..###..",
 "...#..."},
```

### Movement: one number from 0 to 1

All animations use the same idea. `t` is the progress: 0 at the start, 1 at the end.

```c
float t = 0;
for (int start = game_ms; t < 1; frame()) {
  t = progress(start, 380);                    // how far through 380 ms are we?
  c->x = between(DECK_X, x, smooth(t));
}
```

Three one-line helpers do the work:

```c
static float progress(int start, int ms) {
  return quit ? 1 : fminf(1, (float)(game_ms - start) / ms);
}
static float smooth(float t) { return t * t * (3 - 2 * t); }
static float between(float a, float b, float t) { return a + (b - a) * t; }
```

- `progress` compares the clock with the starting time. `fminf(1, ...)` stops it at exactly 1, so the card always lands in the right place.
- `between` mixes two values. At `t` = 0.5 you are halfway. Programmers call this **linear interpolation**, or “lerp”.
- `smooth` bends the movement so it starts and ends gently. At `t` = 0.25 it gives about 0.16: a slow start.

`(float)` is a **cast**. Without it, `(game_ms - start) / ms` would divide whole numbers and give 0 until the very end.

### Why use time, not “5 pixels per frame”

If a card moved a fixed distance per frame, a slow device would show a slow game. With time, a slow device draws fewer pictures, but the card still arrives after 380 ms.

The game also has its own clock, `game_ms`. When you are impatient, that clock runs four times as fast, and everything speeds up together. No animation needs to know about it.

### Turning over a card

There is no 3D here. The card gets narrower, the picture is swapped when it is thinnest, and it gets wider again:

```c
render_card(turn < 0.5f ? CARD_BACK : card);
int w = fmaxf(2, nearest(CARD_W * fabsf(cosf(turn * PI))));
```

The cosine goes from 1 through 0 to -1 as `turn` goes from 0 to 1, and `fabsf` removes the minus sign. So the width goes from full to almost nothing to full.

### The jester’s jokes

`say()` copies every joke of a topic except the last one told into a small array, then picks one at random. So he never tells the same joke twice in a row. The end of each list is marked by an empty place, a null pointer, which is how the loop knows when to stop.

## Saving chips, and living on a small computer

### When to save

```c
static void pay_in(int amount) {
  chips_goal = chips -= amount;
  save_store(SAVE_CHIPS, chips);
}
```

The bet is taken **and saved** before the first card is dealt. Otherwise a player could see a bad hand, switch the badge off and have the chips back. When you design a game, ask what happens if the power goes off at each step.

`a = b -= c` works from right to left: first `chips` goes down, then `chips_goal` gets the new value.

### One fact, one place

| Variable      | Meaning                                                |
| ------------- | ------------------------------------------------------ |
| `chips`       | The truth: what you own, and what is saved             |
| `chips_goal`  | The number the counter should reach                    |
| `chips_shown` | The number on the screen now, rolling towards the goal |

Rules only ever look at `chips`. The other two exist for show. Keeping the truth apart from its display prevents many bugs.

### How `save.c` keeps numbers safe

The chip’s **flash memory** keeps data without power, but it can only be erased in large blocks. So `save.c` never overwrites a number. It adds a new record at the end, and the last valid record counts.

Each record holds the value twice, the second time with every bit flipped (`~value`). If the power fails in the middle of writing, the two do not match and the record is ignored.

### A computer without an operating system

Your laptop runs your program on top of an operating system. The badge has none: this program is the only thing running. This is called **bare-metal** programming.

|                                          | This badge    |
| ---------------------------------------- | ------------- |
| Processor speed                          | 120 MHz       |
| Working memory (RAM)                     | 640 KB        |
| One picture, 320 × 240 pixels of 2 bytes | 153,600 bytes |
| Stack                                    | 16 KB         |

Three such pictures (`fb`, `bg` and a copy of what the screen shows) take most of the memory. That explains several habits in the code:

- **Large arrays are `static` or global.** Ordinary variables inside a function live on the **stack**, a small area of 16 KB here. A full picture would not fit.
- **No `malloc`.** That function requests memory while the program runs. This game knows its limits in advance, 12 cards per hand and 60 pieces of confetti, so fixed arrays are enough and nothing can leak.
- **Only changed parts of the screen are sent.** Sending the whole picture takes at least 31 ms, too slow for 50 frames a second.

## Common C traps

C trusts you. It rarely checks for mistakes while the program runs, so learn these early.

| Trap                               | What happens                                                | In this game                                                                          |
| ---------------------------------- | ----------------------------------------------------------- | ------------------------------------------------------------------------------------- |
| Going past the end of an array     | You read or overwrite other data, perhaps without any error | `hand_t` has room for 12 cards, because 11 is the most that can make 21 with one deck |
| `=` instead of `==`                | `if (x = 5)` stores 5 in `x` and is always true             | `==` compares, `=` stores                                                             |
| Dividing whole numbers             | The fraction disappears: `5 / 2` is 2                       | `bet * 5 / 2` multiplies first                                                        |
| Comparing `float` with `==`        | Tiny rounding errors make “equal” values differ             | `turn != 1` is safe only because the animation ends on exactly 1                      |
| Forgetting to set a local variable | It holds whatever was in memory before                      | `int total = 0;`                                                                      |
| Mixing up `&` and `&&`             | `18 & 4` is 0, but `18 && 4` is true                        | Buttons use `&`, conditions use `&&`                                                  |
| Forgetting the end of a text       | Code keeps reading past it                                  | C marks the end of text with a hidden 0, so 11 letters need `char[12]`                |

Breaking the first rule is called **undefined behaviour**: C promises nothing about what happens next. The program may crash, or seem to work until next week.

### Let the compiler help

Always switch on warnings when you compile your own programs:

```bash
gcc -Wall -Wextra -g mygame.c -o mygame
```

Read every warning, and fix the first one first; later ones are often only consequences. Adding `-fsanitize=address,undefined` makes the program stop and report many of the mistakes above while it runs. On Fedora this needs the packages `libasan` and `libubsan`.

### Let tests help

`test/test_blackjack.c` checks the rules with `assert`, which stops the program if something is not true:

```c
assert(max_bet(5) == 0 && max_bet(115) == 110);
```

It also compares many hands with known totals, and plays whole rounds with a prepared deck. Run all tests with `make check` in the `gamebox` folder; it takes a little over a minute.

This works because `hand_total` and `payout` only calculate. They do not draw or wait, so a test can call them thousands of times in a moment. Keeping rules apart from pictures is one of the most useful habits in game programming.

## Practice

### A complete small version

This is a whole Blackjack for the terminal, without bets or pictures. It uses the same deck, shuffle and counting. Type it in by hand; your fingers and typing mistakes will teach you a lot.

```c
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int deck[52], deck_left;

static void new_deck(void) {
  for (int i = 0; i < 52; i++) deck[i] = i;
  for (int i = 51; i > 0; i--) {
    int j = rand() % (i + 1), swap = deck[i];
    deck[i] = deck[j];
    deck[j] = swap;
  }
  deck_left = 52;
}

static int hand_total(const int *cards, int count) {
  int total = 0, ace = 0;
  for (int i = 0; i < count; i++) {
    int rank = cards[i] % 13;
    total += rank < 9 ? rank + 1 : 10;
    if (rank == 0) ace = 1;
  }
  return ace && total <= 11 ? total + 10 : total;
}

static void show(const char *name, const int *cards, int count) {
  printf("%s:", name);
  for (int i = 0; i < count; i++)
    printf(" %c%c", "A23456789TJQK"[cards[i] % 13], "SHCD"[cards[i] / 13]);
  printf("  = %d\n", hand_total(cards, count));
}

int main(void) {
  int player[12], dealer[12], p = 0, d = 0;
  srand(time(NULL));
  new_deck();
  player[p++] = deck[--deck_left];
  dealer[d++] = deck[--deck_left];
  player[p++] = deck[--deck_left];
  show("Dealer", dealer, d);

  while (hand_total(player, p) < 21) {
    char answer;
    show("You", player, p);
    printf("h = hit, s = stand: ");
    if (scanf(" %c", &answer) != 1 || answer == 's') break;
    if (answer == 'h') player[p++] = deck[--deck_left];
  }
  show("You", player, p);
  if (hand_total(player, p) > 21) {
    printf("Bust!\n");
    return 0;
  }
  while (hand_total(dealer, d) < 17) dealer[d++] = deck[--deck_left];
  show("Dealer", dealer, d);

  int mine = hand_total(player, p), his = hand_total(dealer, d);
  if (his > 21 || mine > his) printf("You win!\n");
  else if (mine == his) printf("Tie\n");
  else printf("Dealer wins\n");
  return 0;
}
```

Save it as `mini.c`, then build and run it:

```bash
gcc -Wall -Wextra -g mini.c -o mini
./mini
```

It shows a ten as `T`. `player[p++]` stores a card at place `p` and then adds 1 to `p`. `rand()` is C’s own random number function, and `srand(time(NULL))` seeds it from the clock.

Two ideas for extending it: ask for a bet and keep count of chips, then let the player play again without restarting.

### Exercises in the real game

Work on a copy or a Git branch, so you can always go back.

**Warm-up**

1. In `deal()`, change 380 to 1500. What happens, and what if you press arrows meanwhile?
2. Change `GOLD` to another colour and find everything that changed.
3. Add a joke to the list `SAY_DEAL`. Each row fits 11 characters, `/` starts a new row and three rows fit.

**Learn from failing tests**

4. Change `START_CHIPS` to 500 and run `make check`. A test fails. Read which line it names. Is the game wrong, or the test?
5. Change `bet * 5 / 2` to `5 / 2 * bet`. Predict the payout for a bet of 100, then run the tests.
6. Add a joke to `SAY_BET` as well. The list already holds 12 jokes and has 13 places. What is the last place for?
7. Change `rnd(i + 1)` to `rnd(i)` in `new_deck()`. All tests still pass, although the shuffle is now wrong. What could a test check to notice it?

**New rules**

8. When you bust, the hidden card stays hidden. Show it before `settle()` is called.
9. In many casinos the dealer draws on a **soft 17**, a 17 where an ace counts as 11. Write `is_soft_17()` and use it in the dealer’s loop.
10. Add **surrender**: DOWN gives up the hand and returns half the bet. That button is free during your turn.

- Hints and answers
  - **1:** Cards fly in slow motion. A press makes the clock run four times as fast.
  - **4:** The game is fine. The test expects a broke player to get exactly 100 chips, so the test must change with the rule.
  - **5:** 200 instead of 250, because `5 / 2` is 2.
  - **6:** For the null pointer that marks the end. Without it, `say()` reads past the list. Make `[13]` bigger, and change `others[13]` in `say()` and the check in `test_lines()` to match.
  - **7:** The tests only check that all 52 cards are there. With `rnd(i)`, no card ever stays in its place, so a test could shuffle many times and expect to see `deck[0] == 0` sometimes.
  - **8:** In `play_round()`, just before `settle();`, add `if (hand_total(&player, true) > 21) reveal();`.
  - **9:** Add the cards with every ace as 1. The hand is a soft 17 if that gives 7 and `hand_total()` gives 17. The loop then needs `hand_total(...) < 17 || is_soft_17(&dealer)` in brackets.
  - **10:** Hardest of all. Half of a 10-chip bet is 5, so think about what `max_bet()` and `broke()` do with a leftover 5.

### Where to go next

1. Finish the small version with bets, without looking at the game’s code.
2. Read `maze.c`, the Tilt Maze game. It adds physics: speed, friction and bouncing.
3. Make your own game. `CLAUDE.md` in the main folder has a section, “Adding a game”, with the steps.
4. For C itself, _The C Programming Language_ by Kernighan and Ritchie is short and classic. _C Programming: A Modern Approach_ by K. N. King is gentler for beginners.

## Glossary

| Word                | Meaning                                                                    |
| ------------------- | -------------------------------------------------------------------------- |
| Array               | A fixed number of values of one type, side by side, counted from 0         |
| Bare-metal          | Running without an operating system                                        |
| Bit                 | One 0 or 1, the smallest piece of data                                     |
| Cast                | Changing a value’s type for a calculation, such as `(float)x`              |
| Compiler            | The program that turns C into instructions for the processor               |
| Enum                | A list of names that stand for numbers                                     |
| Flash               | Memory that keeps its content without power                                |
| Frame               | One picture, and one trip around the game loop                             |
| Framebuffer         | The array that holds the picture before it is sent to the screen           |
| Header              | A `.h` file listing what other files may use                               |
| Interpolation       | Calculating a value between two others                                     |
| Null pointer        | A pointer that points to nothing, used here to mark the end of a list      |
| Pointer             | A variable that holds the address of another value                         |
| Seed                | The starting value of a random number generator                            |
| Stack (memory)      | The area for a function’s ordinary variables, freed when the function ends |
| State               | Everything the game must remember between frames                           |
| Struct              | Several named values grouped into one                                      |
| Undefined behaviour | A mistake after which C guarantees nothing                                 |
