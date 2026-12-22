#ifndef FONTS_LEAN_H
#define FONTS_LEAN_H
#include <stdint.h>
typedef struct { int8_t x0; uint8_t y0, w, h, adv; uint16_t off; } glyph_t;   /* ink box (x0 from the pen, y0 from the cell top), advance, RLE offset */
typedef struct { uint8_t h, asc, capt, caph; const glyph_t *g; const uint8_t *bits; } font_t;   /* capt/caph: ink top / height of '0' */
extern const font_t F_VA, F_VB, F_S, F_CT, F_CV, F_BG, F_SK, F_CW;
#endif
