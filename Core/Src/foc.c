#include "foc.h"
#include <math.h>
#include <stdlib.h>

// 只要相邻采样间的机械位移小于半圈，就能区分正反转和过零。
int count_delta(uint16_t now, uint16_t last)
{
    int d = (int)now - (int)last;
    // 例如正转从 4095 到 0，直接相减为 -4095，补一圈后得到 +1。
    if (d > 2047) d -= 4096;
    if (d < -2048) d += 4096;
    return d;
}

float wrap_angle(float radians)
{
    float a = fmodf(radians, TAU_F);
    // fmodf 保留被除数的符号，负角度要补一个电周期。
    return a < 0 ? a + TAU_F : a;
}

float electric_angle(Alignment motor, uint16_t raw)
{
    float mechanical = raw * (TAU_F / 4096.0f);
    // 先统一转向，再把机械角放大为电角。零点只在这里扣除一次。
    return wrap_angle(motor.dir * motor.pairs * mechanical - motor.zero);
}

void update_speed(Encoder *enc, uint16_t raw, uint32_t ms)
{
    // 无符号减法可跨越系统计时器回绕点。
    uint32_t dt = ms - enc->time_ms;
    if (!enc->valid || dt > 10) {
        // 首帧或间隔过长时只重建基准，避免把中断期间的位移当作瞬时速度。
        enc->speed = 0.0f;
    } else if (dt == 0) {
        // 同一毫秒内的重复读数不覆盖旧样本，下一帧仍能计算完整位移。
        return;
    } else {
        float speed = count_delta(raw, enc->last) * (TAU_F * 1000.0f / 4096) / dt;
        // 一阶低通，时间常数 20 ms，减小低速时编码器量化造成的速度跳变。
        enc->speed += (speed - enc->speed) * dt / (20.0f + dt);
    }
    enc->last = raw;
    enc->time_ms = ms;
    enc->valid = true;
}

// 逆 Park + 逆 Clarke。theta 是已校准的电角度，不再加减零点。
Duty phase_duty(float ud, float uq, float theta, float bus)
{
    // 以半母线为中点的正弦调制，电压矢量幅值不能超过母线的一半。
    if (!(bus > 0.0f) || !isfinite(bus) || !isfinite(theta) ||
        !isfinite(ud) || !isfinite(uq) || hypotf(ud, uq) > 0.5f * bus)
        return (Duty){0};
    // 逆 Park 将 d/q 轴电压旋转到定子 α/β 轴，同时除以母线电压归一化。
    float s = sinf(theta), c = cosf(theta);
    float alpha = (ud*c - uq*s) / bus;
    float beta  = (ud*s + uq*c) / bus;
    // 逆 Clarke 的系数为 -1/2 和 ±√3/2。三相同加 0.5，不改变线电压。
    return (Duty){0.5f + alpha, 0.5f - 0.5f*alpha + 0.8660254f*beta,
                                0.5f - 0.5f*alpha - 0.8660254f*beta};
}

// 空载沿 +d 轴对齐，定子磁场正转一个电周期后再退回。适用于多对极电机。
bool estimate_alignment(uint16_t start, uint16_t end, uint16_t back, Alignment *motor)
{
    int forward = count_delta(end, start);
    int reverse = count_delta(back, end);
    // 若转子没动或两段同向，扫描失败，不能据此计算方向。
    if (forward * reverse >= 0) return false;
    // 正反各走一电周期。7 对极时平均行程应为 4096 / 7 ≈ 585 个计数。
    float travel = 0.5f * (abs(forward) + abs(reverse));
    int pp = (int)lroundf(4096.0f / travel);
    // 估算值应接近整数，回程终点偏差应小于等于单程的 3%。
    if (pp < 3 || pp > 32 || fabsf(4096.0f / travel - pp) > 0.25f ||
        abs(count_delta(back, start)) > 0.03f * travel) return false;
    int dir = forward > 0 ? 1 : -1;
    // 沿跨零点的短弧取中点。例如 4095 和 1 的中点在 0 附近。
    float midpoint = start + 0.5f * count_delta(back, start);
    *motor = (Alignment){pp, dir, wrap_angle(dir * pp * midpoint * (TAU_F/4096.0f))};
    return true;
}

// 2 ms 周期，先给出保守的试验参数，输出电压上限 1 V。
float speed_pi(float target, float speed, float *integral)
{
    float error = target - speed;
    float p = 0.12f * error;
    // 先试算 Ki × 误差 × 采样周期。饱和时仅允许使输出退回限幅区间的积分。
    float trial_i = *integral + 1.2f * error * 0.002f;
    if ((p + trial_i <= 1.0f || error < 0) && (p + trial_i >= -1.0f || error > 0))
        *integral = fmaxf(-1.0f, fminf(1.0f, trial_i));
    return fmaxf(-1.0f, fminf(1.0f, p + *integral));
}

float position_speed(float position)
{
    // 位置外环用相对位移，目标为 1/36 圈即 10°，将速度给定限制在 ±1 rad/s。
    float target = TAU_F / 36.0f;
    return fmaxf(-1.0f, fminf(1.0f, 6.0f * (target - position)));
}
