#ifndef FONT8X16_FONT_H
#define FONT8X16_FONT_H

#include <stdint.h>

#define FONT8X16_FIRST 0x20
#define FONT8X16_LAST  0x7E
#define FONT8X16_W     8
#define FONT8X16_H     16

extern const uint8_t font8x16[FONT8X16_LAST - FONT8X16_FIRST + 1][FONT8X16_H];

#endif /* FONT8X16_FONT_H */
