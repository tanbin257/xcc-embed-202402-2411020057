/**
  ******************************************************************************
  * @file    tim.h
  * @brief   TIM6（1 ms 系统节拍）与 TIM7（数码管扫描）的初始化。
  *
  * 时钟：HSE 8 MHz -> PLL -> SYSCLK 168 MHz，APB1 = 42 MHz，
  *       因此 APB1 上的 TIM6/TIM7 计数时钟 = 84 MHz。
  * 分频：PSC = 84-1 -> 1 MHz（1 us/计数）；ARR = 1000-1 -> 1 kHz 中断。
  ******************************************************************************
  */
#ifndef TIM_H
#define TIM_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

extern TIM_HandleTypeDef htim6;
extern TIM_HandleTypeDef htim7;

void MX_TIM6_Init(void);
void MX_TIM7_Init(void);
void TIM6_Start(void);
void TIM7_Start(void);

#ifdef __cplusplus
}
#endif

#endif /* TIM_H */
