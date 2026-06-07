/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#ifndef INC_IMU_H_
#define INC_IMU_H_

#include "spi.h"

#define IMU_USE_THREADX 1
#define IMU_SPI_HANDLE_PTR &hspi2

// HAL_StatusTypeDef IMU_ReadReg(uint8_t reg, uint8_t *data, size_t data_len);
// HAL_StatusTypeDef IMU_SetReg(uint8_t reg, uint8_t data);
HAL_StatusTypeDef IMU_Init();
// uint8_t IMU_GetStatus();
// void IMU_WaitForData(uint8_t mask);
float_t IMU_GetTemperature();

#if defined(IMU_USE_THREADX) && IMU_USE_THREADX == 1
    #include "tx_api.h"
    #define IMU_SLEEP(value)    tx_thread_sleep(value*TX_TIMER_TICKS_PER_SECOND/1000)
#else
    #define IMU_SLEEP(value)    HAL_Delay(value)
#endif

#define IMU_REG_FUNC_CFG_ACCESS             0x01
#define IMU_BIT_EMB_FUNC_REG_ACCESS         0b10000000  // Enables access to the embedded functions configuration registers. Default: 0.
#define IMU_BIT_SHUB_REG_ACCESS             0b01000000  // Enables access to the sensor hub (I²C master) configuration registers. Default: 0.
#define IMU_BIT_WR_CTRL_EN                  0b00001000  // Enables the control of the CTRL registers to FSM. Default: 0
#define IMU_BIT_SW_POR                      0b00000100  // Global reset of the device. Default: 0.
#define IMU_BIT_SPI2_RESET                  0b00000010  // Resets the control registers of SPI2 from the primary interface. This bit
                                                        // must be set to 1 and then back to 0 (this bit is not automatically cleared). Default: 0
#define IMU_BIT_OIS_CTRL_FROM_UI            0b00000001  // Enables the full control of OIS configurations from the primary interface. Default: 0

#define IMU_REG_PIN_CTRL                    0x02
#define IMU_REG_IF_CFG                      0x03
#define IMU_BIT_SDA_PU_EN                   0b10000000  // Enables pull-up on SDA pin (14).
#define IMU_BIT_SHUB_PU_EN                  0b01000000  // Enables master I2C pull-up.
#define IMU_BIT_ASF_CTRL                    0b00100000  // Enables antispike filters on SCL and SDA.
#define IMU_BIT_H_LACTIVE                   0b00010000  // Interrupt activation level 0: high, 1: low.
#define IMU_BIT_PP_OD                       0b00001000  // Push-pull(0) / open-drain (1) selection on INT1 and INT2 pins.
#define IMU_BIT_SIM                         0b00000100  // SPI serial interface mode selection: 4-wire (0) / 3-wire (1).
#define IMU_BIT_I2C_I3C_DISABLE             0b00000001  // Disables I2C and MIPI I3C interfaces.



#define IMU_REG_ODR_TRIG_CFG                0x06
#define IMU_REG_FIFO_CTRL1                  0x07
#define IMU_REG_FIFO_CTRL2                  0x08
#define IMU_REG_FIFO_CTRL3                  0x09
#define IMU_REG_FIFO_CTRL4                  0x0A
#define IMU_REG_COUNTER_BDR_REG1            0x0B
#define IMU_REG_COUNTER_BDR_REG2            0x0C
#define IMU_REG_INT1_CTRL                   0x0D
#define IMU_REG_INT2_CTRL                   0x0E
#define IMU_REG_WHO_AM_I                    0x0F

#define IMU_REG_CTRL1                       0x10
#define IMU_BITS_OP_MODE_XL_HIGH_PERF       0b00000000  // high-performance mode (DEFAULT)
#define IMU_BITS_OP_MODE_XL_HIGH_ACC_ODR    0b00010000  // high-accuracy ODR mode
#define IMU_BITS_OP_MODE_XL_ODR_TRIG        0b00110000  // ODR-triggered mode
#define IMU_BITS_OP_MODE_XL_LOWPOW_MEAN2    0b01000000  // low-power mode 1 (2 mean)
#define IMU_BITS_OP_MODE_XL_LOWPOW_MEAN4    0b01010000  // low-power mode 2 (4 mean)
#define IMU_BITS_OP_MODE_XL_LOWPOW_MEAN8    0b01100000  // low-power mode 3 (8 mean)
#define IMU_BITS_OP_MODE_XL_NORMAL          0b01110000  // Normal mode
#define IMU_BITS_ODR_XL_POWER_DOWN          0b00000000  // Power-down (DEFAULT)
#define IMU_BITS_ODR_XL____1_875HZ          0b00000001  // 1.875  Hz (low-power mode)
#define IMU_BITS_ODR_XL____7_5HZ            0b00000010  //   7.5  Hz (high-performance, normal mode)
#define IMU_BITS_ODR_XL___15HZ              0b00000011  //    15  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_XL___30HZ              0b00000100  //    30  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_XL___60HZ              0b00000101  //    60  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_XL__120HZ              0b00000110  //   120  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_XL__240HZ              0b00000111  //   240  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_XL__480HZ              0b00001000  //   480  Hz (high-performance, normal mode)
#define IMU_BITS_ODR_XL__960HZ              0b00001001  //   960  Hz (high-performance, normal mode)
#define IMU_BITS_ODR_XL_1920HZ              0b00001010  //  1.92 kHz (high-performance, normal mode)
#define IMU_BITS_ODR_XL_3840HZ              0b00001011  //  3.84 kHz (high-performance mode)
#define IMU_BITS_ODR_XL_7680HZ              0b00001100  //  7.68 kHz (high-performance mode)

#define IMU_REG_CTRL2                       0x11
#define IMU_BITS_OP_MODE_G_HIGH_PERF        0b00000000  // high-performance mode (DEFAULT)
#define IMU_BITS_OP_MODE_G_HIGH_ACC_ODR     0b00010000  // high-accuracy ODR mode
#define IMU_BITS_OP_MODE_G_ODR_TRIG         0b00110000  // ODR-triggered mode
#define IMU_BITS_OP_MODE_G_SLPEEP           0b01000000  // sleep mode
#define IMU_BITS_OP_MODE_G_LOWPOW           0b01010000  // low-power mode
#define IMU_BITS_ODR_G_POWER_DOWN           0b00000000  // Power-down (DEFAULT)
#define IMU_BITS_ODR_G____7_5HZ             0b00000010  //   7.5  Hz (high-performance, normal mode)
#define IMU_BITS_ODR_G___15HZ               0b00000011  //    15  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_G___30HZ               0b00000100  //    30  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_G___60HZ               0b00000101  //    60  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_G__120HZ               0b00000110  //   120  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_G__240HZ               0b00000111  //   240  Hz (low-power, high-performance, normal mode)
#define IMU_BITS_ODR_G__480HZ               0b00001000  //   480  Hz (high-performance, normal mode)
#define IMU_BITS_ODR_G__960HZ               0b00001001  //   960  Hz (high-performance, normal mode)
#define IMU_BITS_ODR_G_1920HZ               0b00001010  //  1.92 kHz (high-performance, normal mode)
#define IMU_BITS_ODR_G_3840HZ               0b00001011  //  3.84 kHz (high-performance mode)
#define IMU_BITS_ODR_G_7680HZ               0b00001100  //  7.68 kHz (high-performance mode)


#define IMU_REG_CTRL3                       0x12
#define IMU_BIT_BOOT                        0b10000000  // Reboots memory content. This bit is automatically cleared. Default: 0.
#define IMU_BIT_BDU                         0b01000000  // Block data update. Output registers are not updated until LSB and MSB have been read. Default: 1.
#define IMU_BIT_IF_INC                      0b00000100  // Register address automatically incremented during a multiple byte access with a serial interface. Default 1.
#define IMU_BIT_SW_RESET                    0b00000001  // Software reset, resets all control registers to their default value. This bit is automatically cleared. Default: 0. 


#define IMU_REG_CTRL4                       0x13
#define IMU_REG_CTRL5                       0x14
#define IMU_REG_CTRL6                       0x15
#define IMU_REG_CTRL7                       0x16
#define IMU_REG_CTRL8                       0x17
#define IMU_REG_CTRL9                       0x18
#define IMU_REG_CTRL10                      0x19
#define IMU_REG_CTRL_STATUS                 0x1A
#define IMU_REG_FIFO_STATUS1                0x1B
#define IMU_REG_FIFO_STATUS2                0x1C
#define IMU_REG_ALL_INT_SRC                 0x1D

#define IMU_REG_STATUS_REG                  0x1E
#define IMU_BIT_TIMESTAMP_ENDCOUNT          0b10000000  // Alerts timestamp overflow within 5.6 ms. Default: 0
#define IMU_BIT_OIS_DRDY                    0b00100000  // Accelerometer OIS or gyroscope OIS new output data available. Default: 0
#define IMU_BIT_GDA_EIS                     0b00010000  // Enhanced EIS gyroscope new data available. Default: 0
#define IMU_BIT_TDA                         0b00000100  // Temperature new data available. Default: 0
#define IMU_BIT_GDA                         0b00000010  // Gyroscope new data available. Default: 0
#define IMU_BIT_XLDA                        0b00000001  // Accelerometer new data available. Default: 0

#define IMU_REG_OUT_TEMP_L                  0x20
#define IMU_REG_OUT_TEMP_H                  0x21
#define IMU_REG_OUTX_L_G                    0x22
#define IMU_REG_OUTX_H_G                    0x23
#define IMU_REG_OUTY_L_G                    0x24
#define IMU_REG_OUTY_H_G                    0x25
#define IMU_REG_OUTZ_L_G                    0x26
#define IMU_REG_OUTZ_H_G                    0x27
#define IMU_REG_OUTX_L_A                    0x28
#define IMU_REG_OUTX_H_A                    0x29
#define IMU_REG_OUTY_L_A                    0x2A
#define IMU_REG_OUTY_H_A                    0x2B
#define IMU_REG_OUTZ_L_A                    0x2C
#define IMU_REG_OUTZ_H_A                    0x2D
#define IMU_REG_UI_OUTX_L_G_OIS_EIS         0x2E
#define IMU_REG_UI_OUTX_H_G_OIS_EIS         0x2F
#define IMU_REG_UI_OUTY_L_G_OIS_EIS         0x30
#define IMU_REG_UI_OUTY_H_G_OIS_EIS         0x31
#define IMU_REG_UI_OUTZ_L_G_OIS_EIS         0x32
#define IMU_REG_UI_OUTZ_H_G_OIS_EIS         0x33
#define IMU_REG_UI_OUTX_L_A_OIS_DUAL_C      0x34
#define IMU_REG_UI_OUTX_H_A_OIS_DUAL_C      0x35
#define IMU_REG_UI_OUTY_L_A_OIS_DUAL_C      0x36
#define IMU_REG_UI_OUTY_H_A_OIS_DUAL_C      0x37
#define IMU_REG_UI_OUTZ_L_A_OIS_DUAL_C      0x38
#define IMU_REG_UI_OUTZ_H_A_OIS_DUAL_C      0x39
#define IMU_REG_TIMESTAMPO                  0x40
#define IMU_REG_TIMESTAMP1                  0x41
#define IMU_REG_TIMESTAMP2                  0x42
#define IMU_REG_TIMESTAMP3                  0x43
#define IMU_REG_UI_STATUS_REG_OIS           0x44
#define IMU_REG_WAKE_UP_SRC                 0x45
#define IMU_REG_TAP_SRC                     0x46
#define IMU_REG_D6D_SRC                     0x47
#define IMU_REG_STATUS_MASTER_MAINPAGE      0x48
#define IMU_REG_EMB_FUNC_STATUS_MAINPAGE    0x49
#define IMU_REG_FSM_STATUS_MAINPAGE         0x4A
#define IMU_REG_INTERNAL_FREQ_FINE          0x4F

#define IMU_REG_FUNCTIONS_ENABLE            0x50
#define IMU_BIT_INTERRUPTS_ENABLE           0b10000000
#define IMU_BIT_TIMESTAMP_EN                0b01000000
#define IMU_BIT_DIS_RST_LIR_ALL_INT         0b00001000
#define IMU_VAL_INACT_EN(val)               (val & 0x03)

#define IMU_REG_DEN                         0x51
#define IMU_REG_INACTIVITY_DUR              0x54
#define IMU_REG_INACTIVITY_THS              0x55

#define IMU_REG_TAP_CFG0                    0x56
#define IMU_BIT_LOW_PASS_ON_6D              0b01000000  // LPF2 filter on 6D function selection. Default 0.
#define IMU_BIT_HW_FUNC_MASK_XL_SETTL       0b00100000  // Enables masking the execution trigger of the basic
                                                        // interrupt functions when accelerometer data are settling. Default 0.
#define IMU_BIT_SLOPE_FDS                   0b00010000  // HPF or slope filter selection on wake-up and activity/inactivity functions. Default 0.
#define IMU_BIT_TAP_X_EN                    0b00001000  // Enable X direction tap recognition. Default: 0.
#define IMU_BIT_TAP_Y_EN                    0b00000100  // Enable X direction tap recognition. Default: 0.
#define IMU_BIT_TAP_Z_EN                    0b00000010  // Enable X direction tap recognition. Default: 0.
#define IMU_BIT_LIR                         0b00000001  // Latched interrupt. Default 0.


#define IMU_REG_TAP_CFG1                    0x57
#define IMU_REG_TAP_CFG2                    0x58
#define IMU_BITS_TAP_PRIORITY_XYZ           0b00000000
#define IMU_BITS_TAP_PRIORITY_YXZ           0b00100000
#define IMU_BITS_TAP_PRIORITY_XZY           0b01000000
#define IMU_BITS_TAP_PRIORITY_ZYX           0b01100000          
#define IMU_BITS_TAP_PRIORITY_YZX           0b10100000
#define IMU_BITS_TAP_PRIORITY_ZXY           0b11000000
// #define IMU_BITS_TAP_PRIORITY_XYZ           0b10000000
// #define IMU_BITS_TAP_PRIORITY_ZYX           0b11100000
#define IMU_VAL_TAP_THS(val)              ( val & 0x1f ) // Valid for TAP_CFG1, TAP_CFG2, AND TAP_THS_6D

#define IMU_REG_TAP_THS_6D                  0x59
#define IMU_BIT_D4D_EN                      0b10000000
#define IMU_BITS_SIXD_THS_80DEG             0b00000000  // Default threshold for 4D/6D function.
#define IMU_BITS_SIXD_THS_70DEG             0b01000000
#define IMU_BITS_SIXD_THS_60DEG             0b10000000
#define IMU_BITS_SIXD_THS_50DEG             0b11000000


#define IMU_REG_TAP_DUR                     0x5A

#define IMU_REG_WAKE_UP_THS                 0x5B
#define IMU_BIT_SINGLE_DOUBLE_TAP           0b10000000

#define IMU_REG_WAKE_UP_DUR                 0x5C
#define IMU_REG_FREE_FALL                   0x5D

#define IMU_REG_MD1_CFG                     0x5E
#define IMU_REG_MD2_CFG                     0x5F
#define IMU_BIT_INTX_SLEEP_CHANGE           0b10000000 // Activity/inactivity recognition event. Default: 0
#define IMU_BIT_INTX_SINGLE_TAP             0b01000000 // Single-tap recognition event. Default: 0
#define IMU_BIT_INTX_WU                     0b00100000 // Wake-up event. Default: 0
#define IMU_BIT_INTX_FF                     0b00010000 // Free-fall event. Default: 0
#define IMU_BIT_INTX_DOUBLE_TAP             0b00001000 // Double tap. Default: 0
#define IMU_BIT_INTX_6D                     0b00000100 // 6D event. Default: 0
#define IMU_BIT_INTX_EMB_FUNC               0b00000010 // Embedded function event. Default: 0
#define IMU_BIT_INT1_SHUB                   0b00000001 // Sensor hub communication concluded event on INT1. Default: 0
#define IMU_BIT_INT2_TIMESTAMP              0b00000001 // Alert for timestamp overflow within 5.6ms on INT2. Default: 0



#define IMU_REG_HAODR_CFG                   0x62
#define IMU_REG_EMB_FUNC_CFG                0x63
#define IMU_REG_UI_HANDSHAKE_CTRL           0x64
#define IMU_REG_UI_SPI2_SHARED_0            0x65
#define IMU_REG_UI_SPI2_SHARED_1            0x66
#define IMU_REG_UI_SPI2_SHARED_2            0x67
#define IMU_REG_UI_SPI2_SHARED_3            0x68
#define IMU_REG_UI_SPI2_SHARED_4            0x69
#define IMU_REG_UI_SPI2_SHARED_5            0x6A
#define IMU_REG_CTRL_EIS                    0x6B
#define IMU_REG_UI_INT_OIS                  0x6F
#define IMU_REG_UI_CTRL1_OIS                0x70
#define IMU_REG_UI_CTRL2_OIS                0x71
#define IMU_REG_UI_CTRL2_OIS                0x71
#define IMU_REG_UI_CTRL3_OIS                0x72
#define IMU_REG_X_OFS_USR                   0x73
#define IMU_REG_Y_OFS_USR                   0x74
#define IMU_REG_Z_OFS_USR                   0x75
#define IMU_REG_FIFO_DATA_OUT_TAG           0x78
#define IMU_REG_FIFO_DATA_OUT_X_L           0x79
#define IMU_REG_FIFO_DATA_OUT_X_H           0x7A
#define IMU_REG_FIFO_DATA_OUT_Y_L           0x7B
#define IMU_REG_FIFO_DATA_OUT_Y_H           0x7C
#define IMU_REG_FIFO_DATA_OUT_Z_L           0x7D
#define IMU_REG_FIFO_DATA_OUT_Z_H           0x7E

// SPI2 registers
#define IMU_REG_SPI2_WHO_AM_I               0x0F
#define IMU_REG_SPI2_STATUS_REG_OIS         0x1E
#define IMU_REG_SPI2_OUT_TEMP_L             0x20
#define IMU_REG_SPI2_OUT_TEMP_H             0x21
#define IMU_REG_SPI2_OUTX_L_G_OIS           0x22
#define IMU_REG_SPI2_OUTX_H_G_OIS           0x23
#define IMU_REG_SPI2_OUTY_L_G_OIS           0x24
#define IMU_REG_SPI2_OUTY_H_G_OIS           0x25
#define IMU_REG_SPI2_OUTZ_L_G_OIS           0x26
#define IMU_REG_SPI2_OUTZ_H_G_OIS           0x27
#define IMU_REG_SPI2_OUTX_L_A_OIS           0x28
#define IMU_REG_SPI2_OUTX_H_A_OIS           0x29
#define IMU_REG_SPI2_OUTY_L_A_OIS           0x2A
#define IMU_REG_SPI2_OUTY_H_A_OIS           0x2B
#define IMU_REG_SPI2_OUTZ_L_A_OIS           0x2C
#define IMU_REG_SPI2_OUTZ_H_A_OIS           0x2D
#define IMU_REG_SPI2_HANDSHAKE_CTRL         0x6E
#define IMU_REG_SPI2_INT_OIS                0x6F
#define IMU_REG_SPI2_CTRL1_OIS              0x70
#define IMU_REG_SPI2_CTRL2_OIS              0x71
#define IMU_REG_SPI2_CTRL3_OIS              0x72

// Embedded functions registers
#define IMU_REG_PAGE_SEL                    0x02
#define IMU_REG_EMB_FUNC_EN_A               0x04
#define IMU_REG_EMB_FUNC_EN_B               0x05
#define IMU_REG_EMB_FUNC_EXEC_STATUS        0x07
#define IMU_REG_PAGE_ADDRESS                0x08
#define IMU_REG_PAGE_VALUE                  0x09
#define IMU_REG_EMB_FUNC_INT1               0x0A
#define IMU_REG_FSM_INT1                    0x0B
#define IMU_REG_EMB_FUNC_INT2               0x0E
#define IMU_REG_FSM_INT2                    0x0F
#define IMU_REG_EMB_FUNC_STATUS             0x12
#define IMU_REG_FSM_STATUS                  0x13
#define IMU_REG_PAGE_RW                     0x17
#define IMU_REG_EMB_FUNC_FIFO_EN_A          0x44
#define IMU_REG_FSM_ENABLE                  0x46
#define IMU_REG_FSM_LONG_COUNTER_L          0x48
#define IMU_REG_FSM_LONG_COUNTER_H          0x49
#define IMU_REG_INT_ACK_MASK                0x4B
#define IMU_REG_FSM_OUTS1                   0x4C
#define IMU_REG_FSM_OUTS2                   0x4D
#define IMU_REG_FSM_OUTS3                   0x4E
#define IMU_REG_FSM_OUTS4                   0x4F
#define IMU_REG_FSM_OUTS5                   0x50
#define IMU_REG_FSM_OUTS6                   0x51
#define IMU_REG_FSM_OUTS7                   0x52
#define IMU_REG_FSM_OUTS8                   0x53
#define IMU_REG_SFLP_ODR                    0x5E
#define IMU_REG_FSM_ODR                     0x5F
#define IMU_REG_STEP_COUNTER_L              0x62
#define IMU_REG_STEP_COUNTER_H              0x63
#define IMU_REG_EMB_FUNC_SRC                0x64
#define IMU_REG_EMB_FUNC_INIT_A             0x66
#define IMU_REG_EMB_FUNC_INIT_B             0x67

// Embedded advanced feature registers - page 0
#define IMU_REG_SFLP_GAME_GBIASX_L          0x6E
#define IMU_REG_SFLP_GAME_GBIASX_H          0x6F
#define IMU_REG_SFLP_GAME_GBIASY_L          0x70
#define IMU_REG_SFLP_GAME_GBIASY_H          0x71
#define IMU_REG_SFLP_GAME_GBIASZ_L          0x72
#define IMU_REG_SFLP_GAME_GBIASZ_H          0x73
#define IMU_REG_FSM_EXT_SENSITIVITY_L       0xBA
#define IMU_REG_FSM_EXT_SENSITIVITY_H       0xBB
#define IMU_REG_FSM_EXT_OFFX_L              0xC0
#define IMU_REG_FSM_EXT_OFFX_H              0xC1
#define IMU_REG_FSM_EXT_OFFY_L              0xC2
#define IMU_REG_FSM_EXT_OFFY_H              0xC3
#define IMU_REG_FSM_EXT_OFFZ_L              0xC4
#define IMU_REG_FSM_EXT_OFFZ_H              0xC5
#define IMU_REG_FSM_EXT_MATRIX_XX_L         0xC6
#define IMU_REG_FSM_EXT_MATRIX_XX_H         0xC7
#define IMU_REG_FSM_EXT_MATRIX_XY_L         0xC8
#define IMU_REG_FSM_EXT_MATRIX_XY_H         0xC9
#define IMU_REG_FSM_EXT_MATRIX_XZ_L         0xCA
#define IMU_REG_FSM_EXT_MATRIX_XZ_H         0xCB
#define IMU_REG_FSM_EXT_MATRIX_YY_L         0xCC
#define IMU_REG_FSM_EXT_MATRIX_YY_H         0xCD
#define IMU_REG_FSM_EXT_MATRIX_YZ_L         0xCE
#define IMU_REG_FSM_EXT_MATRIX_YZ_H         0xCF
#define IMU_REG_FSM_EXT_MATRIX_ZZ_L         0xD0
#define IMU_REG_FSM_EXT_MATRIX_ZZ_H         0xD1
#define IMU_REG_EXT_CFG_A                   0xD4
#define IMU_REG_EXT_CFG_B                   0xD5

// Embedded advanced feature registers - page 1
// PAGE_SEL[3:0]=0b0001 for PAGE_SEL register
#define IMU_REG_FSM_LC_TIMEOUT_L            0x7A
#define IMU_REG_FSM_LC_TIMEOUT_H            0x7B
#define IMU_REG_FSM_PROGRAMS                0x7C
#define IMU_REG_FSM_START_ADD_L             0x7E
#define IMU_REG_FSM_START_ADD_H             0x7F
#define IMU_REG_PEDO_CMD_REG                0x83
#define IMU_REG_PEDO_DEB_STEPS_CONF         0x84
#define IMU_REG_PEDO_SC_DELTAT_L            0xD0
#define IMU_REG_PEDO_SC_DELTAT_H            0xD1

// Embedded advanced feature registers - page 2
// IMU_REG_FUNC_CFG_ACCESS |= IMU_BIT_SHUB_REG_ACCESS
// PAGE_SEL[3:0]=0b0010 for PAGE_SEL register
#define IMU_REG_EXT_FORMAT                  0x00
#define IMU_REG_EXT_3BYTE_SENSITIVITY_L     0x02
#define IMU_REG_EXT_3BYTE_SENSITIVITY_H     0x03
#define IMU_REG_EXT_3BYTE_OFFSET_XL         0x06
#define IMU_REG_EXT_3BYTE_OFFSET_L          0x07
#define IMU_REG_EXT_3BYTE_OFFSET_H          0x08

// Sensor hub registers
// IMU_REG_FUNC_CFG_ACCESS |= IMU_BIT_SHUB_REG_ACCESS
#define IMU_REG_SENSOR_HUB_1                0x02
#define IMU_REG_SENSOR_HUB_2                0x03
#define IMU_REG_SENSOR_HUB_3                0x04
#define IMU_REG_SENSOR_HUB_4                0x05
#define IMU_REG_SENSOR_HUB_5                0x06
#define IMU_REG_SENSOR_HUB_6                0x07
#define IMU_REG_SENSOR_HUB_7                0x08
#define IMU_REG_SENSOR_HUB_8                0x09
#define IMU_REG_SENSOR_HUB_9                0x0A
#define IMU_REG_SENSOR_HUB_10               0x0B
#define IMU_REG_SENSOR_HUB_11               0x0C
#define IMU_REG_SENSOR_HUB_12               0x0D
#define IMU_REG_SENSOR_HUB_13               0x0E
#define IMU_REG_SENSOR_HUB_14               0x0F
#define IMU_REG_SENSOR_HUB_15               0x10
#define IMU_REG_SENSOR_HUB_16               0x11
#define IMU_REG_SENSOR_HUB_17               0x12
#define IMU_REG_SENSOR_HUB_18               0x13
#define IMU_REG_MASTER_CONFIG               0x14
#define IMU_REG_SLV0_ADD                    0x15
#define IMU_REG_SLV0_SUBADD                 0x16
#define IMU_REG_SLV0_CONFIG                 0x17
#define IMU_REG_SLV1_ADD                    0x18
#define IMU_REG_SLV1_SUBADD                 0x19
#define IMU_REG_SLV1_CONFIG                 0x1A
#define IMU_REG_SLV2_ADD                    0x1B
#define IMU_REG_SLV2_SUBADD                 0x1C
#define IMU_REG_SLV2_CONFIG                 0x1D
#define IMU_REG_SLV3_ADD                    0x1E
#define IMU_REG_SLV3_SUBADD                 0x1F
#define IMU_REG_SLV3_CONFIG                 0x20
#define IMU_REG_DATAWRITE_SLV0              0x21
#define IMU_REG_STATUS_MASTER               0x22


#define IMU_DFLT_PAGE_SEL                   0b00000001
#define IMU_DFLT_WHO_AM_I                   0b01110000

/// Page selection value (4 bit)
#define IMU_VAL_PAGE_SEL(val)               ( IMU_DFLT_PAGE_SEL | (val & 0x0f)<<4 )

#endif /* INC_IMU_H_ */