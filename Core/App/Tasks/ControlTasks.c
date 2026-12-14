#include "main.h"
#include "usart.h"
#include "diagnostic.h"
#include <string.h>

extern osThreadId_t FOCTaskHandle;

/** @brief 从 USART1 接收队列拼出 ASCII 命令，通过任务标志通知 FOC 任务。 */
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
        if (osMessageQueueGet(CommandQueueHandle, &ch, NULL, osWaitForever) != osOK) continue;
        if (ch == '!') {
            // 停止请求无需回车，同时丢弃未接收完的命令。
            osThreadFlagsSet(FOCTaskHandle, CMD_STOP);
            n = 0;
        } else if (ch == '\r' || ch == '\n') {
            // CR 和 LF 都能结束一行。连续的 CRLF 中第二个字符只会产生空行。
            if (n == 3) {
                if (!memcmp(line, "CAL", 3)) osThreadFlagsSet(FOCTaskHandle, CMD_CAL);
                if (!memcmp(line, "VEL", 3)) osThreadFlagsSet(FOCTaskHandle, CMD_VEL);
                if (!memcmp(line, "POS", 3)) osThreadFlagsSet(FOCTaskHandle, CMD_POS);
            }
            n = 0;
        } else if (n < sizeof line) line[n++] = (char)ch;
    }
}
