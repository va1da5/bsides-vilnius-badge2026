#pragma once
#include "badge.h"

void ui_init(void);
void ui_leds(const char *what);
void ui_imu(const imu_view_t *v);
void ui_addon(const char *text, const uint8_t found[], int count); // text shown on it or NULL, I2C addresses that answer
void ui_buttons(uint8_t down, uint8_t seen); // bit 0 = MENU (left) ... bit 4 = RIGHT
