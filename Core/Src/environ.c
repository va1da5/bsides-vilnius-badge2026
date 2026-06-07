/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#include "environ.h"
#include "tx_api.h"

// GXHT30 I2C 7-bit Address (Left shifted for i2c read/write bit)
#define GXHT30_ADDR (0x44 << 1)
#define I2C_TIMEOUT 1000

// The sensor returns data in MSB order.
typedef struct __attribute__((packed, scalar_storage_order("big-endian"))) {
  uint16_t raw_temp;
  uint8_t crc_temp;
  uint16_t raw_humid;
  uint8_t crc_humid;
} gxht30_t;

/**
 * @brief Reads Temperature and Humidity from GXHT30
 * @param temp Pointer to float for temperature result
 * @param humi Pointer to float for humidity result
 * @retval HAL Status
 */
HAL_StatusTypeDef GXHT30_Read_Data(float *temp, float *humid) {
  // Send a measurement command:
  // High repeatability, clock stretching disabled
  uint8_t cmd[2] =  { 0x24, 0x00 };
  if (HAL_I2C_Master_Transmit(ENVIRON_I2C_HANDLE_PTR, GXHT30_ADDR, cmd, sizeof(cmd), I2C_TIMEOUT) != HAL_OK) {
    return HAL_ERROR;
  }
   
  // Wait for measurement to complete before reading
  // (at least 15ms for high repeatability)
  tx_thread_sleep(2);

  gxht30_t data;
  if (HAL_I2C_Master_Receive(ENVIRON_I2C_HANDLE_PTR, GXHT30_ADDR, (uint8_t *) &data, sizeof(data), I2C_TIMEOUT) != HAL_OK) {
      return HAL_ERROR;
  }

  *temp = -45.0f + 175.0f * ((float)data.raw_temp / 65535.0f);
  *humid = 100.0f * ((float)data.raw_humid / 65535.0f);

  return HAL_OK;
}