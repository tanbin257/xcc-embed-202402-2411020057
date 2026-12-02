/**
  ******************************************************************************
  * @file    bsp_keys.h
  * @brief   PE0/PE1/PE2 三个板载按键的消抖与事件计数（调时/分/秒）。
  ******************************************************************************
  */
#ifndef KEY_H
#define KEY_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define KEY_HOUR   0u
#define KEY_MIN    1u
#define KEY_SEC    2u

void    Key_Init(void);
void    Key_Scan1ms(void);              /* TIM7 1 kHz 调用：采样 + 消抖 + 计数 */
uint8_t Key_TakePress(uint8_t idx);     /* 取走一次"按下"事件（返回 1 表示有） */

#ifdef __cplusplus
}
#endif

#endif /* KEY_H */
