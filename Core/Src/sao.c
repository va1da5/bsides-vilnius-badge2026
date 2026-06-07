/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

#include "sao.h"
#include "eeprom.h"
#include <string.h>

sao_status_t sao_read(const uint32_t mem_addr, uint8_t * buf, uint32_t buflen) {
	HAL_StatusTypeDef status = eeprom_read(SAO_I2C_HANDLE_PTR, SAO_DEV_ADDR, mem_addr, buf, buflen);
	if (status != HAL_OK) {
		return SAO_ERROR;
	}
	return SAO_OK;
}

sao_status_t sao_get_header(sao_header_t *header) {
	if (header == 0) {
		return SAO_ERROR;
	}
	sao_status_t status = sao_read(0, (uint8_t *) header, sizeof(sao_header_t));
	if (status != SAO_OK) {
		return status;
	}
	if (header->magic != 0x4546494c) {
		return SAO_INVALID;
	}
	return SAO_OK;
}

sao_status_t sao_check_badge_name(sao_header_t * header) {
	const uint8_t valid_badge_name[] = SAO_VALID_NAME;
	const size_t valid_badge_name_len = sizeof(valid_badge_name);
	if (valid_badge_name_len != header->badge_name_len) {
		return SAO_INVALID;
	}

	const uint32_t sao_header_name_offset = sizeof(header);
	uint8_t badge_name[header->badge_name_len];
	if (sao_read(sao_header_name_offset, badge_name, header->badge_name_len) != SAO_OK) {
		return SAO_ERROR;
	}
	if (strncmp((const char *) valid_badge_name, (const char *) badge_name, header->badge_name_len) != 0) {
		return SAO_INVALID;
	}

	return SAO_OK;
}

///	@brief	Find a driver id in the list of predefined drivers
///
/// @param	list 				pointer to a list of valid driver names
/// @param	list_len			length of the list
/// @param	driver 		pointer to a buffer that contains the driver name
/// @param	driver_name_len		length of the driver name
///
/// @return	pointer to the driver data,
///			NULL if not found
sao_status_t sao_find_valid_driver(const char * list[], size_t list_len, sao_driver_t * driver) {
	for (uint8_t i=0; i < list_len; i++) {
		if (strlen(list[i]) != driver->name_len) {
			continue;
		}
		if (strncmp(list[i], driver->name, driver->name_len) == 0) {
			return SAO_OK;
		}
	}
	return SAO_INVALID;
}


/// @brief	Initialize the Shitty Add-On (SAO)
///
/// @param	driver	pointer to a sao_driver_t struct
///
/// @return SAO_OK		if all is good
///			SAO_INVALID if SAO is not supported
///			SAO_ERROR	if other errors occured, e.g. malloc or read failed
sao_status_t sao_init_driver(sao_driver_t * driver) {
	sao_header_t header;
	sao_status_t status = sao_get_header(&header);
	if (status != SAO_OK) {
		return status;
	}
	
	driver->name = malloc(header.driver_name_len);
	if (driver->name == NULL) {
		return SAO_ERROR;
	}
	driver->name_len = header.driver_name_len;

	const size_t driver_name_offset = sizeof(header) + header.badge_name_len;
	status = sao_read(driver_name_offset, (uint8_t *) driver->name, driver->name_len);
	if (status != SAO_OK) {
		free(driver->name);
		return SAO_ERROR;
	}
	
	const uint8_t driver_data_offset = driver_name_offset + header.driver_name_len;
	driver->data = malloc(header.driver_data_len);
	if (driver->data == NULL) {
		free(driver->name);
		return SAO_ERROR;
	}
	driver->data_len = header.driver_data_len;

	status = sao_read(driver_data_offset, (uint8_t *) driver->data, driver->data_len);
	if (status != SAO_OK) {
		free(driver->name);
		free(driver->data);
		return SAO_ERROR;
	}

	return SAO_OK;
}