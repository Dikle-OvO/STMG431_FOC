#include "main.h"
#include "foc.h"
#include "AS5600.h"
#include "diagnostic.h"
#include "tim.h"
#include "usart.h"
#include <stdio.h>
#include <math.h>

/*
 * 函数作用表（完整参数与单位见 README.md 和 foc.h）
 * FOCStartTask  待机采样，读取任务标志，选择标定或闭环试验
 * calibrate     执行标定，验证极对数，保存方向和零点
 * sweep         施加 d 轴电压，往返扫描并记录三个角度
 * run_trial     检查标定状态，组织试验，统一停机并报告结果
 * trial         每 2 ms 完成一次采样、反馈计算和电压输出
 * write_pwm     将三相占空比同步写入 TIM3 的比较寄存器
 * send_line     通过 USART1 DMA 发送一条诊断记录
 */
static bool calibrated;
static Alignment motor;
static char log_line[160];
static const char *const status_text[] = {"OK", "I2C", "NO_MAG", "WEAK", "STRONG"};

/** @brief 睡到绝对 tick 时刻。目标已到或已过时不睡并返回 0，正常睡眠后返回 1。 */
static int delay_until(uint32_t ticks)
{
    uint32_t now = xTaskGetTickCount();
    int32_t remaining = (int32_t)(ticks - now);
    if (remaining <= 0) return 0;
    vTaskDelayUntil(&now, (uint32_t)remaining);
    return 1;
}

/** @brief 发送 snprintf 产生的 n 字节日志。调用前须确认上次 DMA 已结束。 */
static void send_line(int n)
{
    // snprintf 返回的是所需长度，截断时不能把此长度交给 DMA。
    if (n > 0 && n < (int)sizeof log_line)
        HAL_UART_Transmit_DMA(&huart1, (uint8_t *)log_line, (uint16_t)n);
}

#if ALIGN_MV > 0
/** @brief 将 A/B/C 占空比分别写到 PC6、PA4、PB0。全零表示撤销 PWM 指令。 */
static void write_pwm(Duty duty)
{
    // 自动重装值为 8499 时，实际计数为 0 到 8499，共 8500 个时钟。
    const float period = (float)(__HAL_TIM_GET_AUTORELOAD(&htim3) + 1u);
    // 暂停更新事件，避免三次写入中途溢出，导致同一周期混用新旧比较值。
    SET_BIT(htim3.Instance->CR1, TIM_CR1_UDIS);
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, (uint32_t)(period*duty.a));
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_2, (uint32_t)(period*duty.b));
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_3, (uint32_t)(period*duty.c));
    CLEAR_BIT(htim3.Instance->CR1, TIM_CR1_UDIS);
}

/**
 * @brief 对齐后正反各扫描一个电周期，用编码器测量转子实际行程。
 * @param[out] marks 依次保存起点、正扫终点、返回位置的 12 位计数。
 * @return 成功返回 NULL，异常返回原因。调用方负责在所有出口撤销 PWM。
 */
static const char *sweep(uint16_t marks[3])
{
    // 0.5 s 对齐，正转一个电周期，保持 0.3 s，反转复位，保持 0.3 s。
    uint32_t start = xTaskGetTickCount(), next = start;
    for (int i = 0; i <= 1550; ++i) {
        uint16_t raw;
        SensorStatus status = AS5600_Read(&raw);
        if (status != SENSOR_OK) return status_text[status];
        // 读取并清除通知值，试验期间收到的其他命令同样会在结束时丢弃。
        if (ulTaskNotifyValueClear(NULL, CMD_ALL) & CMD_STOP) return "ABORT";
        if (xTaskGetTickCount()-start > 2u*(uint32_t)i+4u) return "TIMING";
        // 等转子在保持电压下稳定再取样，提前撤压会使齿槽转矩改变读数。
        if (i == 250) marks[0] = raw;
        if (i == 900) marks[1] = raw;
        if (i == 1550) {
            marks[2] = raw;
            break;
        }
        // 每步 2 ms。500 步对应 2π 电角度，角度取自给定轨迹，尚未使用编码器换相。
        int step = 0;
        if (i >= 250 && i < 750) step = i - 250;
        else if (i >= 750 && i < 900) step = 500;
        else if (i >= 900 && i < 1400) step = 1400 - i;
        // 前 200 ms 缓升 Ud，避免一开始就施加全部对齐电压。
        float ud = (ALIGN_MV * 0.001f) * (i < 100 ? i*0.01f : 1.0f);
        write_pwm(phase_duty(ud, 0, TAU_F * step / 500.0f, BUS_MV*0.001f));
        next += 2;
        if (!delay_until(next)) return "TIMING";
    }
    return NULL;
}

/**
 * @brief 运行 1000 个控制周期，CMD_VEL 测速度环，CMD_POS 测位置与速度串级环。
 * @return 正常到时返回 NULL，异常返回停止原因，由 run_trial 统一撤销 PWM。
 */
static const char *trial(uint32_t cmd)
{
    // 每次试验重新建立起点，清空上次的速度滤波状态和 PI 积分。
    Encoder enc = {0};
    float integral = 0.0f;
    int travel = 0;
    uint32_t next = xTaskGetTickCount();
    for (int i = 0; i < 1000; i++) {
        uint16_t raw;
        SensorStatus status = AS5600_Read(&raw);
        if (status != SENSOR_OK) return status_text[status];
        if (ulTaskNotifyValueClear(NULL, CMD_ALL) & CMD_STOP) return "ABORT";
        // update_speed 会覆盖上次读数，所以先累加位移。位移和速度都换到电机正方向。
        if (enc.valid) travel += motor.dir * count_delta(raw, enc.last);
        update_speed(&enc, raw, xTaskGetTickCount());
        float speed = motor.dir * enc.speed;
        float position = travel * (TAU_F/4096);
        // 速度单位为 rad/s，位移单位为机械弧度。位置试验的活动范围更小。
        if (fabsf(speed) > 4.0f || fabsf(position) > (cmd == CMD_POS ? 0.52f : 2.6f))
            return "LIMIT";
        // VEL 在 0.2 s 内升至 1 rad/s。POS 用位置误差给出速度，两种模式共用速度 PI。
        float target = cmd == CMD_POS ? position_speed(position) : fminf(1.0f, i*0.01f);
        float uq = speed_pi(target, speed, &integral);
        // 启动 0.7 s 后仍没有至少 8 个计数的正向净位移，停止继续施压。
        if (i >= 350 && travel < 8) return "NO_FORWARD_MOTION";
        // 用本次原始角度换相，避免把速度低通滤波的延迟引入电角度。
        write_pwm(phase_duty(0, uq, electric_angle(motor, raw), BUS_MV*0.001f));
        // 日志降到 10 Hz，DMA 忙时跳过本帧，避免阻塞 500 Hz 的控制环。
        if (i % 50 == 49 && huart1.gState == HAL_UART_STATE_READY) {
            send_line(snprintf(log_line,sizeof log_line,
                "%s ms=%d pos_mrad=%ld ref_mrad_s=%ld vel_mrad_s=%ld uq_mV=%ld\r\n",
                cmd == CMD_POS ? "POS" : "VEL", 2*i, lroundf(position*1000),
                lroundf(target*1000), lroundf(speed*1000), lroundf(uq*1000)));
        }
        // 使用绝对唤醒时刻，避免把计算耗时累加到每个周期。
        next += 2;
        if (!delay_until(next)) return "TIMING";
    }
    return NULL;
}

/** @brief 只允许已标定的电机运行试验，任何异常后都要求再次 CAL。 */
static void run_trial(uint32_t cmd)
{
    const char *reason = calibrated ? trial(cmd) : "NEED_CAL";
    write_pwm((Duty){0});
    ulTaskNotifyValueClear(NULL, CMD_ALL);
    if (reason) calibrated = false;
    // 末帧可能还在传输。先停 PWM 再等待串口空闲。
    for (int i = 0; i < 12 && huart1.gState != HAL_UART_STATE_READY; i++) vTaskDelay(1);
    if (huart1.gState == HAL_UART_STATE_READY)
        send_line(snprintf(log_line, sizeof log_line, "STOP %s\r\n", reason ? reason : "DONE"));
}
#endif

/** @brief 通过一次往返扫描估算参数，并用铭牌的 7 对极检查是否跟随成功。 */
static void calibrate(void)
{
#if ALIGN_MV > 0
    // 重标定失败时不要沿用上一次的方向和零点。
    calibrated = false;
    uint16_t marks[3] = {0};
    const char *error = sweep(marks);
    write_pwm((Duty){0});
    ulTaskNotifyValueClear(NULL, CMD_ALL); // 丢弃扫描期间的重复请求
    if (!error) {
        calibrated = estimate_alignment(marks[0], marks[1], marks[2], &motor);
        if (!calibrated || motor.pairs != MOTOR_PAIRS) {
            calibrated = false;
            error = "TRAVEL";
        }
    }
    for (int i = 0; i < 12 && huart1.gState != HAL_UART_STATE_READY; i++) vTaskDelay(1);
    if (huart1.gState != HAL_UART_STATE_READY) return;
    if (error) {
        send_line(snprintf(log_line,sizeof log_line,"CAL FAIL %s marks=%u,%u,%u\r\n",
                           error, marks[0], marks[1], marks[2]));
    } else {
        send_line(snprintf(log_line,sizeof log_line,
            "CAL OK marks=%u,%u,%u PP=%d DIR=%d zero_mrad=%ld\r\n",
            marks[0], marks[1], marks[2], motor.pairs, motor.dir, lroundf(motor.zero*1000)));
    }
#else
    if (huart1.gState == HAL_UART_STATE_READY)
        send_line(snprintf(log_line,sizeof log_line,"CAL LOCKED ALIGN_MV=0\r\n"));
#endif
}

/** @brief FOC 任务入口。待机时每 2 ms 采集一次编码器，每 100 ms 输出一行。 */
void FOCStartTask(void *argument)
{
    (void)argument;
    Encoder enc = {0};
    uint32_t next = xTaskGetTickCount(), report = next, errors = 0;
    int32_t travel = 0;
    for (;;) {
        // 取出并清除指令。仅接受单个运动命令，停止请求与其他命令同时到达时不启动。
        uint32_t cmd = ulTaskNotifyValueClear(NULL, CMD_ALL);
        if (cmd == CMD_CAL || cmd == CMD_POS || cmd == CMD_VEL) {
#if ALIGN_MV > 0
            if (cmd == CMD_CAL) calibrate();
            else run_trial(cmd);
#else
            calibrate();
#endif
            // 标定和试验可能跨越数秒，不能与之前的待机样本直接差分。
            next = report = xTaskGetTickCount();
            travel = 0;
            enc.valid = false;
        }
        uint16_t raw;
        SensorStatus status = AS5600_Read(&raw);
        uint32_t now = xTaskGetTickCount();
        if (status == SENSOR_OK) {
            // 待机显示编码器的原始方向，长时间累计时留出一次差分的空间。
            if (travel > 2000000000 || travel < -2000000000) travel = 0;
            if (enc.valid) travel += count_delta(raw, enc.last);
            update_speed(&enc, raw, now);
        } else {
            calibrated = false;
            ++errors;
            enc.valid = false;
            travel = 0;
        }
        if (now-report >= 100 && huart1.gState == HAL_UART_STATE_READY) {
            report = now;
            if (status != SENSOR_OK) {
                send_line(snprintf(log_line,sizeof log_line,"FAULT %s errors=%lu\r\n",
                                   status_text[status], (unsigned long)errors));
            } else {
                // 使用整数定点显示。电角度 -1 表示尚未完成校准。
                long el = calibrated ? lroundf(electric_angle(motor,raw)*1000) : -1;
                send_line(snprintf(log_line,sizeof log_line,
                    "OK raw=%u deg_x10=%ld travel=%ld rpm_x10=%ld el_mrad=%ld errors=%lu\r\n",
                    raw,lroundf(raw*3600.0f/4096),(long)travel,
                    lroundf(enc.speed*600/TAU_F),el,(unsigned long)errors));
            }
        }
        next += 2;
        if (!delay_until(next)) {
            vTaskDelay(1);
            next = xTaskGetTickCount();
        }
    }
}
