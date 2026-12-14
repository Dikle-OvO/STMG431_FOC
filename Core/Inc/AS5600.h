#pragma once
#include <stdint.h>

typedef enum { SENSOR_OK, SENSOR_BUS, SENSOR_MISSING, SENSOR_WEAK, SENSOR_STRONG } SensorStatus;
/**
 * @brief 检查 I2C 通信和磁场状态，再读取单圈机械角。
 * @param[out] raw 仅在返回 SENSOR_OK 时写入 0 到 4095 的原始计数。
 * @return 传感器状态。错误时调用方应停止换相并丢弃旧读数。
 */
SensorStatus AS5600_Read(uint16_t *raw);
