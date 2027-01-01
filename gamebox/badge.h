#pragma once
#include "led.h"
#include <stdbool.h>
#include <stdint.h>

// Button bits, left to right.
enum { BTN_MENU = 1, BTN_UP = 2, BTN_DOWN = 4, BTN_LEFT = 8, BTN_RIGHT = 16 };

#define IMU_ID 0x70

typedef struct {
  uint8_t id;      // raw WHO_AM_I reply
  uint8_t mode;    // SPI mode used, 0 or 3
  bool pass;
  int acc[3];      // mg
  int gyr[3];      // dps
} imu_view_t;

void badge_init(void);
uint32_t badge_ms(void);
uint8_t badge_buttons(void); // held right now
uint8_t badge_held_at(uint32_t ms); // held at that badge_ms(), up to 50 ms ago; releases come 5 ms late, which debounces them
uint8_t badge_frame(void);   // shows the frame, waits for the next one, returns newly pressed buttons
uint8_t badge_idle(uint32_t delay); // sleeps `delay` ms or until a button is pressed; returns newly pressed buttons
void badge_backlight(int percent);
void badge_leds(led_rgb_t leds[LED_COUNT]); // 0..6 = left side top to bottom, 7..13 = right side bottom to top
bool badge_tilt(float *right, float *down); // in g, towards the screen's right and bottom edges
bool badge_air(int *temperature, int *humidity); // in 0.1 C and 0.1 %; blocks for about 20 ms
bool badge_addon_text(const char text[6]); // on the six 14-segment digits of the add-on; false if it does not answer
int badge_addon_scan(uint8_t found[], int max); // I2C addresses that answer on the add-on port; blocks for about 12 ms
int badge_battery(bool *charging); // in mV, 0 if it cannot be read
const imu_view_t *badge_imu(void);
bool gravity_ok(const int acc[3]);

// The last two flash sectors, for data that survives power off: slots of four words, each written once between erases.
#define FLASH_SLOTS 512 // per sector; sector 1 follows sector 0
const uint32_t *badge_flash(void);
bool badge_flash_write(int slot, const uint32_t words[4]);
bool badge_flash_erase(int sector);
