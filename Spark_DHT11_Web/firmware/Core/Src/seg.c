/**
  ******************************************************************************
  * @file    bsp_seg.c
  * @brief   数码管动态扫描。TIM7 每 1 ms 触发一次，每次只点亮一位，
  *          六位轮换 => 每位刷新率 1000/6 ≈ 166 Hz，肉眼无闪烁。
  *
  * 注意：扫描只写 FSMC 的 NE3 子区，不占用 LCD 的 NE4，也不使用任何阻塞延时，
  *       所以不会影响 LCD 刷新、串口接收与 DHT11 的中断计时。
  ******************************************************************************
  */
#include "seg.h"
#include "app_config.h"

/* 共阳段码：低电平点亮 */
static const uint8_t seg_code[11] = {
    0xC0, 0xF9, 0xA4, 0xB0, 0x99, 0x92, 0x82, 0xF8, 0x80, 0x90,
    0xFF                                   /* index 10 = 空白 */
};

/* 位选码：低电平有效 */
static const uint8_t seg_sel[SEG_DIGITS] = { 0xFE, 0xFD, 0xFB, 0xF7, 0xEF, 0xDF };

static volatile uint8_t seg_buf[SEG_DIGITS] = { 10, 10, 10, 10, 10, 10 };
static volatile uint8_t seg_pos = 0;

void SEG_Write(uint16_t word)
{
    BUS16(SEG_BASE_ADDR) = word;
}

void SEG_AllOff(void)
{
    uint8_t i;
    for (i = 0; i < SEG_DIGITS; i++) {
        SEG_Write((uint16_t)(((uint16_t)seg_sel[i] << 8) | seg_code[SEG_CHAR_BLANK]));
    }
}

void SEG_Init(void)
{
    uint8_t i;
    for (i = 0; i < SEG_DIGITS; i++) {
        seg_buf[i] = SEG_CHAR_BLANK;
    }
    seg_pos = 0;
    SEG_AllOff();
}

void SEG_SetDigits(const uint8_t d[SEG_DIGITS])
{
    uint8_t i;
    for (i = 0; i < SEG_DIGITS; i++) {
        seg_buf[i] = (d[i] > 9u) ? SEG_CHAR_BLANK : d[i];
    }
}

void SEG_SetTime(uint8_t hour, uint8_t minute, uint8_t second)
{
    /* 顺序：时十 时个 分十 分个 秒十 秒个 */
    seg_buf[0] = (uint8_t)(hour / 10u);
    seg_buf[1] = (uint8_t)(hour % 10u);
    seg_buf[2] = (uint8_t)(minute / 10u);
    seg_buf[3] = (uint8_t)(minute % 10u);
    seg_buf[4] = (uint8_t)(second / 10u);
    seg_buf[5] = (uint8_t)(second % 10u);
    if (hour > 23u || minute > 59u || second > 59u) {
        /* 非法值直接灭掉，避免显示乱码 */
        uint8_t i;
        for (i = 0; i < SEG_DIGITS; i++) {
            seg_buf[i] = SEG_CHAR_BLANK;
        }
    }
}

void SEG_ScanISR(void)
{
    uint8_t pos = seg_pos;
    uint8_t val = seg_buf[pos];

    SEG_Write((uint16_t)(((uint16_t)seg_sel[pos] << 8) | seg_code[val]));

    pos++;
    if (pos >= SEG_DIGITS) {
        pos = 0;
    }
    seg_pos = pos;
}
