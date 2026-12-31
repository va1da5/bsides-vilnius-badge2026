// Stand-in for Core/Inc/spi.h on the PC and in the browser: just what lcd.c uses.
#pragma once
#include <stdint.h>
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
enum { HAL_OK };
enum { LCD_DC_Pin, LCD_RST_Pin };
#define LCD_DC_GPIO_Port 0
#define LCD_RST_GPIO_Port 0
extern int hspi3;
void HAL_GPIO_WritePin(int port, int pin, GPIO_PinState state);
int HAL_SPI_Transmit(int *spi, const uint8_t *data, uint16_t len, uint32_t timeout);
void HAL_Delay(uint32_t ms);
void Error_Handler(void);
// What the fake display in panel.c shows, and the pixels it got so far.
extern uint16_t panel[240][320];
extern uint32_t pixels_sent;
