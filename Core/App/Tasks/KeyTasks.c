//
// Created by huangjungang on 2025/12/30.
//

#include <sys/types.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "stdlib.h"
#include "Types/LEDTypes.h"
#include "main.h"

#define IS_KEY_PRESSED() (HAL_GPIO_ReadPin(Key_GPIO_Port, Key_Pin))

/** @brief 连续三次采到高电平后报告一次按下，松开后才允许再次触发。 */
uint8_t isKeyClicked(void) {
    static uint8_t counter = 0;
    static uint8_t pressed = 0;
    if (IS_KEY_PRESSED() && !pressed) {
        counter++;
        if (counter >= 3) {
            pressed = 1;
            return 1;
        }
    }
    if (!IS_KEY_PRESSED()) {
        pressed = 0;
        counter = 0;
    }
    return 0;
}

/** @brief 按键任务只发送 LED 消息，电机试验由串口命令触发。 */
void StartKeyTask(void *argument) {
    LEDState state = LEDState_off;
    for (;;) {
        // 10 ms 采样一次，使按键去抖有固定时间尺度，同时让出 CPU。
        vTaskDelay(10);
        if (isKeyClicked()) {
            state = !state;
            LEDMesg *msg = pvPortMalloc(sizeof(LEDMesg));
            if (!msg) continue;
            msg->color = LEDColor_Blue;
            msg->state = state;
            xQueueSend(LEDQueueHandle, &msg, portMAX_DELAY);
        }

    }
}
