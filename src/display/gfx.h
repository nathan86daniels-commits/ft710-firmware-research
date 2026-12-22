#ifndef GFX_LEAN_H
#define GFX_LEAN_H
#include <stdint.h>
#define STRIP_DROP 20                                    /* 2D scope: frequency strip and waterfall this much lower than b32's place (spec.c, panel.c) */
#include "fonts_lean.h"
extern int panel_h;                 /* 198, or 158 while the FUNC menu is open (13 Dec) */
#define PANEL_H panel_h
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
extern volatile uint16_t *fb;
extern int gclip;
void fillr(int x, int y, int w, int h, uint16_t c);
void blendr(int x, int y, int w, int h, uint16_t c, int a15);
int text_w(const font_t *f, const char *s);
int text(const font_t *f, int x, int y, uint16_t c, const char *s);
int text_c(const font_t *f, int cx, int y, uint16_t c, const char *s);
int text_r(const font_t *f, int rx, int y, uint16_t c, const char *s);
void button(int x, int y, int w, int h);
void badge(int x, int y, int w, int h, uint16_t border);
void line2(int x0, int y0, int x1, int y1, uint16_t c);
#endif
