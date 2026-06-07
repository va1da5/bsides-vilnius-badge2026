/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#ifndef _INC_LED_H_
#define _INC_LED_H_

#include<stdint.h>

#define LED_COUNT 14
#define LED_SIGNAL_PAD 9

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} led_rgb_t;

void show_led(led_rgb_t *colors);

#endif // _INC_LED_H_