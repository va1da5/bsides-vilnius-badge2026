// The browser's badge.c: the same functions, backed by the page (badge.js) instead of the hardware.
#define main firmware_main
#include "../main.c"
#undef main
#include "spi.h"
#include <emscripten.h>
#include <math.h>

#define FRAME_MS 20
#define SEND_MS 0.0004 // per pixel: 16 bits at 40 MHz

EM_JS(void, page_show, (const uint16_t *pixels, double send_ms), { badge.show(HEAPU16.subarray(pixels >> 1, (pixels >> 1) + 320 * 240), send_ms); })
EM_JS(void, page_leds, (const led_rgb_t *leds), { badge.leds(HEAPU8.subarray(leds, leds + 14 * 3)); })
EM_JS(int, page_buttons, (void), { return badge.held; })
EM_JS(int, page_pressed, (void), { return badge.take_pressed(); })
EM_JS(int, page_pressed_waiting, (void), { return badge.pressed; })
EM_JS(void, page_backlight, (int percent), { badge.backlight(percent); })
EM_JS(double, page_tilt, (int axis), { return badge.tilt()[axis]; })
EM_JS(int, page_air, (int what), { return badge.air(what); }) // -1000 = no answer
EM_JS(int, page_battery, (void), { return badge.battery(); })
EM_JS(int, page_charging, (void), { return badge.charging(); })
// Older pages kept only the last sector.
EM_JS(void, page_load, (uint32_t *words, int count), { const saved = badge.load().slice(0, count); HEAPU32.set(saved, (words >> 2) + count - saved.length); })
EM_JS(void, page_save, (const uint32_t *words, int count), { badge.save(Array.from(HEAPU32.subarray(words >> 2, (words >> 2) + count))); })
EM_JS(int, page_wants, (const char *name), { return badge.wants(UTF8ToString(name)); })

#define FLASH_WORDS (2 * FLASH_SLOTS * 4)
static uint32_t flash[FLASH_WORDS];

void badge_init(void) {
  memset(flash, 0xFF, sizeof flash);
  page_load(flash, FLASH_WORDS);
  lcd_init();
}

uint32_t badge_ms(void) { return emscripten_get_now(); }
uint8_t badge_buttons(void) { return page_buttons(); }
static uint8_t last_pressed; // so that a tap between two frames is seen too
uint8_t badge_held_at(uint32_t ms) { (void)ms; return page_buttons() | last_pressed; }

// Shows what lcd_flush() has sent. Returns the milliseconds the badge needs to send it.
static double show(void) {
  static uint32_t before;
  double send_ms = (pixels_sent - before) * SEND_MS;
  before = pixels_sent;
  page_show(&panel[0][0], send_ms);
  return send_ms;
}

// shortcut: only the LCD transfer takes as long as on the badge, not the CPU; time a game on the badge if it computes a lot.
uint8_t badge_frame(void) {
  static double next;
  double start = emscripten_get_now();
  lcd_flush();
  next = fmax(next + FRAME_MS, start + show());
  emscripten_sleep(fmax(0, round(next - emscripten_get_now())));
  return last_pressed = page_pressed();
}

uint8_t badge_idle(uint32_t delay) {
  double end = emscripten_get_now() + delay, left;
  show();
  while ((left = end - emscripten_get_now()) > 0 && !page_pressed_waiting()) emscripten_sleep(fmin(ceil(left), FRAME_MS));
  return page_pressed();
}

void badge_backlight(int percent) { page_backlight(percent); }
void badge_leds(led_rgb_t leds[LED_COUNT]) { page_leds(leds); }

const imu_view_t *badge_imu(void) {
  static imu_view_t v = {.id = IMU_ID, .pass = true};
  double right = page_tilt(0), down = page_tilt(1);
  v.acc[0] = lround(down * 1000);
  v.acc[1] = lround(-right * 1000);
  v.acc[2] = lround(-1000 * sqrt(fmax(0, 1 - right * right - down * down)));
  return &v;
}

bool badge_tilt(float *right, float *down) {
  *right = page_tilt(0);
  *down = page_tilt(1);
  return true;
}

bool badge_air(int *temperature, int *humidity) {
  int t = page_air(0);
  if (t == -1000) return false;
  *temperature = t;
  *humidity = page_air(1);
  return true;
}

bool badge_addon_text(const char text[6]) { (void)text; return false; } // no add-on
int badge_addon_scan(uint8_t found[], int max) { (void)found; (void)max; return 0; }

int badge_battery(bool *charge) {
  *charge = page_charging();
  return page_battery();
}

const uint32_t *badge_flash(void) { return flash; }

bool badge_flash_write(int slot, const uint32_t words[4]) {
  for (int i = 0; i < 4; i++)
    if (flash[slot * 4 + i] != UINT32_MAX) return false; // like the chip: one write per erase
  memcpy(&flash[slot * 4], words, 16);
  page_save(flash, FLASH_WORDS);
  return true;
}

bool badge_flash_erase(int sector) {
  memset(&flash[sector * FLASH_SLOTS * 4], 0xFF, FLASH_SLOTS * 16);
  page_save(flash, FLASH_WORDS);
  return true;
}

int main(void) {
  badge_init();
  for (int i = 0; i < GAME_COUNT; i++)
    if (page_wants(games[i].name)) games[i].run();
  return firmware_main();
}
