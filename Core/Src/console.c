/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */
  
#include "console.h"
#include "ux_api.h"
#include "ux_device_class_cdc_acm.h"

// defined in ux_device_cdc_acm.c
extern UX_SLAVE_CLASS_CDC_ACM *cdc_acm;


static void cmd_default_handler(char *, uint32_t);
static int cmd_help();
// static int cmd_power();
static int cmd_ctf();

// The active handler for input
static cmd_handler_t cmd_handler = &cmd_default_handler;

// Available commands
static const cmd_t cmd_list[] = {
		{.name = "help", .func=&cmd_help},
		// {.name = "power", .func=&cmd_power},
		{.name = "ctf", .func=&cmd_ctf}
};
static const uint8_t cmd_list_len = sizeof(cmd_list)/sizeof(cmd_t);

// command: ctf
int cmd_ctf(){
	printf("You wish it was this easy. But you're right. The flag is indeed inside of me.\r\n");
	printf("Secret combo: Turn the badge on while holding the leftmost button.\r\n");
	return 0;
}
// Command: help
int cmd_help() {
	printf("Useful commands:\r\n");
	// printf("   power - get power/battery measurements\r\n");
	printf("   ctf - reveal the flag\r\n");
	return 0;
};

// int cmd_power() {
// 	printf("TODO\r\n");
// 	return 0;
// }

void console_begin() {
	printf("> ");
	fflush(stdout);
}

// Default command handler
// Finds a matching function as a pending command
void cmd_default_handler(char *buf, uint32_t buflen) {
	if (buflen == 0) {
		console_begin();
		return;
	}

	int cmp_len;

	for (uint8_t cmd_idx=0; cmd_idx<cmd_list_len; cmd_idx++) {
		cmp_len = strlen(cmd_list[cmd_idx].name);
		if (buflen != strlen(cmd_list[cmd_idx].name)) {
			continue;
		}
		if (strncmp(buf, cmd_list[cmd_idx].name, cmp_len) == 0) {
            if ((*cmd_list[cmd_idx].func)() == 0) {
			    console_begin();
            }
            return;
		}
	}
	printf("Unknown command\r\n");
	console_begin();
}

static const uint8_t chars_backspace[] = { 0x08, 0x20, 0x08 };
static const uint8_t chars_enter[] = { 0x0a, 0x0d };
static uint32_t input_idx = 0;
static char input_buf[CONSOLE_INPUT_MAXLEN];

// Receives raw input and forms a complete string.
// Once enter is pressed, function pointed by cmd_handler is called
void console_input_callback(uint8_t *buf, uint32_t buflen) {
	switch (*buf) {
		case 13: //enter
			fwrite(chars_enter, 2, 1, stdout);
			input_buf[input_idx]=0; //string termination
			cmd_handler(input_buf, input_idx);
			input_idx = 0;
			break;
		case 127: //backspace
			if (input_idx > 0) {
				fwrite(chars_backspace, 3, 1, stdout);
				input_idx--;
			}
			break;
		case 27: //escape - ignore
			break;
		default:
			uint32_t cmd_len = input_idx + buflen;
			if (cmd_len < CONSOLE_INPUT_MAXLEN) {
				memcpy(&input_buf[input_idx], buf, buflen);
				fwrite(buf, buflen, 1, stdout);
				input_idx = cmd_len;
            }
			break;
	}
	fflush(stdout);
}

// Override stdout to Virtual COM Port
// IMPORTANT: printf should not be used:
// 1. In interrupt callback functions
// 2. Before ThreadX has been initialised.
int _write(int file, char *ptr, int len) {    
    if (cdc_acm != NULL) {
        ULONG bytes_sent = 0;
        if (ux_device_class_cdc_acm_write(cdc_acm, (UCHAR *)ptr, (ULONG)len, &bytes_sent) == UX_SUCCESS) {
            return (int) bytes_sent;
        }
    }
    // Error
    return -1;
}