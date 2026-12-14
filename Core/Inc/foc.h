#pragma once
#include <stdint.h>
#include <stdbool.h>

#define TAU_F 6.28318530718f
typedef struct {
    int pairs;      ///< 极对数，机械一圈对应的电周期数
    int dir;        ///< 磁场正转时编码器计数递增为 +1，递减为 -1
    float zero;     ///< 定子磁场沿正 α 轴时记录的电角度偏移，rad
} Alignment;
typedef struct {
    float a, b, c;  ///< 三相占空比，范围 0 到 1
} Duty;
typedef struct {
    uint16_t last;    ///< 上一次有效的 AS5600 计数
    uint32_t time_ms; ///< 上一次采样时间，要求系统节拍为 1 ms
    float speed;      ///< 编码器原始方向上的滤波机械角速度，rad/s
    bool valid;       ///< 首次采样或通信中断后清零，禁止跨断点差分
} Encoder;

/** @brief 将两次 12 位编码器读数转换为有符号最短位移，单位为计数。 */
int count_delta(uint16_t now, uint16_t last);
/** @brief 将弧度值折回一个正向周期 [0, 2π)。 */
float wrap_angle(float radians);
/** @brief 将 AS5600 原始计数转换为与绕组相序一致的电角度，单位 rad。 */
float electric_angle(Alignment motor, uint16_t raw);
/** @brief 以实际采样间隔计算机械角速度，并就地更新 enc 的滤波状态。 */
void update_speed(Encoder *enc, uint16_t raw, uint32_t ms);
/**
 * @brief 将旋转坐标系电压转换为三相 PWM 占空比。
 * @param ud d 轴电压（V），标定时用于对齐转子。
 * @param uq q 轴电压（V），闭环时由速度 PI 输出。
 * @param theta 标定时给定的磁场角，或运行时校准后的转子电角度（rad）。
 * @param bus 直流母线电压（V）。
 * @return 三相占空比。输入无效或超过正弦调制范围时三路均为零。
 */
Duty phase_duty(float ud, float uq, float theta, float bus);
/**
 * @brief 根据对齐、正扫结束和反扫返回时的三个计数估计电机参数。
 * @return 往返行程通过校验才写入 motor 并返回 true，调用方还需核对铭牌极对数。
 */
bool estimate_alignment(uint16_t start, uint16_t end, uint16_t back, Alignment *motor);
/** @brief 从目标和实测机械角速度（rad/s）计算 Uq（V），每 2 ms 更新积分项。 */
float speed_pi(float target, float speed, float *integral);
/** @brief 输入从试验起点算起的位移（rad），输出位置环给定速度（rad/s）。 */
float position_speed(float position);
