// Hardware check: LCD, LEDs, buttons, IMU.
#include "games.h"
#include "ui.h"
#include <stdio.h>

#define LED_LEVEL 24

// Steps every 250 ms: 4 steps each of red, green, blue, then one LED at a time.
static void leds_step(int step) {
  static const char *const names[] = {"all RED", "all GREEN", "all BLUE"};
  led_rgb_t leds[LED_COUNT] = {0};
  char s[16];
  step %= 12 + LED_COUNT;
  if (step < 12) {
    for (int i = 0; i < LED_COUNT; i++) (&leds[i].r)[step / 4] = LED_LEVEL;
    snprintf(s, sizeof s, "%s", names[step / 4]);
  } else {
    int i = step - 12;
    leds[i] = (led_rgb_t){LED_LEVEL, LED_LEVEL, LED_LEVEL};
    snprintf(s, sizeof s, "only #%d", i + 1);
  }
  badge_leds(leds);
  ui_leds(s);
}

// Shows a new text every second: letters, the order of the digits, then nearly all segments.
static void addon_step(int step) {
  static const char *const texts[] = {"BSIDES", "123456", "******", "888888"};
  uint8_t found[5]; // more do not fit on the line
  bool ok = badge_addon_text(texts[step % 4]);
  ui_addon(ok ? texts[step % 4] : NULL, found, badge_addon_scan(found, sizeof found));
}

void selftest_run(void) {
  uint8_t seen = 0;
  int menu_frames = 0;
  ui_init();
  for (int frame = 0; menu_frames < 50; frame++) { // MENU held for a second
    seen |= badge_frame();
    uint8_t down = badge_buttons();
    menu_frames = down & BTN_MENU ? menu_frames + 1 : 0;
    ui_buttons(down, seen);
    if (frame % 12 == 0) leds_step(frame / 12);
    if (frame % 50 == 0) addon_step(frame / 50);
    if (frame % 10 == 0) ui_imu(badge_imu());
  }
}
