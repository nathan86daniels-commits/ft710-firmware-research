/* Lean build drawing into the FIRMWARE's own frame buffer (800 px RGB565, 1600 bytes a row). Everything is clipped to
   our panel (y < PANEL_H): we never write outside it. */
#include "gfx.h"
volatile uint16_t *fb;
int gclip = 220;                       /* rows we may write: our panel (198), or 480 for the re-font in GR0 */
void fillr(int x, int y, int w, int h, uint16_t c)
{
    if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
    if (x + w > 800) w = 800 - x; if (y + h > gclip) h = gclip - y;
    for (int j = 0; j < h; j++) { volatile uint16_t *r = fb + (y + j) * 800 + x; for (int i = 0; i < w; i++) r[i] = c; }
}
static inline uint16_t mix(uint16_t b, uint16_t c, int a)   /* a 0..15 */
{
    int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31, cr = c >> 11, cg = (c >> 5) & 63, cb = c & 31;
    return (uint16_t)(((br + (cr - br) * a / 15) << 11) | ((bg + (cg - bg) * a / 15) << 5) | (bb + (cb - bb) * a / 15));
}
void blendr(int x, int y, int w, int h, uint16_t c, int a15)
{
    if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
    if (x + w > 800) w = 800 - x; if (y + h > gclip) h = gclip - y;
    for (int j = 0; j < h; j++) { volatile uint16_t *r = fb + (y + j) * 800 + x; for (int i = 0; i < w; i++) r[i] = mix(r[i], c, a15); }
}
static int glyph(const font_t *f, int ch, int x, int y, uint16_t c)
{
    if (ch < 32 || ch > 126) return 0;
    const glyph_t *gl = &f->g[ch - 32];
    if (gl->w) {                                          /* run-length coded ink box (gen_fonts.py) */
        const uint8_t *s = f->bits + gl->off; int w = gl->w, n = w * gl->h, i = 0, px0 = x + gl->x0, py0 = y + gl->y0;
        int boost = f->caph < 14;                         /* small text: heavier edges - thin strokes go dim on the radio's LCD */
        while (i < n) {
            int b = *s++, k, a;
            if (b < 0x40) { i += b + 1; continue; }
            if (b < 0x80) { k = b - 0x3F; a = 15; } else { k = 1; a = b & 15; if (boost) { a = a * 2; if (a > 15) a = 15; } }
            while (k-- && i < n) {
                int xx = px0 + i % w, yy = py0 + i / w; i++;
                if (yy < 0 || yy >= gclip || xx < 0 || xx >= 800) continue;
                volatile uint16_t *p = fb + yy * 800 + xx; *p = a == 15 ? c : mix(*p, c, a);
            }
        }
    }
    return gl->adv;
}
int text_w(const font_t *f, const char *s) { int w = 0; for (; *s; s++) if (*s >= 32 && *s <= 126) w += f->g[*s - 32].adv; return w; }
/* y = top of the '0' / 'H' ink (cap top) */
int text(const font_t *f, int x, int y, uint16_t c, const char *s) { int x0 = x; y -= f->capt; for (; *s; s++) x += glyph(f, *s, x, y, c); return x - x0; }
int text_c(const font_t *f, int cx, int y, uint16_t c, const char *s) { return text(f, cx - text_w(f, s) / 2, y, c, s); }
int text_r(const font_t *f, int rx, int y, uint16_t c, const char *s) { return text(f, rx - text_w(f, s), y, c, s); }
void button(int x, int y, int w, int h)
{
    fillr(x, y, w, h, RGB(6, 6, 8));                      /* b22: black buttons, as 710 Console's */
    fillr(x, y, w, 1, RGB(58, 60, 64)); fillr(x, y + h - 1, w, 1, RGB(58, 60, 64));
    fillr(x, y, 1, h, RGB(58, 60, 64)); fillr(x + w - 1, y, 1, h, RGB(58, 60, 64));
}
void badge(int x, int y, int w, int h, uint16_t border)
{
    fillr(x, y, w, h, RGB(14, 15, 17)); fillr(x, y, w, 1, border); fillr(x, y + h - 1, w, 1, border); fillr(x, y, 1, h, border); fillr(x + w - 1, y, 1, h, border);
}
void line2(int x0, int y0, int x1, int y1, uint16_t c)       /* 2 px wide, simple DDA */
{
    int dx = x1 - x0, dy = y1 - y0, n = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy);
    if (!n) n = 1;
    for (int k = 0; k <= n; k++) { int x = x0 + dx * k / n, y = y0 + dy * k / n; fillr(x, y, 2, 2, c); }
}
/* the compiler's own calls (array initialisers): our build has no C library */
void *memset(void *d, int c, unsigned n) { uint8_t *p = d; while (n--) *p++ = (uint8_t)c; return d; }
