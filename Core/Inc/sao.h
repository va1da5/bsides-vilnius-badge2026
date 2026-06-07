/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#ifndef INC_SAO_H_
#define INC_SAO_H_

#include <stdint.h>
#include "i2c.h"

#if SAO_SETUP
#include "sao_setup.h"
#endif

#define SAO_I2C_HANDLE_PTR &hi2c3
#define SAO_NAME_MAXLEN 10
#define SAO_MEM_SIZE 256

/// Configurable bits of the EEPROM address
#define SAO_DEV_ADDR 0
#define SAO_VALID_NAME "BSV26"

typedef enum
{
  SAO_OK      		= 0x00U,
  SAO_INVALID		= 0x01U,
  SAO_ERROR			= 0x02U,
} sao_status_t;

typedef struct {
	uint32_t magic;
	uint8_t badge_name_len;
	uint8_t driver_name_len;
	uint8_t driver_data_len;
	uint8_t num_extra_drivers;
} sao_header_t;

/// @brief SAO driver entry
/// @param name - string representation of the driver name, used in SAOs.
/// @param callback - reference to a callback function.
/// @param data_len - size of driver's data. Set during activation.
///                   A shared data buffer is used, only one driver can be active at a time.
typedef struct {
	char * name;
	size_t name_len;
	char * data;
	size_t data_len;
} sao_driver_t;

sao_status_t sao_init_driver(sao_driver_t * drv);

#endif // INC_SAO_H_