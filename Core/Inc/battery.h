/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

#ifndef INC_BATTERY_H_
#define INC_BATTERY_H_

// #include "stdint.h"
#include "adc.h"
#include "main.h"

#define GAUGE_VDIV_RATIO	0.766
#define GAUGE_COUNT			2

typedef struct {
	uint16_t vbat;
	uint16_t vref;
} vgauge_t;

// void print_power();
void get_gauge_value(ADC_HandleTypeDef * hadc, vgauge_t * gauge);
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc);

#endif /* INC_BATTERY_H_ */
