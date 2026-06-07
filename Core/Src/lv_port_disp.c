/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

#include "lv_port_disp.h"
#include "main.h"
#include "spi.h"
#include "tx_api.h"

lv_display_t * lcd_disp;

// Helper commands to set the Data/Command line
#define LCD_COMMAND HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_RESET);
#define LCD_DATA    HAL_GPIO_WritePin(LCD_DC_GPIO_Port, LCD_DC_Pin, GPIO_PIN_SET);

static void lcd_send_cmd(lv_display_t * disp, const uint8_t * cmd, size_t cmd_size, const uint8_t * param, size_t param_size) {
    LV_UNUSED(disp);
    while((LCD_SPI_HANDLE_PTR)->State != HAL_SPI_STATE_READY) {
        tx_thread_sleep(1);
    }

    LCD_COMMAND
    if (HAL_SPI_Transmit(LCD_SPI_HANDLE_PTR, cmd, cmd_size, SPI_TIMEOUT) == HAL_OK) {
        if (param != NULL && param_size > 0) {
            LCD_DATA
            HAL_SPI_Transmit(LCD_SPI_HANDLE_PTR, (uint8_t *) param, (uint16_t) param_size, SPI_TIMEOUT);
        }
    }
}

static void lcd_send_color(lv_display_t * disp, const uint8_t * cmd, size_t cmd_size, uint8_t * param, size_t param_size) {
    LV_UNUSED(disp);

    // only accept writing to memory command and data must be present.
    if (*cmd != LV_LCD_CMD_WRITE_MEMORY_START || cmd_size != 1 || param == NULL || param_size == 0) {
        return;
    }

    uint8_t active_cmd = *cmd;
    size_t sent_size = 0;
    size_t batch_size;
    // swap bytes of a0 uint16 buffer (half the param size)
    lv_draw_sw_rgb565_swap(param, param_size>>1);
    while (sent_size < param_size) {
        batch_size = param_size - sent_size;
        if (batch_size > LCD_COLOR_SEND_MAX) {
            batch_size = LCD_COLOR_SEND_MAX;
        }

        // wait for a previous DMA transfer to complete
        while((LCD_SPI_HANDLE_PTR)->State != HAL_SPI_STATE_READY) {
            tx_thread_sleep(1);
        }

        LCD_COMMAND
        if (HAL_SPI_Transmit(LCD_SPI_HANDLE_PTR, &active_cmd, 1, SPI_TIMEOUT) != HAL_OK) {
            Error_Handler();
        }
        LCD_DATA
        if (HAL_SPI_Transmit_DMA(LCD_SPI_HANDLE_PTR, param+sent_size, (uint16_t) batch_size) != HAL_OK) {
            Error_Handler();
        }
        sent_size += batch_size;
        active_cmd = LV_LCD_CMD_WRITE_MEMORY_CONTINUE;
    };
    lv_display_flush_ready(disp);
}

void lv_port_disp_init(void) {
    // Reset display, reset must no less than 5ms
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET);
    tx_thread_sleep(1);
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET);
    tx_thread_sleep(1);

    lv_tick_set_cb(HAL_GetTick);

    // Create the LVGL display object using the generic ST7789 LCD display driver
    lcd_disp = lv_st7789_create(DISPLAY_HORIZONTAL_RESOLUTION, DISPLAY_VERTICAL_RESOLUTION, LV_LCD_FLAG_NONE, lcd_send_cmd, lcd_send_color);
    lv_st7789_set_invert(lcd_disp, true);
    lv_display_set_rotation(lcd_disp, LV_DISPLAY_ROTATION_90);
    lv_display_set_color_format(lcd_disp, LV_COLOR_FORMAT_RGB565);
    
    const uint32_t buf_size = DISPLAY_HORIZONTAL_RESOLUTION * DISPLAY_VERTICAL_RESOLUTION * lv_color_format_get_size(lv_display_get_color_format(lcd_disp));
    uint8_t * buf = lv_malloc(buf_size); //never freed
    if (buf == NULL) {
        LV_LOG_ERROR("display draw buffer malloc failed\r\n");
        return;
    }
    //TODO: DIRECT mode does not work properly, needs investigation
    lv_display_set_buffers(lcd_disp, buf, NULL, buf_size, LV_DISPLAY_RENDER_MODE_FULL);

    // using default implementation from lv_lcd_generic_mipi.c
    // the lv_port_send_color handles the logic
    // lv_display_set_flush_cb(lcd_disp, lcd_port_flush_cb);
}