/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

#include "led.h"
#include "spi.h"

// SPI sometimes has a spike before CLK.
// Zeroed padding is used as a reset signal.
#define LED_BUF_LEN (LED_COUNT*3+LED_SIGNAL_PAD)
#define TOTAL_BUF_LEN (4*LED_BUF_LEN)

/* Expand byte into protocol bits*/
uint32_t byte_to_ws2812(uint8_t data) {
  uint32_t bits = 0;
  for (uint8_t i=0; i < 8; i++) {
    bits<<=4;
    bits |= (data & (0x80>>i)) == 0 ? 8 : 14;
  }
    return __builtin_bswap32(bits);
}

void show_led(led_rgb_t * colors) {
    // keep reference
    static uint32_t led_buf[LED_BUF_LEN];
    // memset(led_buf, 0x00, TOTAL_BUF_LEN);
    // The LEDs expect green first, then red, then blue.
    for (uint8_t i = 0; i<LED_COUNT; i++) {
        led_buf[LED_SIGNAL_PAD+i*3] = byte_to_ws2812(colors[i].g);
        led_buf[LED_SIGNAL_PAD+1+i*3] = byte_to_ws2812(colors[i].r);
        led_buf[LED_SIGNAL_PAD+2+i*3] = byte_to_ws2812(colors[i].b);
    }
    HAL_SPI_Transmit_DMA(&hspi1, (uint8_t *) led_buf, TOTAL_BUF_LEN);
}