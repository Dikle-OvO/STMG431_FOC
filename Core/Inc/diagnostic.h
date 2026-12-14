#pragma once
// 东兴威 C2208-100T，空载、12 V 母线。上电只读，运动必须由串口命令触发。
#ifndef ALIGN_MV
#define ALIGN_MV 1000
#endif
#define BUS_MV 12000
#define MOTOR_PAIRS 7
#if ALIGN_MV < 0 || ALIGN_MV > 1000
#error "Invalid alignment voltage"
#endif
enum { CMD_CAL = 1, CMD_STOP = 2, CMD_VEL = 4, CMD_POS = 8, CMD_ALL = 15 };
