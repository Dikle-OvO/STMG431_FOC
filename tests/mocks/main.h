#pragma once
#include <stdint.h>
#include <assert.h>
#include <string.h>

static uint32_t tick,flags,ccr[3];
static int missed;
static uint32_t osKernelGetTickCount(void) {return tick;}
static uint32_t osThreadFlagsGet(void) {return flags;}
static uint32_t osThreadFlagsClear(uint32_t bits) {
    uint32_t f = flags;
    flags &= ~bits;
    return f;
}
enum { osOK = 0, HAL_UART_STATE_READY = 0 };
static void osDelay(uint32_t t){tick += t;}
static int osDelayUntil(uint32_t t){tick = t; return missed;}
