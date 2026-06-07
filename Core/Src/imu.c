/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#include "imu.h"
#include <string.h>

HAL_StatusTypeDef IMU_SetReg(uint8_t reg, uint8_t data) {
    uint8_t txData[2] = { reg & 0x7F, data }; // MSB 0 for Write
    return HAL_SPI_Transmit(IMU_SPI_HANDLE_PTR, txData, 2, 1000);
}

HAL_StatusTypeDef IMU_ReadReg(uint8_t reg, uint8_t *data, size_t data_len) {
    uint8_t buf[data_len+1];
    buf[0] = reg | 0x80; // MSB 1 for Read
    //use the same buffer to send a command and save data
    //the command part will be overwritten.
    HAL_StatusTypeDef status = HAL_SPI_TransmitReceive(IMU_SPI_HANDLE_PTR, buf, buf, data_len+1, 1000);
    if (status == HAL_OK) {
        memcpy(data, buf+1, data_len);
    };
    return status;
}

uint8_t IMU_GetStatus() {
    uint8_t rez;
    IMU_ReadReg(IMU_REG_STATUS_REG, &rez, 1);
    return rez;
}

void IMU_WaitForData(uint8_t mask) {
  uint8_t status;
  while ( 1 ) {
    status = IMU_GetStatus();
    if ((status & mask) == mask) {
        break;
    }
    IMU_SLEEP(10);
  }  
}


float_t IMU_GetTemperature() {
  int16_t raw_temp;

  IMU_WaitForData(IMU_BIT_TDA);

  // Read OUT_TEMP_L and OUT_TEMP_H (sequential read because IF_INC is set)
  IMU_ReadReg(IMU_REG_OUT_TEMP_L, (uint8_t *) &raw_temp, 2);
  
  // Sensitivity: 256 LSB/°C
  // Offset: 25°C
  return (float)raw_temp / 256.0f + 25.0f;
}

HAL_StatusTypeDef IMU_Init() {

    uint8_t whoAmI = 0;
    IMU_ReadReg(IMU_REG_WHO_AM_I, &whoAmI, 1);
    if (whoAmI != IMU_DFLT_WHO_AM_I) {
        return HAL_ERROR; // Device not found
    }

    // Block data update until it is read.
    // Automatic register address increase on multi byte write.
    IMU_SetReg(IMU_REG_CTRL3, IMU_BIT_BDU | IMU_BIT_IF_INC);
    
    // INT1 and INT2  interrupts on taps
    // IMU_SetReg(IMU_REG_TAP_CFG0, IMU_BIT_TAP_X_EN | IMU_BIT_TAP_Y_EN | IMU_BIT_TAP_Z_EN);
    IMU_SetReg(IMU_REG_TAP_CFG0, IMU_BIT_TAP_Z_EN);
    IMU_SetReg(IMU_REG_TAP_CFG1, IMU_BITS_TAP_PRIORITY_ZYX | IMU_VAL_TAP_THS(0)); // priority and X axis threshold
    IMU_SetReg(IMU_REG_TAP_CFG2, IMU_VAL_TAP_THS(0));   // Y axis threshold
    IMU_SetReg(IMU_REG_TAP_THS_6D, IMU_VAL_TAP_THS(4)); // Z axis threshold
    IMU_SetReg(IMU_REG_TAP_DUR, 0x7f);
    IMU_SetReg(IMU_REG_CTRL8, 0x02);
    IMU_SetReg(IMU_REG_WAKE_UP_THS, IMU_BIT_SINGLE_DOUBLE_TAP); //enable double tap
    IMU_SetReg(IMU_REG_FUNCTIONS_ENABLE, IMU_BIT_INTERRUPTS_ENABLE);
    IMU_SetReg(IMU_REG_MD1_CFG, IMU_BIT_INTX_SINGLE_TAP);
    IMU_SetReg(IMU_REG_MD2_CFG, IMU_BIT_INTX_DOUBLE_TAP);
    
    // Activate the sensors
    IMU_SetReg(IMU_REG_CTRL1, IMU_BITS_OP_MODE_XL_NORMAL | IMU_BITS_ODR_XL__480HZ);
    // IMU_SetReg(IMU_REG_CTRL2, IMU_BITS_OP_MODE_G_LOWPOW | IMU_BITS_ODR_G__480HZ);
    
    return HAL_OK;
}
