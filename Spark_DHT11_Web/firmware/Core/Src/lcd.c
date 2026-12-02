/**
  ******************************************************************************
  * @file    bsp_lcd.c
  * @brief   ILI9341 驱动实现（FSMC 16 位并口，横屏 320x240，RGB565）。
  *
  * 关键点：
  *  1) 命令口 / 数据口靠 FSMC_A6 区分：A6=0 写命令，A6=1 传数据；
  *  2) 一次 win_set 之后连续 data() 即可按窗口自增填色，适合流式写入；
  *  3) 全屏填充计数必须用 32 位（320*240=76800 > 65535）。
  ******************************************************************************
  */
#include "lcd.h"
#include "app_config.h"
#include "font8x16.h"

/* ---------------- 底层总线访问 ---------------- */
static void lcd_cmd(uint8_t c)
{
    BUS16(LCD_CMD_ADDR) = (uint16_t)c;
}

static void lcd_data(uint16_t d)
{
    BUS16(LCD_DATA_ADDR) = d;
}

/* ---------------- 面板初始化序列 ---------------- */
typedef struct {
    uint8_t reg;
    uint8_t n;
    uint8_t p[15];
} panel_reg_t;

static const panel_reg_t panel_seq[] = {
    { 0xCF,  3, { 0x00, 0xC1, 0x30 } },
    { 0xED,  4, { 0x64, 0x03, 0x12, 0x81 } },
    { 0xE8,  3, { 0x85, 0x10, 0x7A } },
    { 0xCB,  5, { 0x39, 0x2C, 0x00, 0x34, 0x02 } },
    { 0xF7,  1, { 0x20 } },
    { 0xEA,  2, { 0x00, 0x00 } },
    { 0xC0,  1, { 0x1B } },
    { 0xC1,  1, { 0x01 } },
    { 0xC5,  2, { 0x30, 0x30 } },
    { 0xC7,  1, { 0xB7 } },
    { 0x36,  1, { 0x68 } },                 /* MADCTL: 横屏 320x240 */
    { 0x3A,  1, { 0x55 } },                 /* RGB565 */
    { 0xB1,  2, { 0x00, 0x1A } },
    { 0xB6,  2, { 0x0A, 0xA2 } },
    { 0xF2,  1, { 0x00 } },
    { 0x26,  1, { 0x01 } },
    { 0xE0, 15, { 0x0F, 0x2A, 0x28, 0x08, 0x0E, 0x08, 0x54, 0xA9,
                  0x43, 0x0A, 0x0F, 0x00, 0x00, 0x00, 0x00 } },
    { 0xE1, 15, { 0x00, 0x15, 0x17, 0x07, 0x11, 0x06, 0x2B, 0x56,
                  0x3C, 0x05, 0x10, 0x0F, 0x3F, 0x3F, 0x0F } },
};

void LCD_Init(void)
{
    uint32_t i;
    uint8_t j;

    HAL_Delay(50);                          /* RES 与 NRST 共网，等上电稳定 */

    for (i = 0; i < sizeof(panel_seq) / sizeof(panel_seq[0]); i++) {
        lcd_cmd(panel_seq[i].reg);
        for (j = 0; j < panel_seq[i].n; j++) {
            lcd_data(panel_seq[i].p[j]);
        }
    }

    lcd_cmd(0x11);                          /* Sleep Out */
    HAL_Delay(120);
    lcd_cmd(0x29);                          /* Display On */
}

/* ---------------- 窗口与填充 ---------------- */
static void lcd_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    lcd_cmd(0x2A);
    lcd_data((uint16_t)(x0 >> 8)); lcd_data((uint16_t)(x0 & 0xFF));
    lcd_data((uint16_t)(x1 >> 8)); lcd_data((uint16_t)(x1 & 0xFF));
    lcd_cmd(0x2B);
    lcd_data((uint16_t)(y0 >> 8)); lcd_data((uint16_t)(y0 & 0xFF));
    lcd_data((uint16_t)(y1 >> 8)); lcd_data((uint16_t)(y1 & 0xFF));
    lcd_cmd(0x2C);
}

void LCD_FillRect(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color)
{
    uint32_t n;

    if (x0 >= LCD_W) x0 = LCD_W - 1u;
    if (y0 >= LCD_H) y0 = LCD_H - 1u;
    if (x1 >= LCD_W) x1 = LCD_W - 1u;
    if (y1 >= LCD_H) y1 = LCD_H - 1u;
    if (x0 > x1 || y0 > y1) return;

    lcd_window(x0, y0, x1, y1);
    n = (uint32_t)(x1 - x0 + 1u) * (uint32_t)(y1 - y0 + 1u);   /* 32 位，防溢出 */
    while (n--) {
        lcd_data(color);
    }
}

void LCD_Clear(uint16_t color)
{
    LCD_FillRect(0, 0, (uint16_t)(LCD_W - 1u), (uint16_t)(LCD_H - 1u), color);
}

void LCD_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
    if (x >= LCD_W || y >= LCD_H) return;
    lcd_window(x, y, x, y);
    lcd_data(color);
}

/* ---------------- 文本 ---------------- */
uint16_t LCD_TextWidth(const char *s, uint8_t scale)
{
    uint16_t n = 0;
    while (s != NULL && *s != '\0') { n++; s++; }
    return (uint16_t)(n * FONT8X16_W * scale);
}

uint16_t LCD_TextHeight(uint8_t scale)
{
    return (uint16_t)(FONT8X16_H * scale);
}

void LCD_DrawChar(uint16_t x, uint16_t y, char ch, uint16_t fg, uint16_t bg, uint8_t scale)
{
    const uint8_t *rows;
    uint8_t code = (uint8_t)ch;
    uint8_t py, px, sy, sx;

    if (scale == 0u) scale = 1u;
    if (code < FONT8X16_FIRST || code > FONT8X16_LAST) code = (uint8_t)'?';
    rows = font8x16[code - FONT8X16_FIRST];

    if ((uint32_t)x + FONT8X16_W * scale > LCD_W ||
        (uint32_t)y + FONT8X16_H * scale > LCD_H) {
        return;
    }

    lcd_window(x, y,
               (uint16_t)(x + FONT8X16_W * scale - 1u),
               (uint16_t)(y + FONT8X16_H * scale - 1u));

    for (py = 0; py < FONT8X16_H; py++) {
        uint8_t bits = rows[py];
        for (sy = 0; sy < scale; sy++) {
            for (px = 0; px < FONT8X16_W; px++) {
                uint16_t color = (bits & (uint8_t)(0x80u >> px)) ? fg : bg;
                for (sx = 0; sx < scale; sx++) {
                    lcd_data(color);
                }
            }
        }
    }
}

void LCD_DrawString(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale)
{
    uint16_t cx = x;

    if (s == NULL) return;
    while (*s != '\0') {
        LCD_DrawChar(cx, y, *s, fg, bg, scale);
        cx = (uint16_t)(cx + FONT8X16_W * (scale ? scale : 1u));
        s++;
    }
}

void LCD_DrawField(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                   const char *s, uint16_t fg, uint16_t bg, uint8_t scale)
{
    /* 先整块填背景：文本变短时不会留下旧字符，满足"日期行无旧字残留" */
    LCD_FillRect(x, y, (uint16_t)(x + w - 1u), (uint16_t)(y + h - 1u), bg);
    LCD_DrawString(x, y, s, fg, bg, scale);
}
