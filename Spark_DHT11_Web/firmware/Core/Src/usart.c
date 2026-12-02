/**
  ******************************************************************************
  * @file    usart.c
  * @brief   USART1（PA9=TX / PA10=RX，115200 8N1，无流控）与逐字节接收续订。
  *
  * 接收策略：中断里只保存 1 个字节就交回上层（App_RxByte 入队），
  * 然后在回调里立刻重新 HAL_UART_Receive_IT，保证后续字节不丢。
  * 板载 USB 串口桥与 SWD(PA13/PA14) 是两条互不影响的数据通路。
  ******************************************************************************
  */
#include "usart.h"
#include "main.h"
#include "app.h"

UART_HandleTypeDef huart1;

static uint8_t s_rx_byte;

void MX_USART1_UART_Init(void)
{
    huart1.Instance          = USART1;
    huart1.Init.BaudRate     = 115200u;
    huart1.Init.WordLength   = UART_WORDLENGTH_8B;
    huart1.Init.StopBits     = UART_STOPBITS_1;
    huart1.Init.Parity       = UART_PARITY_NONE;
    huart1.Init.Mode         = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&huart1) != HAL_OK) {
        Error_Handler();
    }
}

void UART_SendByte(uint8_t b)
{
    (void)HAL_UART_Transmit(&huart1, &b, 1u, 20u);
}

void UART_SendString(const char *s)
{
    if (s == NULL) {
        return;
    }
    while (*s != '\0') {
        UART_SendByte((uint8_t)*s);
        s++;
    }
}

/* 首次接收必须在 main 里显式启动 */
void UART_StartRx(void)
{
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1u);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1) {
        App_RxByte(s_rx_byte);
        (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1u);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1) {
        __HAL_UART_CLEAR_OREFLAG(huart);        /* 溢出后重新武装，不停在错误态 */
        (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1u);
    }
}
