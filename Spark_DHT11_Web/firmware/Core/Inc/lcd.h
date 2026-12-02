/**
  ******************************************************************************
  * @file    bsp_lcd.h
  * @brief   ILI9341(320x240) 最简驱动：初始化、矩形填充、8x16 点阵字符。
  *
  * 说明：本板 LCD 的 RES 与 MCU 的 NRST 共网，故软件里不做硬复位，只做
  *       上电延时 + 软复位命令序列。命令/数据口由 FSMC A6 区分。
  ******************************************************************************
  */
#ifndef LCD_DRIVER_H
#define LCD_DRIVER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void     LCD_Init(void);
void     LCD_Clear(uint16_t color);
void     LCD_FillRect(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
void     LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color);

/* 单字符：scale=1 -> 8x16，scale=2 -> 16x32，scale=3 -> 24x48 */
void     LCD_DrawChar(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale);
void     LCD_DrawString(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale);

/* 定宽文本域：先用背景色填满整块再写字，避免“词变短后残留旧字” */
void     LCD_DrawField(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                       const char *s, uint16_t fg, uint16_t bg, uint8_t scale);

uint16_t LCD_TextWidth(const char *s, uint8_t scale);
uint16_t LCD_TextHeight(uint8_t scale);

#ifdef __cplusplus
}
#endif

#endif /* LCD_DRIVER_H */
