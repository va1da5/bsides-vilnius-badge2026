/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

#include "segment.h"
#include "tx_api.h"
#include <string.h>

#define SEGM_ADDRESS                  (0x70<<1)

#define SEGM_CMD_DISPLAY_DATA         0x00
#define SEGM_CMD_SYSTEM_SETUP         0x20
#define SEGM_SYSTEM_SETUP_STANDBY     0x00
#define SEGM_SYSTEM_SETUP_NORMAL      0x01
#define SEGM_CMD_DISPLAY_SETUP        0x80
#define SEGM_DISPLAY_SETUP_OFF        0x00
#define SEGM_DISPLAY_SETUP_ON         0x01
#define SEGM_DISPLAY_SETUP_BLINK_OFF  0x00
#define SEGM_DISPLAY_SETUP_BLINK_2HZ  0x02
#define SEGM_DISPLAY_SETUP_BLINK_1HZ  0x04
#define SEGM_DISPLAY_SETUP_BLINK_05HZ 0x06
#define SEGM_CMD_DIMMING              0xE0
#define SEGM_DIMMING_MIN              0x00
#define SEGM_DIMMING_13_PERCENT       0x01
#define SEGM_DIMMING_19_PERCENT       0x02
#define SEGM_DIMMING_25_PERCENT       0x03
#define SEGM_DIMMING_31_PERCENT       0x04
#define SEGM_DIMMING_38_PERCENT       0x05
#define SEGM_DIMMING_44_PERCENT       0x06
#define SEGM_DIMMING_50_PERCENT       0x07
#define SEGM_DIMMING_56_PERCENT       0x08
#define SEGM_DIMMING_63_PERCENT       0x09
#define SEGM_DIMMING_69_PERCENT       0x0A
#define SEGM_DIMMING_75_PERCENT       0x0B
#define SEGM_DIMMING_81_PERCENT       0x0C
#define SEGM_DIMMING_88_PERCENT       0x0D
#define SEGM_DIMMING_94_PERCENT       0x0E
#define SEGM_DIMMING_MAX              0x0F

#define SEGM_BUF_SIZE   (SEGM_COUNT*sizeof(uint16_t)+1)

const uint16_t segm_font[] = {
    0x0000, // space    
    0x4002, // !
    0x0202, // "
    0x12CE, // #
    0x12ED, // $
    0x2DE4, // %
    0x2359, // &
    0x0200, // '
    0x2400, // (
    0x0900, // )
    0x3FC0, // *
    0x12C0, // +
    0x0800, // ,
    0x00C0, // -
    0x4000, // .
    0x0C00, // /
    0x0C3F, // 0
    0x0406, // 1
    0x00DB, // 2
    0x008F, // 3
    0x00E6, // 4
    0x2069, // 5
    0x00FD, // 6
    0x0007, // 7
    0x00FF, // 8
    0x00EF, // 9
    0x1200, // :
    0x0A00, // ;
    0x2440, // <
    0x00C8, // =
    0x0980, // >
    0x5083, // ?
    0x02BB, // @
    0x00F7, // A
    0x128F, // B
    0x0039, // C
    0x120F, // D
    0x0079, // E
    0x0071, // F
    0x00BD, // G
    0x00F6, // H
    0x1209, // I
    0x001E, // J
    0x2470, // K
    0x0038, // L
    0x0536, // M
    0x2136, // N
    0x003F, // O
    0x00F3, // P
    0x203F, // Q
    0x20F3, // R
    0x00ED, // S
    0x1201, // T
    0x003E, // U
    0x0C30, // V
    0x2836, // W
    0x2D00, // X
    0x1500, // Y
    0x0C09, // Z
    0x0039, // [
    0x2100, // '\'
    0x000F, // ]
    0x2800, // ^
    0x0008, // _
    0x0100, // `
    0x1058, // a
    0x2078, // b
    0x00D8, // c
    0x088E, // d
    0x0858, // e
    0x14C0, // f
    0x048E, // g
    0x1070, // h
    0x1000, // i
    0x0A10, // j
    0x3600, // k
    0x0030, // l
    0x10D4, // m
    0x1050, // n
    0x00DC, // o
    0x0170, // p
    0x0486, // q
    0x0050, // r
    0x2088, // s
    0x0078, // t
    0x001C, // u
    0x0810, // v
    0x2814, // w
    0x2D00, // x
    0x028E, // y
    0x0848, // z
    0x0949, // {
    0x1200, // |
    0x2489, // }
    0x0520, // ~
    0x0000, // del
};

HAL_StatusTypeDef segment_show(uint16_t * digits, size_t count) {
    if (count > SEGM_COUNT) {
        count = SEGM_COUNT;
    }
    const size_t byte_count = count * sizeof(uint16_t) + 1;

    // buffer has to be declared static for DMA to reference it
    // when the function is completed, but the transfer is ongoing.
    static uint8_t segm_buf[SEGM_BUF_SIZE];
   
    segm_buf[0] = SEGM_CMD_DISPLAY_DATA;
    // write in reverse order
    uint16_t * pos = (uint16_t *) (segm_buf + byte_count);
    for (uint8_t i=0; i<count; i++) {
        pos--;
        *pos = digits[i];
    }
    while (HAL_I2C_GetState(SEGM_I2C_HANDLE_PTR) != HAL_I2C_STATE_READY) {
        tx_thread_sleep(1);
    };
    return HAL_I2C_Master_Transmit_DMA(SEGM_I2C_HANDLE_PTR, SEGM_ADDRESS, segm_buf, byte_count);
}

HAL_StatusTypeDef segment_init() {
    HAL_StatusTypeDef status;
    uint8_t data;

    // Turn on the internal system oscillator
    data = SEGM_CMD_SYSTEM_SETUP | SEGM_SYSTEM_SETUP_NORMAL;
    status = HAL_I2C_Master_Transmit(SEGM_I2C_HANDLE_PTR, SEGM_ADDRESS, &data, 1, 100);
    if (status != HAL_OK) return status;

    // Set brightness (Duty cycle 3/16)
    data = SEGM_CMD_DIMMING | SEGM_DIMMING_25_PERCENT;
    status = HAL_I2C_Master_Transmit(SEGM_I2C_HANDLE_PTR, SEGM_ADDRESS, &data, 1, 100);
    if (status != HAL_OK) return status;
   
    // Turn on display with no blinking
    data = SEGM_CMD_DISPLAY_SETUP | SEGM_DISPLAY_SETUP_ON | SEGM_DISPLAY_SETUP_BLINK_OFF;
    status = HAL_I2C_Master_Transmit(SEGM_I2C_HANDLE_PTR, SEGM_ADDRESS, &data, 1, 100);
   
    return status;
}