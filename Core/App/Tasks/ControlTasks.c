#include "main.h"
#include "usart.h"
#include "diagnostic.h"
#include <string.h>

extern TaskHandle_t FOCTaskHandle;

/** @brief 从 USART1 接收队列拼出 ASCII 命令，通过任务通知发给 FOC 任务。 */
void CommandStartTask(void *argument)
{
    (void)argument;
    UART1_Receive_Start();
    // 仅接收完整的一行 CAL/VEL/POS，! 立即请求中止。
    uint8_t ch;
    // 第四字节只用于识别超长行，避免将 CALxxx 的前三个字节当成合法指令。
    char line[4];
    unsigned n = 0;
    for (;;) {
        if (xQueueReceive(CommandQueueHandle, &ch, portMAX_DELAY) != pdPASS) continue;
        if (ch == '!') {
            // 停止请求无需回车，同时丢弃未接收完的命令。
            xTaskNotify(FOCTaskHandle, CMD_STOP, eSetBits);
            n = 0;
        } else if (ch == '\r' || ch == '\n') {
            // CR 和 LF 都能结束一行。连续的 CRLF 中第二个字符只会产生空行。
            if (n == 3) {
                if (!memcmp(line, "CAL", 3)) xTaskNotify(FOCTaskHandle, CMD_CAL, eSetBits);
                if (!memcmp(line, "VEL", 3)) xTaskNotify(FOCTaskHandle, CMD_VEL, eSetBits);
                if (!memcmp(line, "POS", 3)) xTaskNotify(FOCTaskHandle, CMD_POS, eSetBits);
            }
            n = 0;
        } else if (n < sizeof line) line[n++] = (char)ch;
    }
}
