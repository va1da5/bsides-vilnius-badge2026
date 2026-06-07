/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#ifndef INC_SEGMENT_H_
#define INC_SEGMENT_H_

#include "i2c.h"

#define SEGM_I2C_HANDLE_PTR &hi2c3
#define SEGM_COUNT 6

extern const uint16_t segm_font[];
#define SEGM_FONT(val) ( segm_font[ ((val)&0x7F)-32] );

HAL_StatusTypeDef segment_show(uint16_t * digits, size_t count);
HAL_StatusTypeDef segment_init();

#endif /* INC_SEGMENT_H_ */