# 东兴威 C2208-100T 调试实验

本分支基于 `be303b1`，用于 12 V、空载、7 对极、星形绕组的 C2208-100T 和 AS5600 短时电压模式实验。未上板验证，PI 仅为试验初值。无电流采样、硬件看门狗或驱动故障回读。

## 先核对接线

| 接口 | 引脚或要求 |
| --- | --- |
| MCU | STM32G431，外部 8 MHz 晶振，系统时钟 170 MHz |
| TIM3 CH1 / CH2 / CH3 | PC6 / PA4 / PB0，20 kHz，按此顺序接驱动三路 PWM 输入 |
| I2C1 | PA15 SCL、PB7 SDA，确认有上拉，AS5600 地址 0x36 |
| USART1 | PC4 TX 接 USB 串口 RX，PA10 RX 接串口 TX，3.3 V TTL，共地，115200 8N1 |
| 驱动 | 沿用之前已跑通开环的三路 PWM 模式。请按实物核对 MS8313 板的使能、休眠、故障脚和接地。代码没有控制 EN 或 nSLEEP。 |

固定电机底座，取下负载和桨叶，保持外转子可自由转动。使用限流电源并确保能随时切断驱动供电。烧录和手转检查时断开电机功率级供电，保持 MCU 和编码器正常供电，避免经 IO 反灌。若电源共用，应断电后先断开三根电机线再单独做读数检查。不要带电插拔。

上电和试验结束时，程序将三路 PWM 比较值保持为 0。驱动使能时可能形成短路制动，全低不能保证高阻。感到发热、出现猛烈抖动或串口失联就切断功率电源。串口 ! 只能请求软件停止，不能替代硬件断电。

## 按顺序做三次实验

1. [构建固件](#重新构建)并烧录。串口工具选择 ASCII 文本，关闭循环发送，每条命令加回车或换行。静止等待时应每秒约 10 行 OK。手转一圈，raw 在 0 到 4095 之间回绕，travel 的变化约为 ±4096。正反转时 rpm_x10 的符号应相反，静止后接近 0。errors 不应持续增加。手转只能判断传感器计数方向，电机的 DIR 仍需带电标定。
2. 确认手转正常后断电恢复接线，空载供电。发送 CAL。程序把 Ud 逐渐加到 1 V，Uq 保持零，静止对齐后让磁场正转一个电周期再退回，约 3.1 秒后撤掉指令。此过程会动，手离开转子。观察 CAL OK marks=... PP=7 DIR=... zero_mrad=...。正向和返回各约 51.43° 机械角，约 585 个计数。跨零点的差值必须按 4096 回绕。方向正负均可，重新校准时方向应一致，零点按 2π 取模后应接近。例子 marks=4000,489,4000 的正向位移为 585。标定值仅存 RAM，重启、试验异常或读数故障后重新 CAL。
3. 先发 VEL，再单独发 POS，两次之间等到 STOP DONE 并确认转子静止。VEL 在 0.2 秒内把目标提高到 1 rad/s（约 9.55 rpm），全程 2 秒。POS 以收到命令时的位置为起点，目标为相对正向 10°（约 175 mrad），2 秒后结束，不持续锁住。正向由标定后的电机坐标系定义。每次试验开始时速度滤波器和积分器均清零。! 无需换行。不要连续发送命令。

## 如何看日志

| 输出 | 含义和处理 |
| --- | --- |
| OK | deg_x10 和 rpm_x10 各除以 10。待机速度采用编码器原始方向。el_mrad 除以 1000 得校准后的电角度，-1 表示未校准。 |
| FAULT I2C / NO_MAG / WEAK / STRONG | 检查供电、上拉、磁铁方向、同心度及与芯片的间距。 |
| CAL FAIL TRAVEL | 正反方向、估计极对数或返回误差不合格。检查三路 PWM、驱动使能、轴是否受阻和 marks。先排查接线，勿盲目提高电压。 |
| STOP NEED_CAL | 先完成标定。 |
| VEL / POS | pos_mrad 是相对位移，ref_mrad_s 和 vel_mrad_s 是目标和实测角速度，uq_mV 是电压指令。后三者统一采用校准后的方向。 |
| STOP DONE | 两秒试验结束。请看实测值是否跟随，结束消息本身不说明控制精度。 |
| LIMIT / NO_FORWARD_MOTION | 滤波速度超过 4 rad/s、位移超限，或 0.7 秒后净正向位移不足 8 个计数。检查方向、零点、负载及三相接线。 |
| TIMING / ABORT | 任务没赶上 2 ms 节拍，或收到停止命令。检查总线阻塞及任务调度。 |

## 函数作用表

初读时从 [FOCStartTask](Core/App/Tasks/FOCTasks.c) 开始。先沿 `CAL → calibrate → sweep → estimate_alignment` 看零点怎么得到，再沿 `VEL 或 POS → run_trial → trial` 看速度、位置反馈怎么改变 PWM。

| 函数 | 输入与输出 | 作用与关键点 |
| --- | --- | --- |
| [main](Core/Src/main.c)、[MX_FREERTOS_Init](Core/Src/app_freertos.c) | 上电 → 外设、队列、任务 | 三路 PWM 初始比较值为 0，启动前检查任务和队列句柄。 |
| [UART1_Receive_Start、HAL_UART_RxCpltCallback](Core/Src/usart.c) | 串口字节 → 命令队列 | 开启单字节中断接收，每次收完立即重新接收。 |
| [CommandStartTask](Core/App/Tasks/ControlTasks.c) | ASCII 行 → 任务标志 | 解析 CAL、VEL、POS。收到 ! 即请求停止。 |
| [FOCStartTask](Core/App/Tasks/FOCTasks.c) | 任务标志、编码器计数 → 对应试验或待机数据 | 调度标定和闭环试验，传感器异常后清除校准状态。 |
| [AS5600_Read](Core/Src/AS5600.c) | I2C → 状态及 0～4095 计数 | 一次读取 STATUS 和 RAW ANGLE，校验磁场状态。 |
| [calibrate、sweep](Core/App/Tasks/FOCTasks.c) | d 轴电压与磁场角 → 三次计数 | 在对齐、正扫和反扫稳定后各采一次，撤掉电压后再验证结果。 |
| [estimate_alignment](Core/Src/foc.c) | 三次计数 → 极对数、方向、零点 | 校验往返位移。调用方还会检查估算结果是否为 7 对极。 |
| [count_delta](Core/Src/foc.c) | 本次和上次计数 → 有符号位移 | 处理机械角过零，4095 到 0 的差为 +1。 |
| [update_speed](Core/Src/foc.c) | 计数、时间戳 ms → 机械角速度 rad/s | 角度差分后用 20 ms 时间常数做低通滤波。 |
| [run_trial、trial](Core/App/Tasks/FOCTasks.c) | 模式与采样值 → PWM、结束原因 | 每 2 ms 计算一次反馈，正常结束和异常退出均撤销 PWM。 |
| [position_speed](Core/Src/foc.c) | 相对位置 rad → 目标速度 rad/s | 位置外环的比例增益为 6，目标为相对起点 +10°。 |
| [speed_pi](Core/Src/foc.c) | 目标与实测速度 rad/s → Uq 电压 V | Kp 为 0.12，Ki 为 1.2，使用条件积分并限幅至 ±1 V。 |
| [electric_angle、wrap_angle](Core/Src/foc.c) | 原始计数与标定值 → 电角度 rad | 将 DIR × 极对数 × 机械角 − 零点折回一个电周期。零点只扣一次。 |
| [phase_duty](Core/Src/foc.c) | Ud、Uq、母线电压 V 和电角度 rad → 三相占空比 | 逆 Park、逆 Clarke 后加入 50% 中点偏置。标定用 Ud，闭环用 Uq。 |
| [write_pwm](Core/App/Tasks/FOCTasks.c) | 占空比 → TIM3 的 CCR1～CCR3 | 按 ARR + 1 换算比较值，三路在同一更新事件生效。 |
| [send_line](Core/App/Tasks/FOCTasks.c) | 日志长度 → USART1 DMA | 只在上次传输完成后复用缓冲区，控制循环中不等待发送。 |
| [isKeyClicked、StartKeyTask](Core/App/Tasks/KeyTasks.c) | PC13 电平 → LED 队列 | 每 10 ms 采样一次，连续三次按下才触发，不控制电机。 |

### 用两个数检查换相

1. 机械角走一圈时，电角度应回绕 7 次。校准时反过来给定一圈电角度，转子应走 4096 ÷ 7 ≈ 585 个计数。
2. 对齐时把 `marks[0]` 代入 `electric_angle`，结果应接近 0 或 2π。原分支的 `speed_open` 减掉零点后，`setPhaseVoltage` 又加回零点，导致标定值无法改变换相角。

先让速度跟随稳定再看位置。按标称 10.1 Ω 相电阻，静止时 1 V 约对应 0.10 A 相电流峰值，实际受母线电压、驱动压降和反电动势影响。电压限幅不能替代电流保护。把 [diagnostic.h](Core/Inc/diagnostic.h) 里的 `ALIGN_MV` 改成 0 再编译可去掉所有带电试验，只保留采样。

## 重新构建

在工程目录，使用 STM32CubeCLT 的 Arm GCC、CMake、Ninja 执行以下命令。

```powershell
cmake --preset Debug
cmake --build --preset Debug
arm-none-eabi-objcopy -O ihex build/Debug/FOC_Test.elf build/Debug/C2208_G431.hex
```

可把 Debug 改为 Release。若自行运行主机测试，请使用本机 GCC，编译命令如下。

```powershell
gcc -std=gnu11 -Wall -Wextra -Werror -Itests/mocks -ICore/Inc tests/test.c Core/Src/foc.c -lm -o check.exe
.\check.exe
```

测试输入为模拟编码器数据，覆盖正反安装、角度与时钟回绕、校准、闭环执行及多种异常退出。没有模拟电机动力学、实际串口时序和功率级。
