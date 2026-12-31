// Runs Cosy Room against a fake temperature and humidity sensor.
#include "../room.c"
#include <assert.h>

// In test_games.c
void save(const char *path);
extern uint32_t ms, menu_at, pixels_sent;
extern uint8_t pressed_now;
extern int backlight, led_peak, led_jump;

static int temp_now, humidity_now, backlight_seen, last_temp, last_humidity;
static bool answers = true;
bool badge_air(int *temperature, int *humidity) {
  backlight_seen = backlight;
  *temperature = last_temp = temp_now + 4 * sinf(ms / 40000.0f);
  *humidity = last_humidity = fmaxf(0, fminf(1000, humidity_now + 30 * sinf(ms / 90000.0f)));
  return answers;
}

static void visit(int temp, int humidity, int seconds, const char *path) {
  temp_now = temp;
  humidity_now = humidity;
  menu_at = ms + seconds * 1000;
  led_peak = led_jump = 0;
  room_run();
  menu_at = UINT32_MAX;
  assert(backlight == 100); // the menu must not stay dim
  save(path);
}

void test_room(void) {
  assert(floor_to(-1, 5) == -5 && floor_to(-5, 5) == -5 && floor_to(0, 5) == 0 && floor_to(224, 5) == 220);
  char s[16];
  tenths(s, -4);
  assert(!strcmp(s, "-0.4"));
  // Noise around a limit must not change the mood, a real change must.
  assert(next_mood(COMFY, 261, 450) == COMFY && next_mood(HOT, 259, 450) == HOT);
  assert(next_mood(COMFY, 270, 450) == HOT && next_mood(COLD, 220, 450) == COMFY);
  assert(next_mood(LOST, 220, 700) == HUMID);

  visit(224, 450, 900, "build/room_comfy.ppm");
  assert(!led_peak && backlight_seen == DIM);
  assert(points == POINTS);
  assert(cards[0].history[POINTS - 1] == last_temp && cards[1].history[POINTS - 1] == last_humidity); // old points are dropped, not the new ones
  visit(150, 450, 200, "build/room_cold.ppm");
  visit(300, 200, 60, "build/room_hot.ppm");
  assert(led_peak == moods[HOT].led[0] && led_jump <= 2); // a smooth fade, up to full
  visit(224, 200, 3, "build/room_dry.ppm");
  visit(224, 800, 700, "build/room_humid.ppm");
  visit(-450, 0, 100, "build/room_min.ppm"); // ends of the sensor's range
  visit(1296, 1000 - 30, 100, "build/room_max.ppm");
  add_point(1300, 1000);
  draw_card(&cards[0], true, 1300);
  draw_card(&cards[1], true, 1000);
  answers = false;
  visit(0, 0, 10, "build/room_lost.ppm");
  assert(points == 0);
  answers = true;

  pressed_now = BTN_UP; // being used, so it stays bright
  visit(224, 450, 100, "build/room_comfy2.ppm");
  pressed_now = 0;
  assert(backlight_seen == 100);

  pixels_sent = 0;
  visit(224, 450, 100, "build/room_comfy2.ppm");
  printf("room: %u%% of the screen sent per frame, one frame per second\n", pixels_sent / 100 / 768);
}
