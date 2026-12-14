#pragma once
#define __HAL_TIM_GET_AUTORELOAD(h) 8499
#define TIM_CHANNEL_1 0
#define TIM_CHANNEL_2 1
#define TIM_CHANNEL_3 2
#define SET_BIT(r,b) ((void)0)
#define CLEAR_BIT(r,b) ((void)0)
#define __HAL_TIM_SET_COMPARE(h,c,x) do {ccr[c]=(x);assert(ccr[c]<=8500);} while (0)
