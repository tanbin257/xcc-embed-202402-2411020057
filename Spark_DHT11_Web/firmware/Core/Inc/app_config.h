/**
  ******************************************************************************
  * @file    app_config.h
  * @brief   板级与业务常量：FSMC 地址、引脚、周期、缓冲长度、界面颜色。
  *
  * 硬件：星火 STM32F407ZET6 + ILI9341(320x240, FSMC NE4) + 6 位数码管(FSMC NE3)
  *       + 板载 DHT11(PC13) + USART1(PA9/PA10, 板载 USB 串口) + 按键 PE0/PE1/PE2
  *
  * 时钟：HSE 8 MHz → SYSCLK 168 MHz，APB1 42 MHz（TIM 计数时钟 84 MHz）
  *       TIM6 = 84MHz/8400/10000 = 1 Hz（软件时钟 + 采集节拍）
  *       TIM7 = 84MHz/84/1000     = 1 kHz（数码管扫描 + 按键消抖）
  ******************************************************************************
  */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

/* ---------------- FSMC 存储器映射 ---------------- */
#define BUS16(addr)           (*(volatile uint16_t *)(addr))
#define SEG_BASE_ADDR         0x68000000UL              /* NE3：数码管锁存 */
#define LCD_BASE_ADDR         0x6C000000UL              /* NE4：ILI9341   */
#define LCD_CMD_ADDR          (LCD_BASE_ADDR + 0x7EUL)  /* A6=0 → RS=0 */
#define LCD_DATA_ADDR         (LCD_BASE_ADDR + 0x80UL)  /* A6=1 → RS=1 */

/* ---------------- 引脚 ---------------- */
#define DHT_PORT              GPIOC
#define DHT_PIN               GPIO_PIN_13

#define KEY_PORT              GPIOE
#define KEY_HOUR_PIN          GPIO_PIN_0
#define KEY_MIN_PIN           GPIO_PIN_1
#define KEY_SEC_PIN           GPIO_PIN_2
#define KEY_COUNT             3u

/* ---------------- 时间参数 ---------------- */
#define DHT_POWERUP_S         2u      /* 上电至少 2 s 再读 */
#define DHT_INTERVAL_S        2u      /* 两次读取间隔 ≥2 s（TIM6 节拍计数） */
#define DHT_START_LOW_MS      20u     /* 主机拉低 ≥18 ms */
#define DHT_TIMEOUT_US        200u    /* 单个电平最长等待 */

#define ENV_SEQ_MAX           255u    /* ENV 序号 0..255 回绕 */

/* ---------------- 屏幕 ---------------- */
#define LCD_W                 320u
#define LCD_H                 240u

#define COL_WHITE             0xFFFFu
#define COL_BLACK             0x0000u
#define COL_BLUE              0x001Fu
#define COL_RED               0xF800u
#define COL_GREEN             0x07E0u
#define COL_YELLOW            0xFFE0u
#define COL_GREY              0xC618u
#define COL_CYAN              0x07FFu
#define COL_DARK              0x0861u     /* 深色科技风底色 */
#define COL_NAVY              0x10A2u

#ifdef __cplusplus
}
#endif

#endif /* APP_CONFIG_H */
