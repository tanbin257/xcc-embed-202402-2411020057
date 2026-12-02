/**
  ******************************************************************************
  * @file    stm32f4xx_it.c
  * @brief   中断服务程序。
  *
  * 本工程使用的中断：
  *   SysTick   1 ms  HAL_GetTick（HAL_Delay 的时基）
  *   USART1         收 1 字节 → App_RxByte 入队 → 回调里续订接收（最高优先级）
  *   TIM6_DAC  1 Hz  软件时钟走秒 + 每 2 s 置 DHT11 采集请求
  *   TIM7      1 kHz 数码管扫描 + 按键 1 ms 采样消抖
  * DHT11 用轮询方式读（dht11.c 内部用 DWT 计微秒），因此不占用 EXTI。
  ******************************************************************************
  */
#include "main.h"
#include "stm32f4xx_it.h"
#include "usart.h"
#include "tim.h"

/******************************************************************************/
/*            Cortex-M4 Processor Interruption and Exception Handlers         */
/******************************************************************************/
void NMI_Handler(void)
{
  while (1)
  {
  }
}

/* 故障现场：出错 PC 与 CFSR/HFSR/BFAR/MMFAR 存进全局，烧录后用 mdw 直接读 */
volatile uint32_t g_fault_pc = 0u;
volatile uint32_t g_fault_lr = 0u;
volatile uint32_t g_cfsr     = 0u;
volatile uint32_t g_hfsr     = 0u;
volatile uint32_t g_bfar     = 0u;
volatile uint32_t g_mmfar    = 0u;

void hard_fault_c(uint32_t *frame);

__attribute__((naked)) void HardFault_Handler(void)
{
  __asm volatile(
    "tst lr, #4        \n"
    "ite eq            \n"
    "mrseq r0, msp     \n"
    "mrsne r0, psp     \n"
    "b hard_fault_c    \n");
}

void hard_fault_c(uint32_t *frame)
{
  g_fault_pc = frame[6];      /* 异常栈帧里的 PC = 出错指令地址 */
  g_fault_lr = frame[5];
  g_cfsr     = SCB->CFSR;
  g_hfsr     = SCB->HFSR;
  g_bfar     = SCB->BFAR;
  g_mmfar    = SCB->MMFAR;
  while (1)
  {
  }
}

void MemManage_Handler(void)
{
  while (1)
  {
  }
}

void BusFault_Handler(void)
{
  while (1)
  {
  }
}

void UsageFault_Handler(void)
{
  while (1)
  {
  }
}

void SVC_Handler(void)
{
}

void DebugMon_Handler(void)
{
}

void PendSV_Handler(void)
{
}

void SysTick_Handler(void)
{
  HAL_IncTick();
}

/******************************************************************************/
/* STM32F4xx Peripheral Interrupt Handlers                                    */
/******************************************************************************/

/**
  * @brief  USART1 全局中断：HAL 分发 → RxCpltCallback（见 usart.c）
  */
void USART1_IRQHandler(void)
{
  HAL_UART_IRQHandler(&huart1);
}

/**
  * @brief  TIM6 全局中断：1 Hz 节拍（软件时钟 + 采集请求）
  */
void TIM6_DAC_IRQHandler(void)
{
  HAL_TIM_IRQHandler(&htim6);
}

/**
  * @brief  TIM7 全局中断：1 kHz（数码管扫描 + 按键消抖）
  */
void TIM7_IRQHandler(void)
{
  HAL_TIM_IRQHandler(&htim7);
}
