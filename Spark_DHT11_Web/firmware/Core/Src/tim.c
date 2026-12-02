/**
  ******************************************************************************
  * @file    tim.c
  * @brief   TIM6（1 Hz）与 TIM7（1 kHz）初始化。
  *
  * 时钟链：HSE 8 MHz → PLL(4,168,2,4) → SYSCLK 168 MHz，APB1 42 MHz，
  *         因此 APB1 上的 TIM6/TIM7 计数时钟 = 84 MHz。
  *   TIM6：84 MHz / 8400 = 10 kHz，计 10000 次 = 1 Hz  → 软件时钟走秒 + 采集节拍
  *   TIM7：84 MHz / 84   = 1 MHz， 计 1000  次 = 1 kHz → 数码管扫描 + 按键消抖
  * 两个定时器分工固定，中断内只做极短操作，不阻塞。
  ******************************************************************************
  */
#include "tim.h"
#include "main.h"          /* Error_Handler 声明 */

TIM_HandleTypeDef htim6;
TIM_HandleTypeDef htim7;

static void tim_init_one(TIM_TypeDef *inst, uint32_t psc, uint32_t arr)
{
    TIM_ClockConfigTypeDef  clk = {0};
    TIM_MasterConfigTypeDef mst = {0};
    TIM_HandleTypeDef      *h   = (inst == TIM6) ? &htim6 : &htim7;

    h->Instance               = inst;
    h->Init.Prescaler         = psc;
    h->Init.CounterMode       = TIM_COUNTERMODE_UP;
    h->Init.Period            = arr;
    h->Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    h->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_Base_Init(h) != HAL_OK) {
        Error_Handler();
    }
    clk.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
    if (HAL_TIM_ConfigClockSource(h, &clk) != HAL_OK) {
        Error_Handler();
    }
    mst.MasterOutputTrigger = TIM_TRGO_RESET;
    mst.MasterSlaveMode     = TIM_MASTERSLAVEMODE_DISABLE;
    if (HAL_TIMEx_MasterConfigSynchronization(h, &mst) != HAL_OK) {
        Error_Handler();
    }
}

void MX_TIM6_Init(void)
{
    tim_init_one(TIM6, 8400u - 1u, 10000u - 1u);     /* 1 Hz  */
}

void MX_TIM7_Init(void)
{
    tim_init_one(TIM7, 84u - 1u, 1000u - 1u);        /* 1 kHz */
}

void TIM6_Start(void)
{
    if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) {
        Error_Handler();
    }
}

void TIM7_Start(void)
{
    if (HAL_TIM_Base_Start_IT(&htim7) != HAL_OK) {
        Error_Handler();
    }
}
