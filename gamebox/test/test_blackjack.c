// Checks the blackjack rules, then plays whole rounds through the real game with known cards.
#include "../blackjack.c"
#include <assert.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, pixels_sent;
extern uint8_t held_now;
extern uint8_t (*pilot)(void);

// "A K 10" to a hand, all spades.
static hand_t hand_of(const char *s) {
  static const char ranks[] = "A23456789TJQK";
  hand_t h = {0};
  for (; *s; s++)
    if (*s != ' ') h.cards[h.count++] = (card_t){.card = strchr(ranks, *s) - ranks, .turn = 1};
  return h;
}

static void test_rules(void) {
  static const struct { const char *cards; int total; } totals[] = {
    {"A K", 21}, {"A A", 12}, {"A A 9", 21}, {"A 6", 17}, {"A 6 T", 17}, {"K Q 2", 22}, {"A A A A 7", 21}, {"T J", 20},
  };
  for (size_t i = 0; i < sizeof totals / sizeof *totals; i++) {
    hand_t h = hand_of(totals[i].cards);
    assert(hand_total(&h, true) == totals[i].total);
  }
  static const struct { const char *player, *dealer; int back; } results[] = { // the stake is included
    {"T 9", "T 8", 200}, {"T 8", "T 9", 0}, {"T 9", "T 9", 100}, {"T 9", "T 6 6", 200}, {"T 9 5", "T 6 6", 0},
    {"A K", "T 9", 250}, {"A K", "A Q", 100}, {"A K", "7 7 7", 250}, {"7 7 7", "A K", 0},
  };
  for (size_t i = 0; i < sizeof results / sizeof *results; i++) {
    hand_t p = hand_of(results[i].player), d = hand_of(results[i].dealer);
    assert(payout(100, &p, &d) == results[i].back);
  }
  assert(max_bet(5) == 0 && max_bet(10) == 10 && max_bet(115) == 110 && max_bet(1000) == 200);

  rng = 1;
  for (int i = 0; i < 20000; i++) {
    new_deck();
    uint64_t seen = 0;
    for (int c = 0; c < 52; c++) seen |= 1ull << deck[c];
    assert(seen == (1ull << 52) - 1);
    hand_t h[2] = {{.count = 0}, {.count = 0}};
    deck_left = RESHUFFLE_BELOW;
    for (int who = 0; who < 2; who++) // the greediest player, then the dealer
      while (h[who].count < 2 || hand_total(&h[who], true) < (who ? 17 : 21)) {
        assert(deck_left > 0 && h[who].count < MAX_HAND);
        h[who].cards[h[who].count++].card = deck[--deck_left];
      }
  }
}

static void test_lines(void) {
  for (size_t t = 0; t < sizeof lines / sizeof *lines; t++) {
    assert(lines[t][0] && lines[t][1] && !lines[t][12]);
    for (int i = 0; lines[t][i]; i++) {
      int rows = 1, length = 0;
      for (const char *s = lines[t][i]; *s; s++) {
        if (*s == '/') { rows++; length = 0; }
        else assert(++length <= 11);
      }
      assert(rows <= 3);
    }
  }
}

// --- The pilot: L = stand, R = hit, U = double, M = MENU; impatient during animations if asked ---
static const char *moves;
static bool impatient;
static int most_cards, frames;
static uint8_t play(void) {
  if (held_now) return 0; // leaving
  frames++;
  if (player.count > most_cards) most_cards = player.count;
  if (busy) return impatient ? BTN_RIGHT : 0; // must never count as a hit
  if (betting) return BTN_RIGHT;
  switch (*moves++) {
    case 'L': return BTN_LEFT;
    case 'R': return BTN_RIGHT;
    case 'U': return BTN_UP;
    case 'M': return held_now = BTN_MENU;
  }
  assert(!"the game wants a move that was not planned");
  return 0;
}

static void test_round(const char *cards, int before, int stake, const char *actions, int after, int most) {
  for (int run = 0; run < 2; run++) {
    impatient = run;
    save_store(SAVE_CHIPS, before);
    sit_down();
    assert(chips == before);
    int order[20], count = 0;
    for (const char *s = cards; *s;) order[count++] = strtol(s, (char **)&s, 10);
    deck_left = 20;
    for (int i = 0; i < 20; i++) deck[19 - i] = i < count ? order[i] : 0;
    bet = stake;
    moves = actions;
    most_cards = 0;
    pilot = play;
    place_bet();
    assert(bet == stake);
    play_round();
    pilot = 0;
    held_now = 0;
    assert(!*moves && chips == after && save_load(SAVE_CHIPS) == after && most_cards == most);
    assert(quit || (bet == stake && deck_left == 20 - count && !player.count && !dealer.count && chips_goal == after));
    assert(best >= after && save_load(SAVE_CHIPS_BEST) <= best);
  }
}

static void test_rounds(void) {
  test_round("0 21 12 30", 100, 10, "", 115, 2);          // blackjack
  test_round("4 18 5 22 11 35", 100, 30, "U", 160, 3);    // doubled, the dealer busts
  test_round("1 12 14 6 27 40 2 15 28 0", 1000, 200, "RRRRRRL", 1200, 8);
  test_round("10 24 5 49 38", 10, 10, "R", 0, 3);         // bust
  test_round("9 13 8 25", 100, 10, "", 90, 2);            // the dealer's blackjack
  test_round("9 24 5 49", 100, 10, "M", 90, 2);           // leaving loses the bet
  test_round("9 22 8 21", 100, 10, "L", 100, 2);          // a tie
  test_round("0 13 12 25", 100, 10, "", 100, 2);          // two blackjacks

  save_store(SAVE_CHIPS, 5);
  sit_down();
  broke();
  assert(chips == 100 && save_load(SAVE_CHIPS) == 100);
}

// --- Random play from the menu: nothing may get stuck, and leaving must always work ---
static int leave_after;
static uint8_t mash(void) {
  assert(chips >= 0 && deck_left >= 0 && player.count <= MAX_HAND && dealer.count <= MAX_HAND);
  if (--leave_after <= 0) return held_now = BTN_MENU;
  return ms / 20 % 7 ? 0 : 1 << (1 + ms / 140 * 7 % 4);
}

static void shot(const char *path) { draw(); lcd_flush(); save(path); }

static void scene(const char *mine, const char *his, mood_t m, topic_t topic) {
  sit_down();
  deck_left = 40;
  player = hand_of(mine);
  dealer = hand_of(his);
  for (int i = 0; i < player.count; i++) { player.cards[i].card += i % 4 * 13; player.cards[i].y = PLAYER_Y; }
  for (int i = 0; i < dealer.count; i++) { dealer.cards[i].card += (i + 1) % 4 * 13; dealer.cards[i].y = DEALER_Y; }
  mood = m;
  stack = (pile_t){.amount = 180, .x = SPOT_X, .y = SPOT_Y};
  say(topic);
  for (int i = 0; i < 40; i++) draw(); // cards settle
}

void test_blackjack(void) {
  test_rules();
  test_lines();
  test_rounds();
  pilot = mash;
  for (int i = 0; i < 60; i++) {
    int length = leave_after = 1 + i * i * 4;
    uint32_t start = ms;
    blackjack_run();
    held_now = 0;
    assert(ms - start < (length + 3) * 20u + 1000); // holding MENU always works
  }
  pilot = 0;

  save_store(SAVE_CHIPS, 100);
  scene("T 7", "K 9", SMUG, SAY_SMUG);
  dealer.cards[1].turn = 0;
  set_hints("DOUBLE", 0, "STAND", "HIT");
  shot("build/blackjack_turn.ppm");
  scene("A K", "9 8", SHOCKED, SAY_BLACKJACK);
  lights = RAINBOW;
  show_banner("BLACKJACK!", GOLD);
  throw_confetti();
  pixels_sent = 0;
  for (int i = 0; i < 25; i++) frame();
  printf("blackjack: %u%% of the screen sent per frame with confetti\n", pixels_sent / 25 / 768);
  save("build/blackjack_win.ppm");
  scene("J Q 5", "9 8", LAUGH, SAY_BUST);
  show_banner("BUST!", mix(RED, WHITE, 6));
  game_ms += 800;
  shot("build/blackjack_bust.ppm");
  sit_down();
  mood = SULK;
  betting = true;
  bet = 180;
  stack = (pile_t){.amount = 180, .x = 146, .y = 197};
  set_hints("BET +", "BET -", "ALL IN", "DEAL");
  shot("build/blackjack_bet.ppm");
}
