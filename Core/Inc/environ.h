/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#ifndef _INC_ENVIRON_H_
#define _INC_ENVIRON_H_

#include "i2c.h"

#define ENVIRON_I2C_HANDLE_PTR &hi2c2

HAL_StatusTypeDef GXHT30_Read_Data(float *temp, float *humid);

#endif //_INC_ENVIRON_H_