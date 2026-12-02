/**
  ******************************************************************************
  * @file    usart.h
  * @brief   USART1：PA9=TX / PA10=RX，115200 8N1，无硬件流控。
  ******************************************************************************
  */
#ifndef USART_H
#define USART_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

extern UART_HandleTypeDef huart1;

void MX_USART1_UART_Init(void);
void UART_SendByte(uint8_t byte);
void UART_SendString(const char *s);
void UART_StartRx(void);      /* 启动首次接收（之后由回调续订） */

#ifdef __cplusplus
}
#endif

#endif /* USART_H */
