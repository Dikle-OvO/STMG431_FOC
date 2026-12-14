#include "AS5600.h"
#include "i2c.h"

SensorStatus AS5600_Read(uint16_t *raw)
{
    // 0x0B STATUS, 0x0C/0x0D RAW ANGLE. 不依赖芯片已编程的零点及角度范围。
    uint8_t b[3];
    // HAL 要求 7 位地址左移一位。一次连续读取三个字节，超时参数为 2 ms。
    if (HAL_I2C_Mem_Read(&hi2c1, 0x36u << 1, 0x0B, I2C_MEMADD_SIZE_8BIT,
                         b, sizeof b, 2) != HAL_OK) {
        return SENSOR_BUS;
    }
    // STATUS 的 MH、ML、MD 分别表示磁场过强、过弱和检测到磁铁。
    if (b[0] & 0x08) return SENSOR_STRONG;
    if (b[0] & 0x10) return SENSOR_WEAK;
    if (!(b[0] & 0x20)) return SENSOR_MISSING;
    // 高字节仅低四位有效，和低字节拼成 12 位原始角度。
    *raw = ((uint16_t)(b[1] & 0x0f) << 8) | b[2];
    return SENSOR_OK;
}
