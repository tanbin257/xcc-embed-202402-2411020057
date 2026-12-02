/**
  ******************************************************************************
  * @file    seg.h
  * @brief   6 位共阳数码管：FSMC NE3 写 16 位（高字节位选、低字节段码）。
  ******************************************************************************
  */
#ifndef SEG_H
#define SEG_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define SEG_DIGITS     6u
#define SEG_CHAR_BLANK 10u

void SEG_Init(void);
void SEG_Write(uint16_t word);
void SEG_SetTime(uint8_t hour, uint8_t minute, uint8_t second);
void SEG_ScanISR(void);          /* TIM7 1 kHz 调用，每次刷新一位 */
void SEG_AllOff(void);

#ifdef __cplusplus
}
#endif

#endif /* SEG_H */
