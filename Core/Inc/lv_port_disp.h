/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

#ifndef LV_PORT_DISP_H
#define LV_PORT_DISP_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

// the screen is vertial an rotated 90 degrees
#define DISPLAY_HORIZONTAL_RESOLUTION    240
#define DISPLAY_VERTICAL_RESOLUTION      320

// SPI transmission size is limited by uint16_t
#define LCD_COLOR_SEND_MAX 65534

#define SPI_TIMEOUT 1000
#define LCD_SPI_HANDLE_PTR  &hspi3

/*
 *  CS Pin is controled using hardware NSS
 */



// Initialize low level display driver
void lv_port_disp_init(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif /*LV_PORT_DISP_H*/