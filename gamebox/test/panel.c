// Fake ST7789 behind the real lcd.c, for the PC test and the browser build.
#include "../lcd.h"
#include "spi.h"
#include <assert.h>
#include <stdlib.h>

int hspi3;
uint32_t pixels_sent;
uint16_t panel[LCD_H][LCD_W];
static int dc, reg, left, right, top, bottom, x, y;

void HAL_Delay(uint32_t ms) { (void)ms; }
void Error_Handler(void) { abort(); }
void HAL_GPIO_WritePin(int port, int pin, GPIO_PinState s) { (void)port; if (pin == LCD_DC_Pin) dc = s; }

int HAL_SPI_Transmit(int *spi, const uint8_t *d, uint16_t len, uint32_t timeout) {
  (void)spi; (void)timeout;
  assert(len > 0);
  if (!dc) {
    assert(len == 1);
    reg = *d;
    if (reg == 0x2C) { x = left; y = top; }
  } else if (reg == 0x2A) {
    left = d[0] << 8 | d[1]; right = d[2] << 8 | d[3];
    assert(left <= right && right < LCD_W);
  } else if (reg == 0x2B) {
    top = d[0] << 8 | d[1]; bottom = d[2] << 8 | d[3];
    assert(top <= bottom && bottom < LCD_H);
  } else if (reg == 0x2C || reg == 0x3C) {
    pixels_sent += len / 2;
    for (int i = 0; i < len; i += 2) {
      assert(y <= bottom); // more pixels than the window holds
      panel[y][x] = d[i] << 8 | d[i + 1];
      if (++x > right) { x = left; y++; }
    }
  }
  return HAL_OK;
}
