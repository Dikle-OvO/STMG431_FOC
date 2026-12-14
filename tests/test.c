// 主机测试按时间生成编码器读数，只验证控制逻辑，不模拟电机动力学。
#include "../Core/App/Tasks/FOCTasks.c"

static int direction, initial, constant, fault_at, abort_at, mode;
/** @brief 用给定轨迹替代 AS5600，在指定时刻注入通信错误或停止请求。 */
SensorStatus AS5600_Read(uint16_t *raw)
{
    if ((int)tick == fault_at) return SENSOR_BUS;
    if ((int)tick == abort_at) flags |= CMD_STOP;
    float steps = 0;
    if (mode == CMD_CAL) {
        if (tick >= 500 && tick < 1500) steps = (tick-500)*0.585f;
        if (tick >= 1500 && tick < 1800) steps = 585;
        if (tick >= 1800 && tick < 2800) steps = (2800-tick)*0.585f;
    } else if (mode == CMD_VEL) steps = tick*0.65f;
    else if (mode == CMD_POS) steps = fminf(114,tick*0.25f);
    if (constant) steps = 0;
    *raw = (initial + direction*(int)lroundf(steps) + 4096) % 4096;
    return SENSOR_OK;
}
/** @brief 同时检查三路比较值和停止原因，避免只打印停机消息却没有撤压。 */
static void stopped(const char *expected)
{
    assert(!ccr[0] && !ccr[1] && !ccr[2]);
    if (!strstr(last_tx,expected)) fprintf(stderr,"got %s, expected %s\n",last_tx,expected);
    assert(strstr(last_tx,expected));
}
/** @brief 验证自动标定能从模拟行程中恢复转向、极对数和零点。 */
static void align_motor(void)
{
    mode=CMD_CAL; tick=0; constant=0; missed=0; abort_at=fault_at=-1;
    calibrate();
    stopped("CAL OK");
    assert(calibrated && motor.pairs==7 && motor.dir==direction);
    // 用余弦排除相差 π 的反向对齐，单看正弦无法区分 0 和 π。
    assert(cosf(electric_angle(motor,initial)) > 0.99999f);
}

/** @brief 固定转子，检查零点增加 90° 后三相电压矢量是否相应旋转。 */
static void test_zero_offset(void)
{
    Alignment a = {7, -1, 0};
    Duty before = phase_duty(0, 1, electric_angle(a, 0), 12);
    a.zero = TAU_F / 4;
    Duty after = phase_duty(0, 1, electric_angle(a, 0), 12);
    assert(before.b > before.a && before.a > before.c);
    assert(fabsf(after.a - (0.5f + 1.0f/12)) < 1e-6f);
    assert(fabsf(after.b - after.c) < 1e-6f);

    // 两次对齐恰好分布在编码器零点两侧，中点应为 0 而非半圈。
    assert(estimate_alignment(4095, 585, 1, &a));
    assert(a.pairs == 7 && a.dir == 1 && cosf(a.zero) > 0.99999f);
}

int main(void)
{
    test_zero_offset();
    assert(count_delta(0,4095)==1 && count_delta(4095,0)==-1);
    Encoder e={0};
    update_speed(&e,4095,UINT32_MAX-1);
    update_speed(&e,0,0);
    assert(e.speed>0 && e.speed<0.1f);
    update_speed(&e,1000,100);
    assert(e.speed==0);
    Duty d=phase_duty(1,0,0,12);
    assert(d.a>d.b && d.b==d.c);
    d=phase_duty(0,1,0,12);
    assert(d.a==0.5f && d.b>d.a && d.c<d.a);
    assert(phase_duty(0,1,0,0).a==0);
    float integral=0;
    for(int i=0;i<10000;i++) assert(fabsf(speed_pi(2,-5,&integral))<=1);
    assert(integral<0.2f);
    assert(position_speed(0)>0 && position_speed(0.2f)<0);
    // 用两种安装方向分别走完整流程，让校准行程跨越编码器零点。
    for (direction=-1;direction<=1;direction+=2) {
        initial=direction>0 ? 4000 : 100;
        calibrated=false;
        run_trial(CMD_POS); stopped("NEED_CAL");
        align_motor();
        tick=0; mode=CMD_VEL; run_trial(mode); stopped("DONE"); assert(tick==2000);
        tick=0; mode=CMD_POS; run_trial(mode); stopped("DONE"); assert(tick==2000);
        // 给位置环注入持续转动的反馈，超过允许行程后必须停机并撤销标定。
        tick=0; mode=CMD_VEL; run_trial(CMD_POS); stopped("LIMIT"); assert(!calibrated);
        align_motor();
        tick=0; mode=CMD_VEL; abort_at=200; run_trial(mode); stopped("ABORT");
        align_motor();
        tick=0; mode=CMD_POS; fault_at=50; run_trial(mode); stopped("I2C");
        align_motor();
        tick=0; missed=1; run_trial(CMD_VEL); stopped("TIMING");
        align_motor();
        tick=0; constant=1; run_trial(CMD_VEL); stopped("NO_FORWARD_MOTION");
        tick=0; calibrate(); stopped("TRAVEL"); assert(!calibrated);
        tick=0; fault_at=1200; calibrate(); stopped("I2C"); assert(!calibrated);
    }
    puts("PASS angle wrap, polarity, PI bounds, sweep, VEL, POS, stop, I2C, timing and stalled feedback");
}
