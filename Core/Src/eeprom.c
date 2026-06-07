/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

#include "eeprom.h"

// 7bit i2c base address
#define EEPROM_BASE_ADDR 0x50

// Base address has 3 configurable bits
// Address is shifted to 8 bits, with the LSB as the R/W flag.
#define EEPROM_ADDR(addr) ((EEPROM_BASE_ADDR|((addr)&0x07))<<1)
#define EEPROM_PAGE_SIZE 8

// EEPROM is slow
#define EEPROM_TIMEOUT 40

HAL_StatusTypeDef eeprom_read(I2C_HandleTypeDef * hi2c, const uint8_t dev_addr, const uint16_t mem_addr, uint8_t * buf, const size_t buflen) {
	HAL_StatusTypeDef state = HAL_I2C_Mem_Read(hi2c, EEPROM_ADDR(dev_addr), mem_addr, 1, buf, buflen, EEPROM_TIMEOUT);
	if (state == HAL_ERROR && hi2c->ErrorCode == HAL_I2C_ERROR_TIMEOUT) {
		// recover if hardware read failed
		__HAL_I2C_DISABLE(hi2c);
		__HAL_I2C_ENABLE(hi2c);
	}
	return state;
}

HAL_StatusTypeDef eeprom_write(I2C_HandleTypeDef * hi2c, const uint8_t dev_addr, const uint16_t mem_addr, uint8_t * buf, const size_t buflen) {
	if (mem_addr+buflen > EEPROM_SIZE) {
		return HAL_ERROR;
	}
	uint16_t write_len=0;
	HAL_StatusTypeDef status=HAL_OK;
	for (uint16_t offset=0; offset<buflen; offset+=write_len) {
		write_len = buflen - offset;
		if (write_len > EEPROM_PAGE_SIZE) {
			write_len = EEPROM_PAGE_SIZE;
			// for big writes, ensure we are aligned on page size
			write_len -= (mem_addr + offset) % EEPROM_PAGE_SIZE;
		}
		status = HAL_I2C_IsDeviceReady(hi2c, EEPROM_ADDR(dev_addr), 100, EEPROM_TIMEOUT);

		if (status == HAL_OK) {
			status = HAL_I2C_Mem_Write(hi2c, EEPROM_ADDR(dev_addr), mem_addr+offset, 1, buf+offset, write_len, EEPROM_TIMEOUT);
		}
		if (status != HAL_OK) {
			break;
		}
	}
	if (status == HAL_ERROR && hi2c->ErrorCode == HAL_I2C_ERROR_TIMEOUT) {
		// recover if hardware write failed
		__HAL_I2C_DISABLE(hi2c);
		__HAL_I2C_ENABLE(hi2c);
	}
	return status;
}
