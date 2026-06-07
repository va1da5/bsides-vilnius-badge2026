/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#ifndef INC_EEPROM_H_
#define INC_EEPROM_H_

#include "stdint.h"
#include "stm32h5xx_hal.h"

#define EEPROM_SIZE 256

HAL_StatusTypeDef eeprom_read (I2C_HandleTypeDef * hi2c, const uint8_t dev_addr, const uint16_t mem_addr, uint8_t * buf, const size_t buflen);
HAL_StatusTypeDef eeprom_write(I2C_HandleTypeDef * hi2c, const uint8_t dev_addr, const uint16_t mem_addr, uint8_t * buf, const size_t buflen);

#endif /* INC_EEPROM_H_ */
