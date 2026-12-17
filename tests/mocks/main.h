#pragma once
#include <stdint.h>
#include <assert.h>
#include <string.h>

static uint32_t tick,flags,ccr[3];
static int missed;
static uint32_t xTaskGetTickCount(void) {return tick;}
/* 返回清除前的通知值，与真实内核一致；bits 为 0 时等效于只读。 */
static uint32_t ulTaskNotifyValueClear(void *task, uint32_t bits) {
    (void)task;
    uint32_t f = flags;
    flags &= ~bits;
    return f;
}
enum { HAL_UART_STATE_READY = 0 };
static void vTaskDelay(uint32_t t){tick += t;}
/* missed 置位时把时钟推过头，模拟一次控制周期没赶上 2 ms 节拍。 */
static void vTaskDelayUntil(uint32_t *now, uint32_t inc){tick = *now + inc + (missed?100:0);}
