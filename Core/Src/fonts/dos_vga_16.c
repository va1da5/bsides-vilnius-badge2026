/**
  * Copyright (c) 2026, BSides Vilnius
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  */

/*******************************************************************************
 * Size: 16 px
 * Bpp: 1
 * Opts: --bpp 1 --size 16 --no-compress --stride 1 --align 1 --font MorePerfectDOSVGA-LT.ttf --range 32-126,176 --format lvgl -o dos_vga_16.c
 ******************************************************************************/

#ifdef __has_include
    #if __has_include("lvgl.h")
        #ifndef LV_LVGL_H_INCLUDE_SIMPLE
            #define LV_LVGL_H_INCLUDE_SIMPLE
        #endif
    #endif
#endif

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
    #include "lvgl.h"
#else
    #include "lvgl/lvgl.h"
#endif



#ifndef DOS_VGA_16
#define DOS_VGA_16 1
#endif

#if DOS_VGA_16

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+0020 " " */
    0x0,

    /* U+0021 "!" */
    0x6f, 0xff, 0x66, 0x60, 0x66,

    /* U+0022 "\"" */
    0xcf, 0x3c, 0xd2,

    /* U+0023 "#" */
    0x6c, 0xdb, 0xfb, 0x66, 0xcd, 0xbf, 0xb6, 0x6c,

    /* U+0024 "$" */
    0x18, 0x31, 0xf6, 0x3c, 0x38, 0x1f, 0x3, 0x7,
    0xf, 0x1b, 0xe1, 0x83, 0x0,

    /* U+0025 "%" */
    0xc3, 0x8c, 0x30, 0xc3, 0xc, 0x31, 0xc3,

    /* U+0026 "&" */
    0x38, 0xd9, 0xb1, 0xc7, 0x7b, 0xb3, 0x66, 0xcc,
    0xec,

    /* U+0027 "'" */
    0x6d, 0xe0,

    /* U+0028 "(" */
    0x36, 0xcc, 0xcc, 0xcc, 0x63,

    /* U+0029 ")" */
    0xc6, 0x33, 0x33, 0x33, 0x6c,

    /* U+002A "*" */
    0x66, 0x3c, 0xff, 0x3c, 0x66,

    /* U+002B "+" */
    0x30, 0xcf, 0xcc, 0x30,

    /* U+002C "," */
    0x6d, 0xe0,

    /* U+002D "-" */
    0xfe,

    /* U+002E "." */
    0xf0,

    /* U+002F "/" */
    0x2, 0xc, 0x30, 0xc3, 0xc, 0x30, 0x40,

    /* U+0030 "0" */
    0x3c, 0x66, 0xc3, 0xc3, 0xdb, 0xdb, 0xc3, 0xc3,
    0x66, 0x3c,

    /* U+0031 "1" */
    0x31, 0xcf, 0xc, 0x30, 0xc3, 0xc, 0x33, 0xf0,

    /* U+0032 "2" */
    0x7d, 0x8c, 0x18, 0x61, 0x86, 0x18, 0x60, 0xc7,
    0xfc,

    /* U+0033 "3" */
    0x7d, 0x8c, 0x18, 0x33, 0xc0, 0xc1, 0x83, 0xc6,
    0xf8,

    /* U+0034 "4" */
    0xc, 0x38, 0xf3, 0x6c, 0xdf, 0xc3, 0x6, 0xc,
    0x3c,

    /* U+0035 "5" */
    0xff, 0x83, 0x6, 0xf, 0xc0, 0xc1, 0x83, 0xc6,
    0xf8,

    /* U+0036 "6" */
    0x38, 0xc3, 0x6, 0xf, 0xd8, 0xf1, 0xe3, 0xc6,
    0xf8,

    /* U+0037 "7" */
    0xff, 0x8c, 0x18, 0x30, 0xc3, 0xc, 0x18, 0x30,
    0x60,

    /* U+0038 "8" */
    0x7d, 0x8f, 0x1e, 0x37, 0xd8, 0xf1, 0xe3, 0xc6,
    0xf8,

    /* U+0039 "9" */
    0x7d, 0x8f, 0x1e, 0x37, 0xe0, 0xc1, 0x83, 0xc,
    0xf0,

    /* U+003A ":" */
    0xf0, 0x3c,

    /* U+003B ";" */
    0x6c, 0x0, 0xde,

    /* U+003C "<" */
    0xc, 0x63, 0x18, 0xc1, 0x83, 0x6, 0xc,

    /* U+003D "=" */
    0xfc, 0x0, 0x3f,

    /* U+003E ">" */
    0xc1, 0x83, 0x6, 0xc, 0x63, 0x18, 0xc0,

    /* U+003F "?" */
    0x7d, 0x8f, 0x18, 0x61, 0x83, 0x6, 0x0, 0x18,
    0x30,

    /* U+0040 "@" */
    0x7d, 0x8f, 0x1e, 0xfd, 0xfb, 0xf7, 0x60, 0x7c,

    /* U+0041 "A" */
    0x10, 0x71, 0xb6, 0x3c, 0x7f, 0xf1, 0xe3, 0xc7,
    0x8c,

    /* U+0042 "B" */
    0xfc, 0xcd, 0x9b, 0x37, 0xcc, 0xd9, 0xb3, 0x67,
    0xf8,

    /* U+0043 "C" */
    0x3c, 0xcf, 0xe, 0xc, 0x18, 0x30, 0x61, 0x66,
    0x78,

    /* U+0044 "D" */
    0xf8, 0xd9, 0x9b, 0x36, 0x6c, 0xd9, 0xb3, 0x6d,
    0xf0,

    /* U+0045 "E" */
    0xfe, 0xcd, 0x8b, 0x47, 0x8d, 0x18, 0x31, 0x67,
    0xfc,

    /* U+0046 "F" */
    0xfe, 0xcd, 0x8b, 0x47, 0x8d, 0x18, 0x30, 0x61,
    0xe0,

    /* U+0047 "G" */
    0x3c, 0xcf, 0xe, 0xc, 0x1b, 0xf1, 0xe3, 0x66,
    0x74,

    /* U+0048 "H" */
    0xc7, 0x8f, 0x1e, 0x3f, 0xf8, 0xf1, 0xe3, 0xc7,
    0x8c,

    /* U+0049 "I" */
    0xf6, 0x66, 0x66, 0x66, 0x6f,

    /* U+004A "J" */
    0x1e, 0x18, 0x30, 0x60, 0xc1, 0xb3, 0x66, 0xcc,
    0xf0,

    /* U+004B "K" */
    0xe6, 0xcd, 0x9b, 0x67, 0x8f, 0x1b, 0x33, 0x67,
    0xcc,

    /* U+004C "L" */
    0xf0, 0xc1, 0x83, 0x6, 0xc, 0x18, 0x31, 0x67,
    0xfc,

    /* U+004D "M" */
    0xc3, 0xe7, 0xff, 0xff, 0xdb, 0xc3, 0xc3, 0xc3,
    0xc3, 0xc3,

    /* U+004E "N" */
    0xc7, 0xcf, 0xdf, 0xfd, 0xf9, 0xf1, 0xe3, 0xc7,
    0x8c,

    /* U+004F "O" */
    0x7d, 0x8f, 0x1e, 0x3c, 0x78, 0xf1, 0xe3, 0xc6,
    0xf8,

    /* U+0050 "P" */
    0xfc, 0xcd, 0x9b, 0x37, 0xcc, 0x18, 0x30, 0x61,
    0xe0,

    /* U+0051 "Q" */
    0x7d, 0x8f, 0x1e, 0x3c, 0x78, 0xf1, 0xeb, 0xde,
    0xf8, 0x30, 0x70,

    /* U+0052 "R" */
    0xfc, 0xcd, 0x9b, 0x37, 0xcd, 0x99, 0xb3, 0x67,
    0xcc,

    /* U+0053 "S" */
    0x7d, 0x8f, 0x1b, 0x3, 0x81, 0x81, 0xe3, 0xc6,
    0xf8,

    /* U+0054 "T" */
    0xff, 0xdb, 0x99, 0x18, 0x18, 0x18, 0x18, 0x18,
    0x18, 0x3c,

    /* U+0055 "U" */
    0xc7, 0x8f, 0x1e, 0x3c, 0x78, 0xf1, 0xe3, 0xc6,
    0xf8,

    /* U+0056 "V" */
    0xc3, 0xc3, 0xc3, 0xc3, 0xc3, 0xc3, 0xc3, 0x66,
    0x3c, 0x18,

    /* U+0057 "W" */
    0xc3, 0xc3, 0xc3, 0xc3, 0xdb, 0xdb, 0xdb, 0xff,
    0xe7, 0x66,

    /* U+0058 "X" */
    0xc3, 0xc3, 0x66, 0x7e, 0x3c, 0x3c, 0x7e, 0x66,
    0xc3, 0xc3,

    /* U+0059 "Y" */
    0xc3, 0xc3, 0xc3, 0x66, 0x3c, 0x18, 0x18, 0x18,
    0x18, 0x3c,

    /* U+005A "Z" */
    0xff, 0xc3, 0x86, 0xc, 0x18, 0x30, 0x60, 0xc1,
    0xc3, 0xff,

    /* U+005B "[" */
    0xfc, 0xcc, 0xcc, 0xcc, 0xcf,

    /* U+005C "\\" */
    0x81, 0x83, 0x83, 0x83, 0x83, 0x83, 0x83, 0x2,

    /* U+005D "]" */
    0xf3, 0x33, 0x33, 0x33, 0x3f,

    /* U+005E "^" */
    0x10, 0x71, 0xb6, 0x30,

    /* U+005F "_" */
    0xff,

    /* U+0060 "`" */
    0xc6, 0x30,

    /* U+0061 "a" */
    0x78, 0x19, 0xf6, 0x6c, 0xd9, 0x9d, 0x80,

    /* U+0062 "b" */
    0xe0, 0xc1, 0x83, 0xc6, 0xcc, 0xd9, 0xb3, 0x66,
    0xf8,

    /* U+0063 "c" */
    0x7d, 0x8f, 0x6, 0xc, 0x18, 0xdf, 0x0,

    /* U+0064 "d" */
    0x1c, 0x18, 0x31, 0xe6, 0xd9, 0xb3, 0x66, 0xcc,
    0xec,

    /* U+0065 "e" */
    0x7d, 0x8f, 0xfe, 0xc, 0x18, 0xdf, 0x0,

    /* U+0066 "f" */
    0x39, 0xb6, 0x58, 0xf1, 0x86, 0x18, 0x63, 0xc0,

    /* U+0067 "g" */
    0x77, 0x9b, 0x36, 0x6c, 0xd9, 0x9f, 0x6, 0xcc,
    0xf0,

    /* U+0068 "h" */
    0xe0, 0xc1, 0x83, 0x67, 0x6c, 0xd9, 0xb3, 0x67,
    0xcc,

    /* U+0069 "i" */
    0x66, 0xe, 0x66, 0x66, 0x6f,

    /* U+006A "j" */
    0xc, 0x30, 0x7, 0xc, 0x30, 0xc3, 0xc, 0x3c,
    0xf3, 0x78,

    /* U+006B "k" */
    0xe0, 0xc1, 0x83, 0x36, 0xcf, 0x1e, 0x36, 0x67,
    0xcc,

    /* U+006C "l" */
    0xe6, 0x66, 0x66, 0x66, 0x6f,

    /* U+006D "m" */
    0xe6, 0xff, 0xdb, 0xdb, 0xdb, 0xdb, 0xc3,

    /* U+006E "n" */
    0xdc, 0xcd, 0x9b, 0x36, 0x6c, 0xd9, 0x80,

    /* U+006F "o" */
    0x7d, 0x8f, 0x1e, 0x3c, 0x78, 0xdf, 0x0,

    /* U+0070 "p" */
    0xdc, 0xcd, 0x9b, 0x36, 0x6c, 0xdf, 0x30, 0x61,
    0xe0,

    /* U+0071 "q" */
    0x77, 0x9b, 0x36, 0x6c, 0xd9, 0x9f, 0x6, 0xc,
    0x3c,

    /* U+0072 "r" */
    0xdc, 0xed, 0x9b, 0x6, 0xc, 0x3c, 0x0,

    /* U+0073 "s" */
    0x7d, 0x8d, 0x81, 0xc0, 0xd8, 0xdf, 0x0,

    /* U+0074 "t" */
    0x10, 0x60, 0xc7, 0xe3, 0x6, 0xc, 0x18, 0x36,
    0x38,

    /* U+0075 "u" */
    0xcd, 0x9b, 0x36, 0x6c, 0xd9, 0x9d, 0x80,

    /* U+0076 "v" */
    0xc3, 0xc3, 0xc3, 0xc3, 0x66, 0x3c, 0x18,

    /* U+0077 "w" */
    0xc3, 0xc3, 0xdb, 0xdb, 0xdb, 0xff, 0x66,

    /* U+0078 "x" */
    0xc3, 0x66, 0x3c, 0x3c, 0x3c, 0x66, 0xc3,

    /* U+0079 "y" */
    0xc7, 0x8f, 0x1e, 0x3c, 0x78, 0xdf, 0x83, 0xd,
    0xf0,

    /* U+007A "z" */
    0xff, 0x98, 0x61, 0x86, 0x18, 0xff, 0x80,

    /* U+007B "{" */
    0x1c, 0xc3, 0xc, 0xe0, 0xc3, 0xc, 0x30, 0x70,

    /* U+007C "|" */
    0xff, 0xff, 0xf0,

    /* U+007D "}" */
    0xe0, 0xc3, 0xc, 0x1c, 0xc3, 0xc, 0x33, 0x80,

    /* U+007E "~" */
    0x77, 0xb8,

    /* U+00B0 "°" */
    0x76, 0xf6, 0xe0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 144, .box_w = 1, .box_h = 1, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 1, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 6, .adv_w = 144, .box_w = 6, .box_h = 4, .ofs_x = 1, .ofs_y = 7},
    {.bitmap_index = 9, .adv_w = 144, .box_w = 7, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 17, .adv_w = 144, .box_w = 7, .box_h = 14, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 30, .adv_w = 144, .box_w = 7, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 37, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 46, .adv_w = 144, .box_w = 3, .box_h = 4, .ofs_x = 1, .ofs_y = 7},
    {.bitmap_index = 48, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 53, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 58, .adv_w = 144, .box_w = 8, .box_h = 5, .ofs_x = 0, .ofs_y = 2},
    {.bitmap_index = 63, .adv_w = 144, .box_w = 6, .box_h = 5, .ofs_x = 1, .ofs_y = 2},
    {.bitmap_index = 67, .adv_w = 144, .box_w = 3, .box_h = 4, .ofs_x = 2, .ofs_y = -1},
    {.bitmap_index = 69, .adv_w = 144, .box_w = 7, .box_h = 1, .ofs_x = 0, .ofs_y = 4},
    {.bitmap_index = 70, .adv_w = 144, .box_w = 2, .box_h = 2, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 71, .adv_w = 144, .box_w = 7, .box_h = 8, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 78, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 88, .adv_w = 144, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 96, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 105, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 114, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 123, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 132, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 141, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 150, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 159, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 168, .adv_w = 144, .box_w = 2, .box_h = 7, .ofs_x = 3, .ofs_y = 1},
    {.bitmap_index = 170, .adv_w = 144, .box_w = 3, .box_h = 8, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 173, .adv_w = 144, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 180, .adv_w = 144, .box_w = 6, .box_h = 4, .ofs_x = 1, .ofs_y = 3},
    {.bitmap_index = 183, .adv_w = 144, .box_w = 6, .box_h = 9, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 190, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 199, .adv_w = 144, .box_w = 7, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 207, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 216, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 225, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 234, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 243, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 252, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 261, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 270, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 279, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 284, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 293, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 302, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 311, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 321, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 330, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 339, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 348, .adv_w = 144, .box_w = 7, .box_h = 12, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 359, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 368, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 377, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 387, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 396, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 406, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 416, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 426, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 436, .adv_w = 144, .box_w = 8, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 446, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 451, .adv_w = 144, .box_w = 7, .box_h = 9, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 459, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 464, .adv_w = 144, .box_w = 7, .box_h = 4, .ofs_x = 0, .ofs_y = 8},
    {.bitmap_index = 468, .adv_w = 144, .box_w = 8, .box_h = 1, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 469, .adv_w = 144, .box_w = 4, .box_h = 3, .ofs_x = 2, .ofs_y = 8},
    {.bitmap_index = 471, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 478, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 487, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 494, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 503, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 510, .adv_w = 144, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 518, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 527, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 536, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 541, .adv_w = 144, .box_w = 6, .box_h = 13, .ofs_x = 1, .ofs_y = -3},
    {.bitmap_index = 551, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 560, .adv_w = 144, .box_w = 4, .box_h = 10, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 565, .adv_w = 144, .box_w = 8, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 572, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 579, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 586, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 595, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 604, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 611, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 618, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 627, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 634, .adv_w = 144, .box_w = 8, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 641, .adv_w = 144, .box_w = 8, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 648, .adv_w = 144, .box_w = 8, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 655, .adv_w = 144, .box_w = 7, .box_h = 10, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 664, .adv_w = 144, .box_w = 7, .box_h = 7, .ofs_x = 0, .ofs_y = 0},
    {.bitmap_index = 671, .adv_w = 144, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 679, .adv_w = 144, .box_w = 2, .box_h = 10, .ofs_x = 3, .ofs_y = 0},
    {.bitmap_index = 682, .adv_w = 144, .box_w = 6, .box_h = 10, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 690, .adv_w = 144, .box_w = 7, .box_h = 2, .ofs_x = 0, .ofs_y = 9},
    {.bitmap_index = 692, .adv_w = 144, .box_w = 5, .box_h = 4, .ofs_x = 1, .ofs_y = 7}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/



/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 32, .range_length = 95, .glyph_id_start = 1,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    },
    {
        .range_start = 176, .range_length = 1, .glyph_id_start = 96,
        .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 2,
    .bpp = 1,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif

};

extern const lv_font_t lv_font_montserrat_16;


/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t dos_vga_16 = {
#else
lv_font_t dos_vga_16 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 15,          /*The maximum line height required by the font*/
    .base_line = 3,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = 0,
    .underline_thickness = 1,
#endif
    .static_bitmap = 0,
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = &lv_font_montserrat_16,
#endif
    .user_data = NULL,
};



#endif /*#if DOS_VGA_16*/
