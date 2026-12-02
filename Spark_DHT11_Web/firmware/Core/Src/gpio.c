/**
  ******************************************************************************
  * @file    gpio.c
  * @brief   应用层 GPIO：按键 PE0/PE1/PE2（上拉输入）、DHT11 PC13（输入，驱动内切换）。
  *
  * FSMC 的数字/控制引脚由 fsmc.c 的 MSP 统一配置；本文件只处理普通 GPIO，
  * 避免与 FSMC 复用功能冲突。
  ******************************************************************************
  */
#include "gpio.h"
#include "app_config.h"

void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  /* 按键：输入 + 上拉，按下为低 */
  GPIO_InitStruct.Pin  = KEY_HOUR_PIN | KEY_MIN_PIN | KEY_SEC_PIN;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(KEY_PORT, &GPIO_InitStruct);

  /* DHT11 数据线：空闲为输入上拉（读取时由 dht11.c 动态切成输出） */
  GPIO_InitStruct.Pin  = DHT_PIN;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(DHT_PORT, &GPIO_InitStruct);
}
