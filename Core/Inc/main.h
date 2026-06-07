/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32h5xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "tx_api.h"
/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */
typedef struct {
  int8_t last;
  uint8_t state;
} buttons_t;
extern buttons_t btn;
extern TX_SEMAPHORE btn_semaphore;
/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define LCD_DC_Pin GPIO_PIN_0
#define LCD_DC_GPIO_Port GPIOC
#define IMU_SPI_MOSI_Pin GPIO_PIN_1
#define IMU_SPI_MOSI_GPIO_Port GPIOC
#define IMU_SPI_MISO_Pin GPIO_PIN_2
#define IMU_SPI_MISO_GPIO_Port GPIOC
#define IMU_INT1_Pin GPIO_PIN_0
#define IMU_INT1_GPIO_Port GPIOA
#define IMU_INT1_EXTI_IRQn EXTI0_IRQn
#define IMU_INT2_Pin GPIO_PIN_2
#define IMU_INT2_GPIO_Port GPIOA
#define IMU_INT2_EXTI_IRQn EXTI2_IRQn
#define IMU_SPI_NSS_Pin GPIO_PIN_3
#define IMU_SPI_NSS_GPIO_Port GPIOA
#define BATTERY_CHARGE_Pin GPIO_PIN_4
#define BATTERY_CHARGE_GPIO_Port GPIOA
#define LED_SPI_SCK_Pin GPIO_PIN_5
#define LED_SPI_SCK_GPIO_Port GPIOA
#define LED_SPI_MOSI_Pin GPIO_PIN_7
#define LED_SPI_MOSI_GPIO_Port GPIOA
#define GAUGE_DISABLED_Pin GPIO_PIN_4
#define GAUGE_DISABLED_GPIO_Port GPIOC
#define BATTERY_GAUGE_Pin GPIO_PIN_0
#define BATTERY_GAUGE_GPIO_Port GPIOB
#define LCD_SDA_Pin GPIO_PIN_2
#define LCD_SDA_GPIO_Port GPIOB
#define TEMP_I2C_SCL_Pin GPIO_PIN_10
#define TEMP_I2C_SCL_GPIO_Port GPIOB
#define TEMP_I2C_SDA_Pin GPIO_PIN_12
#define TEMP_I2C_SDA_GPIO_Port GPIOB
#define IMU_SPI_SCLK_Pin GPIO_PIN_13
#define IMU_SPI_SCLK_GPIO_Port GPIOB
#define BTN_4_Pin GPIO_PIN_14
#define BTN_4_GPIO_Port GPIOB
#define BTN_4_EXTI_IRQn EXTI14_IRQn
#define BTN_3_Pin GPIO_PIN_15
#define BTN_3_GPIO_Port GPIOB
#define BTN_3_EXTI_IRQn EXTI15_IRQn
#define BTN_2_Pin GPIO_PIN_7
#define BTN_2_GPIO_Port GPIOC
#define BTN_2_EXTI_IRQn EXTI7_IRQn
#define BTN_1_Pin GPIO_PIN_8
#define BTN_1_GPIO_Port GPIOC
#define BTN_1_EXTI_IRQn EXTI8_IRQn
#define SAO_I2C_SDA_Pin GPIO_PIN_9
#define SAO_I2C_SDA_GPIO_Port GPIOC
#define SAO_I2C_SCL_Pin GPIO_PIN_8
#define SAO_I2C_SCL_GPIO_Port GPIOA
#define SWDIO_Pin GPIO_PIN_13
#define SWDIO_GPIO_Port GPIOA
#define SWCLK_Pin GPIO_PIN_14
#define SWCLK_GPIO_Port GPIOA
#define LCD_CS_Pin GPIO_PIN_15
#define LCD_CS_GPIO_Port GPIOA
#define LCD_SCL_Pin GPIO_PIN_10
#define LCD_SCL_GPIO_Port GPIOC
#define SAO_SPI_SCK_Pin GPIO_PIN_12
#define SAO_SPI_SCK_GPIO_Port GPIOC
#define LCD_RST_Pin GPIO_PIN_2
#define LCD_RST_GPIO_Port GPIOD
#define SWO_Pin GPIO_PIN_3
#define SWO_GPIO_Port GPIOB
#define LCD_BLK_Pin GPIO_PIN_4
#define LCD_BLK_GPIO_Port GPIOB
#define SAO_SPI_MOSI_Pin GPIO_PIN_5
#define SAO_SPI_MOSI_GPIO_Port GPIOB
#define BTN_MENU_Pin GPIO_PIN_6
#define BTN_MENU_GPIO_Port GPIOB
#define BTN_MENU_EXTI_IRQn EXTI6_IRQn

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
