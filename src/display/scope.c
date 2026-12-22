/* Our scope (13 Dec), 710 Console's standard scope (fwbuild/scope.c, mod.js C.: Solid spectrum, Red Blue waterfall,
   Ice Glass, frequency strip) in SQ9PD's scope area, y 198-420. The scope line is the firmware's own (0x605C00A0, 850
   bins inverted, bin 424 = the centre). No RAM for a waterfall ring: the screen keeps the history - each frame the
   waterfall is copied from the other (last shown) buffer, one row down when a new line came, and the new row drawn. */
#include "gfx.h"
#define SRC ((volatile uint8_t *)0x605C00A0u)
#define Y0 198
#define HS 88
#define WF0 (Y0 + HS)
#define STRIP 402
#define W 800
extern const uint16_t SC_WF[256], SC_FILL[64], SC_U[1025]; extern const int SC_ICE[3], SC_ADD[3];
static int16_t T[W], L[W]; static uint8_t row[W], lut[256]; static uint16_t hist[256];
int sc_floor8, sc_high8; static int primed, skip = 6, newrow; static unsigned last_sum;
static const int SPANS[10] = { 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000 };
static void take_row(int tx)
{
    unsigned s = 0; for (int x = 25; x < 825; x += 3) s = s * 31 + SRC[x];
    if (s == last_sum) return;
    last_sum = s;
    if (tx) { for (int x = 0; x < W; x++) row[x] = 0; newrow = 1; return; }
    for (int i = 0; i < 256; i++) hist[i] = 0;
    for (int x = 0; x < W; x++) { int v = 255 - SRC[x + 25]; T[x] = (int16_t)(v * 16); hist[v]++; row[x] = (uint8_t)v; }
    if (!primed) for (int x = 0; x < W; x++) L[x] = T[x];
    int q[4] = { 0 }, want[4] = { 159, 399, 639, 795 }, c = 0, k = 0;
    for (int v = 0; v < 256 && k < 4; v++) { c += hist[v]; while (k < 4 && c > want[k]) q[k++] = v; }
    int sig8 = (q[2] - q[0]) * 256 * 1000 / 1683;
    int f8 = (q[1] + q[0]) * 128 + sig8 * 3 / 8, h8 = q[3] * 256;
    if (!primed) { sc_floor8 = f8; sc_high8 = h8; primed = 1; }
    else { sc_floor8 += (f8 - sc_floor8) * 15 / 100; sc_high8 += (h8 - sc_high8) * (h8 > sc_high8 ? 50 : 5) / 100; }
    int range8 = sc_high8 - sc_floor8; if (range8 < 6528) range8 = 6528;
    for (int v = 0; v < 256; v++) {
        int w = (v * 256 - sc_floor8) * 1444 * 4 / range8; if (w < 0) w = 0; if (w > 4096) w = 4096;
        int tt = (w - 492) * 4096 / 1229; if (tt < 0) tt = 0; if (tt > 4096) tt = 4096;
        int sm = tt * tt / 4096 * (3 * 4096 - 2 * tt) / 4096;
        int o = w * (205 + 3891 * sm / 4096) / 4096; if (o > 4096) o = 4096;
        lut[v] = (uint8_t)(o * 255 / 4096);
    }
    for (int x = 0; x < W; x++) row[x] = lut[row[x]];
    if (skip) { skip--; return; }
    newrow = 1;
}
static uint16_t glass(uint16_t v)
{
    int ice = RGB(SC_ICE[0], SC_ICE[1], SC_ICE[2]);
    int br = v >> 11, bg = (v >> 5) & 63, bb = v & 31, cr = ice >> 11, cg = (ice >> 5) & 63, cb = ice & 31;
    int r = br + (cr - br) * 54 / 255 + (SC_ADD[0] >> 3), g = bg + (cg - bg) * 54 / 255 + (SC_ADD[1] >> 2), b = bb + (cb - bb) * 54 / 255 + (SC_ADD[2] >> 3);
    return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
}
static void fmt_hz(int hz, char *o)
{
    char d[12]; int n = 0; if (hz < 0) hz = 0;
    do d[n++] = (char)('0' + hz % 10); while ((hz /= 10) && n < 10);
    while (n < 7) d[n++] = '0';
    int k = 0; for (int i = n - 1; i >= 0; i--) { o[k++] = d[i]; if (i == 6 || i == 3) o[k++] = '.'; } o[k] = 0;
}
static int last_buf = -1; static uint8_t wf_init[2];
void scope_reset(void) { wf_init[0] = wf_init[1] = 0; }
/* f: the buffer being drawn, other: the one on screen; blk: the status block */
void scope_draw(int b, uint32_t f, uint32_t other, const uint8_t *blk, int tx)
{
    take_row(tx);
    volatile uint16_t *d = (volatile uint16_t *)f; const volatile uint16_t *s = (const volatile uint16_t *)other;
    int sc = gclip; gclip = 420;
    int width = (blk[0x1C] << 8) | blk[0x1D]; if (width <= 0 || width > 12000) width = 2400;
    int sp = SPANS[blk[0x10] < 10 ? blk[0x10] : 9], m = blk[0x2C], amfm = (m >= 4 && m <= 7) || m == 10 || m == 11;
    int lsb = !amfm && (m == 0 || m == 2 || m == 8 || m == 12);
    int far = (int)((long long)(300 + width) * 790 / sp);
    int gx0 = lsb ? 399 - far : 399, gx1 = lsb ? 399 : 399 + far;
    if (amfm) { int h = (int)((long long)width / 2 * 790 / sp); gx0 = 399 - h; gx1 = 399 + h; }
    if (gx0 < 0) gx0 = 0; if (gx1 > W) gx1 = W;
    if (!wf_init[b & 1]) {                               /* first frame: no see-through black (key colour) in the waterfall */
        for (int r = WF0; r < STRIP; r++) { volatile uint32_t *dr = (volatile uint32_t *)(d + r * W); for (int i = 0; i < W / 2; i++) dr[i] = 0x00200020u; }
        wf_init[b & 1] = 1; if (last_buf < 0) last_buf = b;
    }
    /* waterfall: bring this buffer up to the one on screen, a row down if a new line came */
    int nr = newrow; newrow = 0;
    if (b == last_buf) {                                 /* drawn twice in a row: it is the newest, shift in place */
        if (nr) for (int r = STRIP - 1; r > WF0; r--) { volatile uint32_t *dr = (volatile uint32_t *)(d + r * W), *sr = (volatile uint32_t *)(d + (r - 1) * W); for (int i = 0; i < W / 2; i++) dr[i] = sr[i]; }
    } else {
        for (int r = STRIP - 1; r >= WF0 + nr; r--) { volatile uint32_t *dr = (volatile uint32_t *)(d + r * W); const volatile uint32_t *sr = (const volatile uint32_t *)(s + (r - nr) * W); for (int i = 0; i < W / 2; i++) { uint32_t v = sr[i]; if (!(v & 0xFFFFu)) v |= 0x20u; if (!(v >> 16)) v |= 0x200000u; dr[i] = v; } }   /* never the see-through black */
    }
    last_buf = b;
    if (nr) { volatile uint16_t *dr = d + WF0 * W; for (int x = 0; x < W; x++) { uint16_t c = SC_WF[row[x]]; if (!c) c = 0x0020; dr[x] = (x >= gx0 && x < gx1) ? glass(c) : c; } }
    /* spectrum */
    fb = d; fillr(0, Y0, W, HS, RGB(0, 0, 0) | 0x0020);
    if (primed) {
        int spanT = sc_high8 - sc_floor8; if (spanT < 11750) spanT = 11750;
        int top = Y0 + 5, base = Y0 + HS - 3;
        for (int x = 0; x < W; x++) {
            L[x] = (int16_t)(L[x] + (T[x] - L[x]) / 3);
            int t = (L[x] * 16 - sc_floor8) * 1444 * 4 / spanT;
            int k = t / 32 + 512; if (k < 0) k = 0; if (k > 1024) k = 1024;
            int crest = base - SC_U[k] * (base - top) / 4096; if (crest < top) crest = top; if (crest > WF0) crest = WF0;
            int g = x >= gx0 && x < gx1;
            for (int y = Y0; y < WF0; y++) { uint16_t c = y >= crest ? SC_FILL[(y - Y0) * 64 / HS] : 0x0020; if (!c) c = 0x0020; d[y * W + x] = g ? glass(c) : c; }
        }
    }
    /* the VFO marker: a small red triangle at the centre */
    for (int j = 0; j < 7; j++) fillr(399 - (6 - j), Y0 + j, 2 * (6 - j) + 1, 1, RGB(0xE2, 0x48, 0x3A));
    /* frequency strip */
    uint32_t cen = 0; for (int i = 0; i < 5; i++) { int x = blk[0x30 + i]; cen = cen * 100 + (uint32_t)((x >> 4) * 10 + (x & 15)); }
    fillr(0, STRIP, W, 18, RGB(5, 5, 5)); fillr(0, STRIP, W, 1, RGB(24, 24, 24));
    for (int k = 0; k <= 5; k++) {
        int fk = (int)cen - sp / 2 + k * (sp / 5), x = 399 + (int)((long long)(fk - (int)cen) * 790 / sp);
        char t[16]; fmt_hz(fk, t); int w = text_w(&F_S, t);
        fillr(x, STRIP, 1, 3, RGB(48, 48, 48));
        text(&F_S, k == 0 ? x + 2 : k == 5 ? x - w - 2 : x - w / 2, STRIP + 5, RGB(0x9A, 0x9A, 0x9A), t);
    }
    fillr(0, STRIP + 18, W, 420 - STRIP - 18, 0x0020);
    gclip = sc;
}
