#pragma once
#include <stdint.h>
// Each one runs until the player leaves it with the MENU button.
void maze_run(void);
void selftest_run(void);
void leds_rainbow(int phase);
void leds_all(uint8_t r, uint8_t g, uint8_t b);
void button_hints(const char *const labels[5], uint16_t color); // drawn right above the five buttons
