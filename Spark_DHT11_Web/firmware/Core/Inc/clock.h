/**
  ******************************************************************************
  * @file    clock.h
  * @brief   软件时钟（由 TIM6 的 1 Hz 中断推进，基础版不使用 RTC）。
  *
  * 边界（与实验要求一致）：
  *   - 年 2000~2099、月 1~12、日按月份与闰年校验、星期 1~7（周一~周日）；
  *   - 午夜 23:59:59 → 00:00:00 只把时分秒归零，日期与星期保持原值；
  *   - 复位回到编译进去的初值，断电不保持。
  ******************************************************************************
  */
#ifndef CLOCK_H
#define CLOCK_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct {
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  weekday;   /* 1=Mon … 7=Sun */
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
} clock_time_t;

void            Clock_Init(void);
void            Clock_Tick1s(void);                 /* TIM6 中断里调用 */
void            Clock_Get(clock_time_t *out);
uint8_t         Clock_IsValid(uint16_t year, uint8_t month, uint8_t day,
                              uint8_t weekday, uint8_t hour, uint8_t minute,
                              uint8_t second);
uint8_t         Clock_Apply(uint16_t year, uint8_t month, uint8_t day,
                            uint8_t weekday, uint8_t hour, uint8_t minute,
                            uint8_t second);        /* 合法才整组写入 */
uint8_t         Clock_DaysInMonth(uint16_t year, uint8_t month);
void            Clock_Adjust(uint8_t field);        /* 0=时 1=分 2=秒，+1 回绕 */
const char     *Clock_WeekdayName(uint8_t weekday);
uint32_t        Clock_Seq(void);                    /* 变化计数，界面判脏用 */

#ifdef __cplusplus
}
#endif

#endif /* CLOCK_H */
