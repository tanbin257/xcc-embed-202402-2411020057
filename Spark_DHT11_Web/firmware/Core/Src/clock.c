/**
  ******************************************************************************
  * @file    clock.c
  * @brief   软件时钟实现。写时（校时）整组校验通过后一次性生效。
  ******************************************************************************
  */
#include "clock.h"
#include <stddef.h>
#include "stm32f4xx_hal.h"

/* 复位后的初值（与课件示例一致：2026-11-28 星期六 09:41:33） */
#define CLK_INIT_YEAR     2026u
#define CLK_INIT_MONTH    11u
#define CLK_INIT_DAY      28u
#define CLK_INIT_WEEKDAY  6u
#define CLK_INIT_HOUR     9u
#define CLK_INIT_MINUTE   41u
#define CLK_INIT_SECOND   33u

static volatile clock_time_t g_t;
static volatile uint32_t     g_seq = 0u;

static const char *const weekday_name[8] = {
    "?", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"
};

uint8_t Clock_DaysInMonth(uint16_t year, uint8_t month)
{
    static const uint8_t days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    uint8_t d;

    if (month < 1u || month > 12u) {
        return 0u;
    }
    d = days[month - 1u];
    if (month == 2u && ((year % 4u) == 0u) &&
        (((year % 100u) != 0u) || ((year % 400u) == 0u))) {
        d = 29u;
    }
    return d;
}

void Clock_Init(void)
{
    g_t.year    = CLK_INIT_YEAR;
    g_t.month   = CLK_INIT_MONTH;
    g_t.day     = CLK_INIT_DAY;
    g_t.weekday = CLK_INIT_WEEKDAY;
    g_t.hour    = CLK_INIT_HOUR;
    g_t.minute  = CLK_INIT_MINUTE;
    g_t.second  = CLK_INIT_SECOND;
    g_seq++;
}

void Clock_Get(clock_time_t *out)
{
    if (out == NULL) {
        return;
    }
    out->year    = g_t.year;
    out->month   = g_t.month;
    out->day     = g_t.day;
    out->weekday = g_t.weekday;
    out->hour    = g_t.hour;
    out->minute  = g_t.minute;
    out->second  = g_t.second;
}

uint32_t Clock_Seq(void)
{
    return g_seq;
}

uint8_t Clock_IsValid(uint16_t year, uint8_t month, uint8_t day,
                      uint8_t weekday, uint8_t hour, uint8_t minute, uint8_t second)
{
    uint8_t dim;

    if (year < 2000u || year > 2099u)   return 0u;
    if (month < 1u || month > 12u)      return 0u;
    /* 先确认月份合法，再访问每月天数表 */
    dim = Clock_DaysInMonth(year, month);
    if (day < 1u || day > dim)          return 0u;
    /* 星期范围确认后才允许访问名称表 */
    if (weekday < 1u || weekday > 7u)   return 0u;
    if (hour > 23u || minute > 59u || second > 59u) return 0u;
    return 1u;
}

uint8_t Clock_Apply(uint16_t year, uint8_t month, uint8_t day,
                    uint8_t weekday, uint8_t hour, uint8_t minute, uint8_t second)
{
    if (!Clock_IsValid(year, month, day, weekday, hour, minute, second)) {
        return 0u;              /* 非法整组拒绝，原状态不变 */
    }
    __disable_irq();
    g_t.year    = year;
    g_t.month   = month;
    g_t.day     = day;
    g_t.weekday = weekday;
    g_t.hour    = hour;
    g_t.minute  = minute;
    g_t.second  = second;
    g_seq++;
    __enable_irq();
    return 1u;
}

void Clock_Tick1s(void)
{
    if (++g_t.second < 60u) {
        g_seq++;
        return;
    }
    g_t.second = 0u;

    if (++g_t.minute < 60u) {
        g_seq++;
        return;
    }
    g_t.minute = 0u;

    if (++g_t.hour < 24u) {
        g_seq++;
        return;
    }
    g_t.hour = 0u;              /* 午夜：日期与星期保持原值（基础版边界） */
    g_seq++;
}

void Clock_Adjust(uint8_t field)
{
    __disable_irq();
    switch (field) {
    case 0u: g_t.hour   = (uint8_t)((g_t.hour + 1u) % 24u);   break;
    case 1u: g_t.minute = (uint8_t)((g_t.minute + 1u) % 60u); break;
    case 2u: g_t.second = (uint8_t)((g_t.second + 1u) % 60u); break;
    default: break;
    }
    g_seq++;
    __enable_irq();
}

const char *Clock_WeekdayName(uint8_t weekday)
{
    if (weekday < 1u || weekday > 7u) {
        return weekday_name[0];
    }
    return weekday_name[weekday];
}
