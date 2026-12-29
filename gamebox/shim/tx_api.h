// Stands in for ThreadX so Core/Inc/main.h and Core/Src/imu.c build without the RTOS.
#pragma once
#include <math.h>
#include "stm32h5xx_hal.h"
typedef int TX_SEMAPHORE;
#define TX_TIMER_TICKS_PER_SECOND 100 // like the stock firmware: environ.c counts on 10 ms ticks
#define tx_thread_sleep(ticks) HAL_Delay((ticks) * 10)
