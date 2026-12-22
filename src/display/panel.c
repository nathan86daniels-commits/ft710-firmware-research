/* Lean build (13 Dec): our whole top panel (y < 198), SQ9PD's method. The firmware keeps drawing its own panel; every
   sprite / fill / text / filter-graphic copy it makes INSIDE y < 198 on the main screen buffers is skipped (start.S
   hooks call the lean_* deciders below), and we draw ours there instead, straight into its buffer, from the radio's
   data: status block (0x20 frames at 0x2045F8C0), S-meter 0x208085A0, TX meters in block bytes 96-99 (our MAIN).
   We draw when the firmware would draw its meter (every frame, in each of its two alternating buffers): the meter rows
   plus any element whose data changed since it was last drawn IN THAT BUFFER. Anything that lands partly in the panel
   (or while the FUNC menu is open) is let through and makes us redraw everything. No task, no RAM outside the image. */
#include "gfx.h"
#include "dial_face.h"
#define BUILD_NO "44h"
volatile int lean_shot_req;
/* the glass passband on the scope (b18): the VFO column = where the firmware draws its marker (sprite 0x2016E410, 13 px,
   x = column - 6); the band runs from it to the far filter edge. Used by spec.c and the waterfall row copies. */
volatile int gl_mk = 399, gl_x0, gl_x1, sc_left = -1, sc_span;   /* b35: sc_* = the scope window in Hz (spec.c strip labels) */
#define OUR_SCOPE 0                 /* our scope (scope.c): off until it follows FIX / CURSOR */
void scope_draw(int b, uint32_t f, uint32_t other, const uint8_t *blk, int tx);
#define B8(a)   (*(volatile uint8_t *)(a))
#define VDC     0xFCFF7400u
#define REG(o)  (*(volatile uint32_t *)(VDC + (o)))
#define SYS_US  (*(volatile unsigned *)0x20800408u)
#define SNAP    ((const volatile uint8_t *)0x2045F8C0u)
#define NEEDLE  (*(volatile int32_t *)0x20808638u)   /* the firmware meter's own needle, 0..180 (0x20134BDC) */
#define MENU_OPEN (B8(0x20800483u) != 0)   /* STANDALONE: stock's menu-open flag (sim: 0 closed / 1 FUNC open; the main loop skips the scope marker on it). Lean (SQ9PD): 0x204832B9 */
#define BG      RGB(4, 4, 6)
#define INK     RGB(0xFF, 0xFF, 0xFF)
#define GREY    RGB(0x9A, 0x9E, 0xA4)
#define DIM     RGB(0x5C, 0x60, 0x66)
#define TRED    RGB(0xFF, 0x40, 0x00)      /* b35: lighter again (the owner: the reds are dim on the radio LCD); was FF3A28 */
#define GBLUE   RGB(0x30, 0x90, 0xFF)
#define SGRN    RGB(0x3C, 0xCF, 0x7A)

static volatile int att_hit;
static volatile uint8_t wf_low[2];   /* b32: this buffer has waterfall rows at 402-419 (the firmware never draws there: we clean up) */
volatile unsigned strip_fr;          /* lean_frames when the 2D painter last ran in the normal layout (spec.c) */
static uint8_t blk[152];
static uint8_t fw_top[356], fw_bar[356]; static int fw_last_y = 1000, fw_x0, fw_x1, fw_base; static unsigned fw_pics;   /* the firmware's live filter bars (lean_copy) */
                         /* our copy of the status block (0x20 frames with VFO-A non-zero) */
static int have_blk; static unsigned t_first; unsigned lean_frames;
volatile unsigned lean_drawn, lean_skipped, lean_forced;   /* counters (debug) */

static void blk_refresh(void)
{
    static uint8_t a[152];
    if (SNAP[0] != 0x20) return;
    for (int i = 0; i < 151; i++) a[i] = SNAP[1 + i];
    if (SNAP[0] != 0x20) return;
    for (int i = 0; i < 151; i++) if (SNAP[1 + i] != a[i]) return;
    if (!(a[0x31] | a[0x32] | a[0x33])) return;
    for (int i = 0; i < 151; i++) blk[i] = a[i];
    if (!have_blk) { have_blk = 1; t_first = lean_frames; }
}
/* the two main-layer buffers the firmware alternates between (layer 0x900); seeded with the addresses seen in Graham
   NO5IG's simulator, learned from the register as it flips */
static uint32_t mb[2] = { 0x60177000u, 0x605048A0u };
static int fbidx(uint32_t f)
{
    return f == mb[0] ? 0 : f == mb[1] ? 1 : -1;
}
static int started(void) { return have_blk && lean_frames - t_first > 2; }   /* b42 (the owner: SQ9PD's screen showed for seconds at power-on): from the 3rd frame after MAIN's first status block (was 60); panel_draw repaints everything at +60 and +150 in case the firmware's boot drawing lands after us */
/* The firmware's flag at 0x204832B9 is 1 with the FUNC menu open AND for the whole of a transmission (real radio,
   13 Dec: m count +70 per key-up). TX (status block): our panel keeps all 198 rows. FUNC menu (flag, no TX): we keep the
   top 137 (dial + VFOs) and the menu rows below are the firmware's. */
static int txing(void);
#define DY 22                         /* b22: the top panel is 150 tall; ATT row, filter box, spectrum top move down by this */
#define FULL_H 220
#define MENU_H 138
int panel_h = FULL_H;
#define SWR_SCAN 0   /* STANDALONE: no SWR SCAN screen yet (phase 3: our own). Lean: B8(0x20409924u) != 0 */   /* SQ9PD's SWR SCAN screen is open (the byte his own painter tests, 0x20402EF2); the FUNC flag is set then too */
static int menu_mode(void) { return MENU_OPEN && !txing() && !SWR_SCAN; }
static void force_all(void);
/* b35 (16 Dec, the owner): the meters end at the AGC box's right edge (x 437); the VFO block starts at VX; VFO-A higher, its
   badge line right under it, VFO-B and its badges straight after (touch.c has the same numbers) */
#define MW_ 438
#define VX 444
#define YA 3
#define YBA 47
#define YVB 71
#define YBB 103
#define YST 125                  /* b36: the status line (PROC, NB, DNR ...) under VFO-B's badges */
extern volatile int pan_live;
void scope_reset(void);
static void upd_h(void) { int h = menu_mode() ? MENU_H : FULL_H; if (h != panel_h) { panel_h = h; force_all(); if (OUR_SCOPE) scope_reset(); } }
static int panel_on(void) { upd_h(); return started(); }

/* ---- change tracking: per buffer, per element, the signature it was last drawn with ---- */
enum { E_BG, E_MET, E_VA, E_BA, E_VB, E_ST, E_PB, NE };
static uint32_t sig[2][NE]; static uint8_t ok[2][NE];
static const short RECT[NE][4] = { { 0, 0, 800, 150 }, { 0, 0, MW_, 149 }, { MW_, 0, 800 - MW_, YBA - 1 }, { MW_, YBA - 1, 800 - MW_, 23 },
    { MW_, YVB, 800 - MW_, YST - YVB }, { MW_, YST, 800 - MW_, 150 - YST }, { 443, 150, 357, 70 } };
static uint16_t sent[2][NE][12];
/* 12 pixels of each element, remembered after we draw it: if any differs next frame, something else drew there */
static int sentinel(int b, int e, int store)
{
    const short *r = RECT[e]; int k = 0, bad = 0;
    for (int j = 0; j < 3; j++) for (int i = 0; i < 4; i++, k++) {
        int x = r[0] + 3 + (r[2] - 6) * (2 * i + 1) / 8, y = r[1] + 2 + (r[3] - 4) * (2 * j + 1) / 6;
        uint16_t v = fb[y * 800 + x];
        if (store) sent[b][e][k] = v; else if (sent[b][e][k] != v) bad = 1;
    }
    return bad;
}
static void force_all(void) { for (int b = 0; b < 2; b++) for (int e = 0; e < NE; e++) ok[b][e] = 0; lean_forced++; }
static int changed(int b, int e, uint32_t s) { if (ok[b][e] && sig[b][e] == s) return 0; ok[b][e] = 1; sig[b][e] = s; return 1; }

/* ---- data ---- */
static uint32_t bcd(int off, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) { int x = blk[off + i]; v = v * 100 + (x >> 4) * 10 + (x & 15); } return v; }
static uint32_t fA(void) { return bcd(0x30, 5); }
static uint32_t fB(void) { return bcd(0x49, 5); }
static int txing(void) { return have_blk && (blk[7] & 0x20) != 0; }
static const char *const MODES[15] = { "LSB", "USB", "CW-L", "CW-U", "AM", "AM-N", "FM", "FM-N", "DATA-L", "DATA-U", "DATA-FM", "D-FM-N", "RTTY-L", "RTTY-U", "PSK" };
static const char *mname(int m) { return m >= 0 && m < 15 ? MODES[m] : "--"; }
static void put_u(char **o, unsigned v, int digits) { char d[12]; int n = 0; do d[n++] = (char)('0' + v % 10); while ((v /= 10) || n < digits); while (n) *(*o)++ = d[--n]; }

/* ---- the mailbox (MAIN -> DISPLAY, block bytes 101 index / 100 data): only the channel step here ---- */
static int step_byte = -1;
/* TX BPF (fwbuild/grid.c): MAIN's mailbox index 49 = SSB | AM << 3, 50 = DATA; published only when they change */
static int txbpf_sa = -1, txbpf_d = -1;
volatile int mb_set[6] = { -1, -1, -1, -1, -1, -1 };   /* STANDALONE: RF POWER, MIC GAIN, AMC, PROC LEVEL, MIC EQ on, LEVEL (mailbox 51-56) */
static void mailbox_poll(void) { int i = blk[101] & 0x3F, d = blk[100]; if (i == 0) step_byte = d; else if (i == 49) txbpf_sa = d; else if (i == 50) txbpf_d = d;
    else if (i == 57) { extern void lean_sk_cfg(int k, int v); lean_sk_cfg(d >> 4, d & 15); }
    else if (i == 56) { extern volatile int sk_dirty, lv_auto; int a = d >> 7; d &= 127; if (mb_set[5] != d || lv_auto != a) { mb_set[5] = d; lv_auto = a; sk_dirty = 1; } }   /* bit 7: AUTO LEVEL is on, the rest is its trim */
    else if (i >= 51 && i <= 55) { if (mb_set[i - 51] != d) { extern volatile int sk_dirty; mb_set[i - 51] = d; sk_dirty = 1; } }
    /* LANE-SWR begin */ { extern void lean_swr_mailbox(int i, int d); if (i >= 58 && i <= 62) lean_swr_mailbox(i, d); else lean_swr_mailbox(-1, 0); } /* LANE-SWR end */ }
static int tx_bw_hz(void)
{
    static const short TXW[6] = { 3000, 2800, 2600, 2400, 2200, 3950 };
    int m = blk[0x2C], a = m <= 1 ? 1 : (m == 4 || m == 5) ? 2 : (m == 8 || m == 9 || m == 12 || m == 13) ? 3 : 0;
    int v = a == 3 ? txbpf_d : a ? txbpf_sa : -1;
    if (v < 0) return 0;
    v = a == 2 ? (v >> 3) & 7 : v & 7;
    if (a == 1 && v == 6) v = 5;
    return v <= 5 && (v <= 4 || a == 1) ? TXW[v] : 0;
}
/* ---- the meter: 710 Console's big analog dial (mod.js drawDial, fwbuild/meters.c draw_dial) in 440 x 137. The face is
   pre-rendered (gen_dial_face.py) and run-length coded; the needle (AA, with its glow) is drawn on it live. ---- */
static const short CAL_S[][2]   = { {0,-540},{12,-480},{27,-420},{40,-360},{55,-300},{65,-240},{80,-180},{95,-120},{112,-60},{130,0},{150,100},{172,200},{190,300},{220,400},{240,500},{255,600} };
static const short CAL_PO[][2]  = { {0,0},{35,50},{94,250},{147,500},{176,750},{205,1000} };
static const short CAL_SWR[][2] = { {0,100},{26,120},{52,150},{89,200},{126,300},{173,400},{236,500},{255,2500} };
static int interp(const short (*t)[2], int n, int x)
{
    if (x <= t[0][0]) return t[0][1];
    for (int i = 1; i < n; i++) if (x <= t[i][0]) return t[i-1][1] + (t[i][1] - t[i-1][1]) * (x - t[i-1][0]) / (t[i][0] - t[i-1][0]);
    return t[n-1][1];
}
#define NS (int)(sizeof CAL_S / sizeof CAL_S[0])
#define NP (int)(sizeof CAL_PO / sizeof CAL_PO[0])
#define NW (int)(sizeof CAL_SWR / sizeof CAL_SWR[0])
static char *put_str(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *put_int(char *o, int v) { if (v < 0) { *o++ = '-'; v = -v; } put_u(&o, (unsigned)v, 1); *o = 0; return o; }
static inline uint16_t mix8(uint16_t b, uint16_t c, int a)   /* a 0..255 */
{
    int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31, cr = c >> 11, cg = (c >> 5) & 63, cb = c & 31;
    return (uint16_t)(((br + (cr - br) * a / 255) << 11) | ((bg + (cg - bg) * a / 255) << 5) | (bb + (cb - bb) * a / 255));
}
static unsigned isqrt(unsigned v) { unsigned r = 0, b = 1u << 30; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static inline int c255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void line_aa(int x0, int y0, int x1, int y1, int w, uint16_t c, int alpha, int maxy)   /* Q4, butt caps */
{
    int dx = x1 - x0, dy = y1 - y0, len = (int)isqrt((unsigned)(dx * dx + dy * dy)); if (!len) return;
    int hw = w / 2;
    int bx0 = ((x0 < x1 ? x0 : x1) - w - 16) >> 4, bx1 = ((x0 > x1 ? x0 : x1) + w + 16) >> 4, by0 = ((y0 < y1 ? y0 : y1) - w - 16) >> 4, by1 = ((y0 > y1 ? y0 : y1) + w + 16) >> 4;
    if (by0 < 0) by0 = 0; if (by1 >= maxy) by1 = maxy - 1; if (bx0 < 0) bx0 = 0; if (bx1 > DIAL_W - 1) bx1 = DIAL_W - 1;
    for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) {
        int px = (x << 4) + 8 - x0, py = (y << 4) + 8 - y0;
        int along = (px * dx + py * dy) / len, lat = (px * dy - py * dx) / len; if (lat < 0) lat = -lat;
        int a = c255((hw + 8 - lat) * 16) * c255((along + 8) * 16) / 255 * c255((len - along + 8) * 16) / 255 * alpha / 255;
        if (a > 0) { volatile uint16_t *p = fb + y * 800 + x; *p = a >= 255 ? c : mix8(*p, c, a); }
    }
}
static void face(void)
{
    const uint8_t *s = DIAL_RLE; int n = DIAL_W * (DIAL_H < gclip ? DIAL_H : gclip), i = 0;   /* clipped while the FUNC menu is open */
    while (i < n) {
        int b = *s++, k; uint16_t c;
        if (b < 0x80) { k = b + 1; c = BG; }   /* never pure black: that is the see-through key, the firmware's dial is below */ else if (b < 0xC0) { k = 1; c = DIAL_PAL[b & 63]; } else { k = (b & 63) + 2; c = DIAL_PAL[*s++]; }
        while (k-- && i < n) { fb[(i / DIAL_W) * 800 + i % DIAL_W] = c; i++; }
    }
}
static int needle_q = 0;                                  /* Q4 index into DIAL_NDL (half degrees from -45) */
static int dial_target(int tx, int s, int po)
{
    int deg10;
    if (!tx) { int db = interp(CAL_S, NS, s); deg10 = db <= 0 ? db * 5 / 6 : db * 445 / 600; if (deg10 < -450) deg10 = -450; }
    else {
        static const short PO_DEG[][2] = { {0,-447},{50,-385},{100,-322},{250,-199},{500,0},{1000,294},{1500,444} };
        int w = interp(CAL_PO, NP, po); deg10 = w <= 0 ? -450 : interp(PO_DEG, 7, w);
    }
    if (deg10 > 470) deg10 = 470;
    return (deg10 + 450) / 5;
}
/* ---- the bars meter (b26): 710 Console's Console Bars (fwbuild/meters.c, mod.js A.), five 30 px rows in 330 x 150:
   S, PO, SWR, ALC, COMP from the status block (94, 99, 98, 96, 97). A tap on the meter switches dial <-> bars. ---- */
volatile int meter_bars = 1;   /* b44d: bar meters at power-on (the owner); a tap on the meter still switches */
#define Q16 65536
typedef struct { int f; const char *t; } tick_t;
typedef struct { const char *title; int tx, hot; const tick_t *ticks; int nt; int k; } row_t;
static const tick_t T_S[]    = { {12*Q16/255,"1"},{40*Q16/255,"3"},{65*Q16/255,"5"},{95*Q16/255,"7"},{130*Q16/255,"9"},{172*Q16/255,"+20"},{220*Q16/255,"+40"},{Q16,"+60"} };
static const tick_t T_PO[]   = { {0,"0"},{10*Q16/150,"10"},{50*Q16/150,"50"},{100*Q16/150,"100"},{Q16,"150"} };
static const tick_t T_SWR[]  = { {0,"1"},{52*Q16/255,"1.5"},{89*Q16/255,"2"},{126*Q16/255,"3"},{236*Q16/255,"5"},{Q16,"~"} };
static const tick_t T_ALC[]  = { {0,"0"},{Q16/2,"50"},{Q16,"100"} };
static const tick_t T_COMP[] = { {0,"0"},{Q16/3,"10"},{2*Q16/3,"20"},{Q16,"30"} };
static const row_t ROWS[5] = {
    { "S", 0, 130*Q16/255, T_S, 8, 0 }, { "PO", 1, 80*Q16/150, T_PO, 5, 1 }, { "SWR", 1, 89*Q16/255, T_SWR, 6, 2 },
    { "ALC", 1, 3*Q16/4, T_ALC, 3, 3 }, { "COMP", 1, Q16/3, T_COMP, 4, 4 } };
static int mfrac(int k, int r)
{
    switch (k) {
    case 1: { int f = interp(CAL_PO, NP, r) * Q16 / 1500; return f > Q16 ? Q16 : f; }
    case 3: { int n = r * Q16 / 255; return n <= 44 * Q16 / 100 ? n * 72 / 44 : 72 * Q16 / 100 + (n - 44 * Q16 / 100) * 28 / 56; }
    default: return r * Q16 / 255;
    }
}
static void readout(int k, int r, int tx, char *o)
{
    switch (k) {
    case 0: { int db = interp(CAL_S, NS, r); if (db > 0) { o = put_str(o, "S9+"); put_int(o, (db + 5) / 10); }
              else { int s = (db + 540 + 30) / 60; o = put_str(o, "S"); put_int(o, s < 0 ? 0 : s); } return; }
    case 1: o = put_int(o, (interp(CAL_PO, NP, r) + 5) / 10); put_str(o, " W"); return;
    case 2: if (!tx || r <= 0) { put_str(o, "--"); return; }
            { int v = (interp(CAL_SWR, NW, r) + 5) / 10; o = put_int(o, v / 10); *o++ = '.'; o = put_int(o, v % 10); put_str(o, ":1"); } return;
    case 3: o = put_int(o, (mfrac(3, r) * 100 + Q16 / 2) / Q16); put_str(o, "%"); return;
    case 4: o = put_int(o, (r * 30 + 127) / 255); put_str(o, " dB"); return;
    }
}
#define BX 56
#define BW 304
#define NSEG (BW / 4)
#define MBLUE RGB(0x34, 0x80, 0xE7)
static int peak_f[5]; static unsigned peak_t[5];
#define PEAK_HOLD 75
static uint16_t ramp(int p, int hot)
{
    int r0, g0, b0, r1, g1, b1, t;
    if (p < hot) { r0 = 0x18; g0 = 0x4A; b0 = 0x94; r1 = 0x34; g1 = 0x80; b1 = 0xE7; t = p * 256 / hot; }
    else { r0 = 0x34; g0 = 0x80; b0 = 0xE7; r1 = 0x4A; g1 = 0x90; b1 = 0xEE; t = (p - hot) * 256 / (Q16 - hot); }
    return RGB(r0 + (r1 - r0) * t / 256, g0 + (g1 - g0) * t / 256, b0 + (b1 - b0) * t / 256);
}
static inline uint16_t dimc(uint16_t c, int on) { if (on) return c; return (uint16_t)(((c >> 11) * 97 / 255) << 11 | ((((c >> 5) & 63) * 97 / 255) << 5) | ((c & 31) * 97 / 255)); }
static void mrow(const row_t *row, int r, int top, int active, int tx)
{
    int f = mfrac(row->k, r); if (f > Q16) f = Q16;
    int sb = top + 10, ry = top + 13, bar_top = top + 16, base = bar_top + 11;
    text(&F_BG, 4, base - F_BG.caph + 1, dimc(active ? RGB(0xF0, 0xF0, 0xF0) : RGB(0xAA, 0xAA, 0xAA), active), row->title);
    int last_r = -100000;
    for (int i = 0; i < row->nt; i++) {
        const tick_t *t = &row->ticks[i];
        int tw = text_w(&F_S, t->t), x = BX + (int)((long long)t->f * BW / Q16);
        if (x < BX + tw / 2 - 1) x = BX + tw / 2 - 1;
        if (x > BX + BW - tw / 2 + 2) x = BX + BW - tw / 2 + 2;
        if (x - tw / 2 < last_r + 3) continue;
        text(&F_S, x - tw / 2, sb - F_S.caph, dimc(RGB(0x9A, 0x9A, 0x9A), active), t->t); last_r = x + tw / 2;
    }
    int hx = BX + (int)((long long)row->hot * BW / Q16);
    fillr(BX, ry, hx - BX, 1, dimc(RGB(48, 48, 48), active)); fillr(hx, ry, BX + BW - hx, 1, dimc(MBLUE, active));
    int lit = active ? (f * NSEG + Q16 / 2) / Q16 : 0;   /* b44c: an inactive row shows nothing (the owner: SWR kept its last TX reading in RX) */
    if (active && lit > 0) { int lw = lit * 4 - 2; blendr(BX - 3, bar_top - 3, lw + 6, 17, MBLUE, 1); blendr(BX - 1, bar_top - 1, lw + 2, 13, MBLUE, 2); }
    for (int q = 0; q < NSEG; q++)
        fillr(BX + q * 4, bar_top, 2, 11, q < lit ? dimc(ramp((q * 2 + 1) * Q16 / (2 * NSEG), row->hot), active) : dimc(RGB(0x15, 0x15, 0x15), active));
    if (active && peak_f[row->k] > Q16 / 250) { int p = peak_f[row->k] * NSEG / Q16; if (p > NSEG - 1) p = NSEG - 1; fillr(BX + p * 4, bar_top, 2, 11, TRED); }
    char s[16]; readout(row->k, r, tx, s);
    text_r(&F_BG, MW_ - 16, base - F_BG.caph - 2, active ? RGB(0xF0, 0xF0, 0xF0) : RGB(96, 96, 96), s);
}
static void draw_bars(int b)
{
    int tx = txing();
    int v[5] = { tx ? 0 : blk[94], blk[99], blk[98], blk[96], blk[97] };
    uint32_t h = ((uint32_t)tx << 31 | 0x40000000u) ^ (uint32_t)lean_shot_req << 29;
    for (int k = 0; k < 5; k++) {
        int f = mfrac(k, v[k]); if (f > Q16) f = Q16;
        if (f >= peak_f[k] || lean_frames - peak_t[k] > PEAK_HOLD) { peak_f[k] = f; peak_t[k] = lean_frames; }
        h = h * 31 + (uint32_t)v[k]; h = h * 31 + (uint32_t)(peak_f[k] >> 9);
    }
    if (!changed(b, E_MET, h)) return;
    fillr(0, 0, MW_, 150, BG);
    int sp = panel_h < FULL_H ? 26 : 30;                 /* b41: FUNC page (from y 138): rows closer, so COMP ends at 135 above the keys (the owner) */
    for (int i = 0; i < 5; i++) mrow(&ROWS[i], v[i], i * sp, ROWS[i].tx == tx, tx);
    /* b44c: no build tag on screen (the owner: final build, no watermark) */
}
static void draw_dial(int b);
static void draw_meter(int b) { if (meter_bars) draw_bars(b); else draw_dial(b); }
static void draw_dial(int b)
{
    int tx = txing(), s = blk[94], po = blk[99], swr = blk[98];
    int target = dial_target(tx, s, po) << 4;
    needle_q += (target - needle_q) * (target > needle_q ? (tx ? 12 : 8) : (tx ? 3 : 2)) / 16;
    if (needle_q != target && (needle_q - target) * (needle_q - target) < 64) needle_q = target;
    int i = needle_q >> 4; if (i < 0) i = 0; if (i > DIAL_NN - 1) i = DIAL_NN - 1;
    char o[24], *q = o;
    if (tx) { q = put_int(q, (interp(CAL_PO, NP, po) + 5) / 10); q = put_str(q, " W   SWR "); int v = (interp(CAL_SWR, NW, swr) + 5) / 10; q = put_int(q, v / 10); *q++ = '.'; put_int(q, v % 10); }
    else { int db = interp(CAL_S, NS, s); if (db > 0) { q = put_str(q, "S9+"); q = put_int(q, (db + 5) / 10); put_str(q, " dB"); } else { int v = 9 + db / 60; q = put_str(q, "S"); put_int(q, v < 0 ? 0 : v > 9 ? 9 : v); } }
    uint32_t h = (uint32_t)i << 20 ^ (uint32_t)tx << 31 ^ (uint32_t)lean_shot_req << 29; for (char *c = o; *c; c++) h = h * 31 + (uint8_t)*c;
    if (!changed(b, E_MET, h)) return;
    fillr(0, 0, MW_, 150, BG); face();
    line_aa(DIAL_PIV[0], DIAL_PIV[1], DIAL_NDL[i][0], DIAL_NDL[i][1], 96, RGB(255, 64, 0), 100, DIAL_H < gclip ? DIAL_H : gclip);
    line_aa(DIAL_PIV[0], DIAL_PIV[1], DIAL_NDL[i][0], DIAL_NDL[i][1], 50, RGB(255, 64, 0), 255, DIAL_H < gclip ? DIAL_H : gclip);
    text_r(&F_BG, DIAL_W - 4, 4, RGB(0xF0, 0xF0, 0xF0), o);
    /* b44c: no build tag on screen */
}

/* ---- VFO-A / VFO-B (fwbuild/vfo.c, x 0.9 in height): digits right-aligned, tag + badges on the digits' left edge ---- */
static uint16_t fade(uint16_t c, int a) { return mix8(BG, c, a); }   /* the canvas's part alpha over the background */
/* tabular digits (14 Dec): every digit in a cell as wide as the widest one, so the readout does not wobble while tuning */
static int dcell(const font_t *f) { int m = 0; for (int c = '0'; c <= '9'; c++) if (f->g[c - 32].adv > m) m = f->g[c - 32].adv; return m; }
static int tab_w(const font_t *f, const char *s) { int w = 0, d = dcell(f); for (; *s; s++) w += (*s >= '0' && *s <= '9') ? d : f->g[*s - 32].adv; return w; }
static int tab_text(const font_t *f, int x, int y, uint16_t c, const char *s)
{
    int d = dcell(f), x0 = x;
    for (; *s; s++) {
        char t[2] = { *s, 0 };
        if (*s >= '0' && *s <= '9') { text(f, x + (d - f->g[*s - 32].adv) / 2, y, c, t); x += d; }
        else x += text(f, x, y, c, t);
    }
    return x - x0;
}
static int run(const font_t *f, uint32_t hz, int right, int top, uint16_t ink)   /* returns the left x */
{
    char p[5][8], *o; int al[5] = { 255, 107, 255, 107, 255 };   /* b35: the last three digits as bright as the rest (the owner) */
    o = p[0]; put_u(&o, hz / 1000000, 1); *o = 0; p[1][0] = '.'; p[1][1] = 0;
    o = p[2]; put_u(&o, hz / 1000 % 1000, 3); *o = 0; p[3][0] = '.'; p[3][1] = 0;
    o = p[4]; put_u(&o, hz % 1000, 3); *o = 0;
    int w = 0; for (int k = 0; k < 5; k++) w += tab_w(f, p[k]);
    int x = right < 0 ? -right : right - w, x0 = x;              /* b41: right < 0 = left-aligned at -right */
    for (int k = 0; k < 5; k++) x += tab_text(f, x, top, fade(ink, al[k]), p[k]);
    return x0;
}
typedef struct { const char *t; uint16_t c; } piece_t;
static void rrect(int x, int y, int w, int h, uint16_t fillc, uint16_t edge)
{
    fillr(x + 2, y, w - 4, 1, edge); fillr(x + 2, y + h - 1, w - 4, 1, edge); fillr(x, y + 2, 1, h - 4, edge); fillr(x + w - 1, y + 2, 1, h - 4, edge);
    fillr(x + 1, y + 1, 1, 1, edge); fillr(x + w - 2, y + 1, 1, 1, edge); fillr(x + 1, y + h - 2, 1, 1, edge); fillr(x + w - 2, y + h - 2, 1, 1, edge);
    fillr(x + 2, y + 1, w - 4, h - 2, fillc); fillr(x + 1, y + 2, w - 2, h - 4, fillc);
}
#define BH 21
static void badges(int x, int y, const piece_t (*bd)[2], const int *np, int nb)
{
    for (int b = 0; b < nb; b++) {
        int w = 10; for (int p = 0; p < np[b]; p++) w += text_w(&F_BG, bd[b][p].t);
        if (x + w > 798) break;
        rrect(x, y, w + 1, BH, RGB(0x06, 0x06, 0x08), RGB(0x3A, 0x3D, 0x42));
        int tx = x + 5, ty = y + (BH - F_BG.caph) / 2;
        for (int p = 0; p < np[b]; p++) { if (bd[b][p].c == TRED) text(&F_BG, tx + 1, ty, TRED, bd[b][p].t); tx += text(&F_BG, tx, ty, bd[b][p].c, bd[b][p].t); }
        x += w + 4;
    }
}
static int badges_w(const piece_t (*bd)[2], const int *np, int nb)
{
    int t = 0; for (int b = 0; b < nb; b++) { t += 14; for (int p = 0; p < np[b]; p++) t += text_w(&F_BG, bd[b][p].t); }
    return t - 3;
}
/* b32: a line of badges from x, or as far left as it needs to fit (the dial ends at 336) */
static void badge_line(int x, int y, const piece_t (*bd)[2], const int *np, int nb) { int m = 797 - badges_w(bd, np, nb); if (x > m) x = m; badges(x < VX ? VX : x, y, bd, np, nb); }
static int split(void) { return blk[4] & 1; }
static int xa_left = 470, xb_left = 500;
/* b41 (the owner): one left edge for both readouts and all three text lines: where a two-digit-MHz VFO-A starts, so a
   7 MHz VFO-A's first digit sits over a 28 MHz VFO-B's first digit */
static int lead_x(void) { int x = 797 - tab_w(&F_VA, "88.888.888"); return x < VX ? VX : x; }
static void bwtext2(char *o, int w, int sh);
static void bwtext(char *o, int w) { bwtext2(o, w, 0); }
static void bwtext2(char *o, int w, int sh)               /* b41: sh = short units ("3.0k") when the line is too wide */
{
    int d = (w + 50) / 100;
    if (w > 0 && w <= 12000) { if (d >= 100) *o++ = (char)('0' + d / 100); *o++ = (char)('0' + d / 10 % 10); *o++ = '.'; *o++ = (char)('0' + d % 10); put_str(o, sh ? "k" : " kHz"); }
    else put_str(o, "--");
}
static void draw_vfoa(int b)
{
    int tx = txing(), sp = split(), txB = sp && (blk[0x46] & 2);
    int actb = (blk[2] & 0x80) != 0;                     /* VFO-B is the one in use: the radio puts ITS frequency in the first slot (b20) */
    uint32_t f = fA(); if (!changed(b, E_VA, f ^ (uint32_t)(tx | sp << 1 | txB << 2 | actb << 3) << 28)) return;
    uint16_t ink = sp ? (txB ? SGRN : TRED) : INK;
    fillr(MW_, 0, 800 - MW_, YBA - 1, BG);
    xa_left = run(&F_VA, f, -lead_x(), YA, ink);                /* b32: the tag is on the badge line below */
}
static void draw_badges_a(int b)
{
    int actb = (blk[2] & 0x80) != 0;
    int tx = txing(), sp = split(), txB = sp && (blk[0x46] & 2), m = blk[0x2C], w = blk[0x1C] << 8 | blk[0x1D];
    if (!changed(b, E_BA, (uint32_t)(tx | sp << 1 | txB << 2 | actb << 3) << 28 ^ (uint32_t)m << 20 ^ (uint32_t)(w & 0xFFFF) ^ (uint32_t)xa_left << 16 ^ (uint32_t)tx_bw_hz() * 2654435761u)) return;
    fillr(MW_, YBA - 1, 800 - MW_, 23, BG);
    static char bw[16]; bwtext(bw, w);
    piece_t r[5][2]; int nr[5] = { 1, 1, 1, 2, 2 };
    r[0][0].t = actb ? "VFO-B" : "VFO-A"; r[0][0].c = RGB(0xD8, 0xDA, 0xDE);
    if (sp) { r[1][0].t = txB ? "RX" : "TX"; r[1][0].c = txB ? SGRN : TRED; } else { r[1][0].t = tx ? "TX" : "RX"; r[1][0].c = tx ? TRED : GBLUE; }
    r[2][0].t = mname(m); r[2][0].c = GBLUE;
    r[3][0].t = "RX BW "; r[3][0].c = TRED; r[3][1].t = bw; r[3][1].c = RGB(0xF0, 0xF0, 0xF0);
    static char tw[16]; bwtext(tw, tx_bw_hz());
    r[4][0].t = "TX BW "; r[4][0].c = TRED; r[4][1].t = tw; r[4][1].c = RGB(0xF0, 0xF0, 0xF0);
    if (badges_w((const piece_t (*)[2])r, nr, 5) > 797 - xa_left) { bwtext2(bw, w, 1); bwtext2(tw, tx_bw_hz(), 1); }   /* b41: TX BW was dropped (did not fit) */
    badge_line(xa_left, YBA, (const piece_t (*)[2])r, nr, 5);
}
int lean_on_knob(const char *lab); static const char *kb_txt = "LEVEL";                   /* b35: the function on the FUNC knob, as the firmware shows it (was a fixed LEVEL) */
static void draw_vfob(int b)
{
    int sp = split(), txB = sp && (blk[0x46] & 2), m = blk[0x45];
    int actb = (blk[2] & 0x80) != 0;
    uint32_t f = fB(); if (!changed(b, E_VB, f ^ (uint32_t)m << 24 ^ (uint32_t)(sp | txB << 1) << 30 ^ (uint32_t)actb << 23)) return;
    fillr(MW_, YVB, 800 - MW_, YST - YVB, BG);
    uint16_t ink = sp ? (txB ? TRED : SGRN) : INK;
    xb_left = run(&F_VB, f, -lead_x(), YVB + 3, ink);
    rrect(704, YVB + 2, 92, 28, RGB(0x16, 0x10, 0x10), RGB(0x5A, 0x22, 0x1E)); { const font_t *kf = text_w(&F_BG, kb_txt) <= 84 ? &F_BG : &F_SK; int ky = YVB + 2 + (28 - kf->caph) / 2; text_c(kf, 750, ky, TRED, kb_txt); text_c(kf, 751, ky, TRED, kb_txt); }
    uint16_t D = RGB(0x8E, 0x92, 0x98), DV = RGB(0xB8, 0xBC, 0xC2);
    piece_t r[5][2]; int nr[5], k = 0;
    r[k][0].t = actb ? "VFO-A" : "VFO-B"; r[k][0].c = RGB(0xD8, 0xDA, 0xDE); nr[k++] = 1;   /* b32: the tag on the badge line */
    if (sp) { r[k][0].t = txB ? "TX" : "RX"; r[k][0].c = txB ? TRED : SGRN; nr[k++] = 1; }
    r[k][0].t = mname(m); r[k][0].c = D; nr[k++] = 1;
    r[k][0].t = "RX BW "; r[k][0].c = D; r[k][1].t = "--"; r[k][1].c = DV; nr[k++] = 2;
    r[k][0].t = "TX BW "; r[k][0].c = D; r[k][1].t = "--"; r[k][1].c = DV; nr[k++] = 2;
    badge_line(xb_left, YBB, (const piece_t (*)[2])r, nr, k);
}

/* ---- b36 (the owner): the stock status words, on a line under VFO-B's badges (y 125-149), only those that are on. Data: the
   status block, as Yaesu's own indicator routine reads it (stock FUN_20121e88: byte, mask, value); byte 95 radio-proven
   (docs/status-block.md: FINE 01, LOCK 04, NB 08, DNR 10). Colours: white; red for LOCK / TUNE / recording; blue FINE / FAST. ---- */
static const struct { uint8_t off, mask, val, col; char t[6]; } IND[] = {
    { 13, 0x40, 0x40, 0, "PROC" }, { 13, 0x10, 0x10, 0, "MONI" }, { 95, 0x08, 0x08, 0, "NB" }, { 95, 0x10, 0x10, 0, "DNR" },
    { 95, 0x04, 0x04, 1, "LOCK" }, { 95, 3, 1, 2, "FINE" }, { 95, 3, 2, 2, "FAST" }, { 13, 0x04, 0x04, 0, "BK-IN" }, { 13, 0x20, 0x20, 0, "KEYER" },
    { 14, 0x18, 0x08, 1, "TUNE" }, { 14, 0x18, 0x10, 1, "ATAS" }, { 14, 0xC0, 0x40, 1, "REC" }, { 14, 0xC0, 0x80, 0, "MSG" }, { 14, 0xC0, 0xC0, 1, "S.REC" },
    { 14, 3, 1, 0, "ENC" }, { 14, 3, 2, 0, "TSQ" }, { 13, 3, 1, 0, "RPT-" }, { 13, 3, 3, 0, "RPT+" } };
#define NIND (int)(sizeof IND / sizeof IND[0])
static void draw_status(int b)
{
    if (panel_h < FULL_H) { ok[b][E_ST] = 0; return; }      /* FUNC page: it starts at y 138 */
    if (!changed(b, E_ST, (uint32_t)blk[13] | (uint32_t)blk[14] << 8 | (uint32_t)blk[95] << 16 | 1u << 30)) return;
    fillr(MW_, YST, 800 - MW_, 150 - YST, BG);
    piece_t r[NIND][2]; int nr[NIND], k = 0;
    for (int i = 0; i < NIND; i++) if ((blk[IND[i].off] & IND[i].mask) == IND[i].val) {
        r[k][0].t = IND[i].t; r[k][0].c = IND[i].col == 1 ? TRED : IND[i].col == 2 ? GBLUE : RGB(0xD8, 0xDA, 0xDE); nr[k++] = 1;
    }
    if (k) badges(lead_x(), YST + 1, (const piece_t (*)[2])r, nr, k);
}

/* ---- the DSP passband in SQ9PD's filter box (443-800, 128-197): fwbuild/passband.c, with the live signal from the
   firmware's scope line (0x605C00A0, 850 bins, inverted; bin 424 = the centre), auto-ranged like scope.c ---- */
#define SRC ((volatile uint8_t *)0x605C00A0u)
#define PX 443
#define PY 150
#define PW 357
#define PH 70
static int ext;
static int X16(int hz) { return ((PX + 12) << 4) + (int)((long long)(hz + ext) * ((PW - 24) << 4) / (2 * ext)); }
static void draw_pb(int b)
{
    int width = blk[0x1C] << 8 | blk[0x1D], shift = (short)(blk[0x1E] << 8 | blk[0x1F]);
    if (!changed(b, E_PB, (uint32_t)(width & 0xFFFF) << 16 ^ (uint32_t)(shift & 0xFFFF) ^ fw_pics * 2654435761u ^ (uint32_t)txing())) return;
    if (width <= 0 || width > 12000) width = 2400;
    fillr(PX, PY, PW, PH, BG);
    button(PX + 2, PY + 1, PW - 4, PH - 2);
    int top = PY + 10, base = PY + PH - 14;
    int e = (width * 8 / 10 > 2200 ? width * 8 / 10 : 2200) + (shift < 0 ? -shift : shift);
    ext = e < 2500 ? 2500 : e > 7500 ? 7500 : e;
    int lo = -width / 2 + shift, hi = width / 2 + shift, sh = (hi - lo) * 22 / 100, H = base - top - 5;
    int xl = X16(lo), xh = X16(hi), xs1 = X16(lo + sh), xs2 = X16(hi - sh);
    int fb0 = fw_base > 0 ? fw_base : 64, span = fw_x1 - fw_x0;
    for (int x = xl >> 4; x <= (xh >> 4) + 1; x++) {
        int c = (x << 4) + 8, h16;
        if (c <= xl || c >= xh) continue;
        if (c < xs1) h16 = (int)((long long)(c - xl) * (H << 4) / (xs1 - xl)); else if (c > xs2) h16 = (int)((long long)(xh - c) * (H << 4) / (xh - xs2)); else h16 = H << 4;
        int y0 = ((base << 4) - h16) >> 4;
        if (y0 < base) blendr(x, y0, 1, base - y0, RGB(255, 64, 0), 2);
        if (span > 4 && !txing()) {                           /* the firmware's live bars, its passband mapped onto ours */
            int i = fw_x0 + (int)((long long)(c - xl) * span / (xh - xl)); if (i < 0) i = 0; if (i > 355) i = 355;
            int t = fw_bar[i]; if (t == 255) continue;
            int hh = (fb0 - t) * H / 46; if (hh < 0) hh = 0;
            int yt = base - hh; if (yt < y0) yt = y0;
            if (yt < base) { for (int yy = yt; yy < base; yy++) { int g = 150 + 105 * (base - yy) / (hh + 1); fillr(x, yy, 1, 1, RGB(g, g, g)); } }
        }
    }
    uint16_t red = RGB(0xFF, 0x40, 0x00);
    int tq = top + 5;
    line2(xl >> 4, base - 1, xs1 >> 4, tq, red); line2(xs1 >> 4, tq, xs2 >> 4, tq, red); line2(xs2 >> 4, tq, xh >> 4, base - 1, red);
    fillr(xl >> 4, base - 1, (xh >> 4) - (xl >> 4) + 2, 2, red);   /* b25: closed along the bottom; no baseline, ticks or blue line */
}

/* ---- one-line readout of the switch-on conditions (real-radio check, 13 Dec) ---- */
/* screenshots (14 Dec), from the PC only: VFO-B set to 1.234.567 Hz over CAT (tools/shot.py, which puts VFO-B back). start.S shot_hook turns the next status message into MAIN's 0x7A. */
/* b41 (the owner: TX BW shows "--"): MAIN publishes a mailbox value (step, TX BPF ...) only when it changes, so what it sent
   before we read was lost. Ask once for a full re-send ("MB;", our MAIN's amchk.s), as the full build's cmd.c did:
   non-blocking (this is the drawing task): one frame per call, only when the link is free right now; MAIN's commit
   counter (blk[101] >> 6) moving = done; up to 6 tries, 2 s apart; never while transmitting. */
typedef void (*send_fn)(const unsigned char *, int);
#define send_frame ((send_fn)0x201150F8u)
#define LINK  ((volatile unsigned char *)0x20450024u)     /* +6: a frame is waiting for MAIN's ACK */
#define QUEUE ((volatile unsigned char *)0x2045F240u)     /* +4: E0 frames queued behind it */
static int mb_st;                                       /* STANDALONE: shared with sk_cmd_tick (one sender at a time) */
/* 19 Dec (B1, sim): during an SWR scan MAIN sends a status frame every ~35 ms. One of our frames sent into the middle of one
   can put the DISPLAY's receiver out of step: it NAKs everything from then on and the stock firmware restarts the radio -
   that is why STOP "did not stop". So: only in the gap just after a frame from MAIN, or when the line has been quiet. */
volatile unsigned lean_msg_us;                           /* start.S shot_hook: SYS_US at MAIN's last frame */
/* 19 Dec, later (the owner: D-MODE did nothing on the radio): a live radio never stops sending status frames and our drawing can
   run in step with them, so the 6 ms gap may never be hit and the queue waited for ever. The gap is only asked for while an SWR
   scan runs, and there for at most 100 ms per frame: a late STOP is worse than a collision. */
static int link_free(void)
{
    extern int lean_swr_busy(void); static unsigned asked, last; unsigned now = SYS_US, age = now - lean_msg_us;
    if (now - last > 400000u) asked = now;                /* a new wait starts */
    last = now;
    if (LINK[6] || QUEUE[4]) return 0;
    if (lean_swr_busy() && age >= 6000u && age <= 150000u && now - asked < 100000u) return 0;
    asked = now; return 1;
}
int lean_cmd_wait(void);
static void mb_tick(void)
{
    static int tries; static unsigned t, c0; int st = mb_st;
    if (st == 9 || !started()) return;
    if (st == 0) { st = 1; mb_st = 1; t = SYS_US + 6000000u; return; }        /* 6 s after our panel starts (MAIN's quiet boot) */
    if (st == 3) { if ((unsigned)(blk[101] >> 6) != c0) { st = 9; mb_st = 9; return; } if ((int)(SYS_US - t) > 0) { st = 1; mb_st = 1; } return; }
    if ((int)(SYS_US - t) < 0 || txing() || !link_free()) return;
    if (st == 1) {
        if (++tries > 6) { st = 9; mb_st = 9; return; }
        static const unsigned char f[5] = { 0xE0, 0x70, 'M', 'B', ';' };
        c0 = blk[101] >> 6; send_frame(f, 5); st = 2; mb_st = 2;
    } else {
        static const unsigned char f[5] = { 0xE0, 0x7F, 3, 0, 0 };
        send_frame(f, 5); st = 3; mb_st = 3; t = SYS_US + 2000000u;
    }
}

/* STANDALONE: BUTTON SETUP commands to MAIN ("SKkv;", cfg_sa.s): frames E0 70 'S' 'K' k / E0 71 v ';' 0 / E0 7F 5 0 0
   (cmd.s protocol), one command at a time after mb_tick is done; confirmed by MAIN's commit counter (blk[101] >> 6). */
static char skq[16][18]; static volatile int skq_r, skq_w;   /* 19 Dec: up to 12 characters (the scope mode is a 10-character CAT text) */
void lean_sk_cmd(int k, int v)
{
    static const char H[] = "0123456789ABCDEF";
    if (skq_w - skq_r >= 16) return;
    char *c = skq[skq_w & 15]; c[0] = 'S'; c[1] = 'K'; c[2] = H[k & 15]; c[3] = H[v & 15]; c[4] = ';'; c[5] = 0; skq_w++;
}
static void sk_cmd_tick(void)
{
    static int st, tries; static unsigned t, c0; static unsigned char f[5];
    if (mb_st != 9 || skq_r == skq_w) return;
    const char *c = skq[skq_r & 15];
    if (st == 3) {
        if ((unsigned)(blk[101] >> 6) != c0) { skq_r++; st = 0; tries = 0; return; }
        if ((int)(SYS_US - t) > 0) { st = 0; if (++tries > 3) { skq_r++; tries = 0; } }
        return;
    }
    if ((txing() && c[1] != 'W') || !link_free()) return;   /* LANE-SWR: "SW0;" (abort) also goes out while the scan keys TX */
    static int pos; int len = 0; while (c[len]) len++;    /* 19 Dec: any length: 3 characters a frame, 0x70 then 0x71.., 0x7F = commit */
    f[0] = 0xE0;
    if (st == 0) { pos = 0; c0 = blk[101] >> 6; st = 1; }
    if (pos < len) { f[1] = (unsigned char)(0x70 + pos / 3); for (int i = 0; i < 3; i++) f[2 + i] = pos + i < len ? (unsigned char)c[pos + i] : 0; pos += 3; }
    else { f[1] = 0x7F; f[2] = (unsigned char)len; f[3] = 0; f[4] = 0; st = 3; t = SYS_US + 2000000u; }
    send_frame(f, 5);
    if (st == 1 && c[0] == 'S' && c[1] == 'W' && c[2] == '0') { skq_r++; st = 0; tries = 0; }   /* 19 Dec: STOP is this first frame alone (MAIN swre0 acts on it); swr_sa.c repeats it until MAIN reports the end */
}
/* LANE-SWR begin: SWR SCAN commands ("SWd;", MAIN swr_sa.s) through the same queue; VFO-A for its window */
int lean_cmd_wait(void) { return skq_r != skq_w; }        /* a command is still on its way (the D-MODE key shows WAIT) */
void lean_swr_cmd(char d) { if (skq_w - skq_r >= 16) return; char *c = skq[skq_w & 15]; c[0] = 'S'; c[1] = 'W'; c[2] = d; c[3] = ';'; c[4] = 0; c[5] = 0; skq_w++; }
unsigned lean_swr_fa(void) { return fA(); }
void lean_scope_mode(int v)                              /* 19 Dec: D-MODE: "SS06v0000;": 3DSS 0 CENTER 1 CURSOR 2 FIX; 2D 4 / 7 / A; 2D with EXPAND 3 / 6 / 9 (sim, 19 Dec) */
{
    static const char T[] = "SS0600000;", V[] = "0123456789AB"; if (skq_w - skq_r >= 16) return;
    char *c = skq[skq_w & 15]; for (int i = 0; i < 11; i++) c[i] = T[i]; c[4] = V[v < 12 ? v : 4]; skq_w++;
}
/* The FIX window follows the dial in MAIN (main/roll_sa.s). */
__attribute__((aligned(128))) int lean_on_knob(const char *lab) { for (int i = 0; i < 12; i++) { int d = kb_txt[i] ^ lab[i]; if (d) return 0; if (!lab[i]) break; } return 1; }
int lean_proc_on(void) { return (blk[13] & 0x40) != 0; }  /* the PROC indicator bit (IND above) */
int lean_span_i(void) { int si = blk[0x10] & 0x1F; return si < 10 ? si : 7; }
/* LANE-SWR end */
static void shot_tick(void)                             /* only on request: VFO-B set to 1.234.567 Hz over CAT */
{
    static int was_magic;
    int magic = have_blk && (fB() == 1234567u || fA() == 1234567u);   /* either slot: VFO-B active swaps them (b16) */
    if (magic && !was_magic) lean_shot_req = 1;
    was_magic = magic;
}
/* ---- b35: the MULTI panels (OSCILLOSCOPE, AF-FFT) in our theme. The firmware composes them in RAM and copies them to the
   main layer a row at a time (blits / copies, rows 302-403; AF-FFT x 405-795); the frame, grid and axis are on GR0
   (frame sprite 0x2016D320, grey fills). Sim palette: titles 633F (+ blends), settings 3C7C, trace 065F, FFT fill 000F,
   its crest FFFF, grid 632C / 3186. Titles grey, settings white, trace + fill our blue, grid dim. ---- */
static unsigned multi_fr = 0x80000000u;                  /* when the firmware last drew the panel frame (MULTI opening) */
/* b42 (the owner: grey waterfall after a tap on the scope): MULTI was guessed from the waterfall ending at 283, which the
   60-px-spectrum layout (one of the tap layouts) also does -> its waterfall got MULTI's grey. Now the firmware's own
   MULTI flag (0x20800482: 1 on, 0 off; sim-proven over 3 layouts + EXPAND, multiflag.py) */
#define MULTI_FLAG (B8(0x20800482u) != 0)
static int multi_on(void) { return !MENU_OPEN && (MULTI_FLAG || lean_frames - multi_fr < 30); }
static uint16_t mgrey(int l) { if (l > 255) l = 255; return RGB(l, l, l + (l < 250 ? 2 : 0)); }
static uint16_t mcol_main(uint16_t v, int x, int y)
{
    if (x >= 405 && x < 796 && y >= 365 && y < 404) { extern uint16_t lean_afcol(uint16_t); return lean_afcol(v); }   /* the AF-FFT's waterfall */
    if (v == 0) return v;
    int r = (v >> 11) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, b = (v & 31) * 255 / 31;
    if (v == 0x000F) { int t = (y - 325) * 256 / 78; if (t < 0) t = 0; if (t > 256) t = 256; return RGB(0x34 - 0x22 * t / 256, 0x80 - 0x50 * t / 256, 0xE7 - 0x7A * t / 256); }   /* the FFT fill: our blue, darker down */
    if (v == 0xFFFF) return x >= 405 && y >= 325 ? RGB(0x8F, 0xBF, 0xF5) : v;       /* the FFT crest: light blue */
    if (r < 40 && g > 120 && b > 180) return RGB(0x4A * b / 255, 0x90 * b / 255, 0xEE * b / 255);   /* the scope trace (cyan) */
    if (b > r + 50 && g > r + 40) return mgrey(b * 255 / 230);                        /* settings (10ms/Div, 10dB): white */
    if (b > r + 50) return mgrey(b * 0xAA / 255);                                      /* titles: grey */
    if (v == 0x632Cu) return 0x2945u; if (v == 0x3186u) return 0x18C3u;
    return v;
}
static uint16_t mcol_gr0(uint16_t v)                     /* GR0: grid / frame greys, the headings (titles grey, settings white); white axis text stays */
{
    if (v == 0x632Cu) return 0x2945u; if (v == 0x3186u) return 0x18C3u;
    int r = (v >> 11) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, b = (v & 31) * 255 / 31;
    if (b > r + 50 && g > r + 40) return mgrey(b * 255 / 230);
    if (b > r + 50) return mgrey(b * 0xAA / 255);
    return v;                                             /* idempotent: greys never match again */
}
static volatile int gr0_panels;                           /* the panel frame was drawn on GR0: recolour its band once */
static void multi_copy(volatile uint16_t *d, const volatile uint16_t *s, int x, int y, int w) { for (int i = 0; i < w; i++) d[i] = mcol_main(s[i], x + i, y); }
extern volatile int exp_on; extern volatile unsigned exp_fr;   /* b35: EXPAND in use (spec.c) */
/* TEST BUILD (19 Dec, touch fix): the last press for ~5 s at the top of the scope: where the firmware says the finger was (SCREEN),
   the key code it became (KEY; 1FF = ours, nothing, or the same press again), LOOK = look-ups (touch.c tv_n), SKIP = look-ups
   ignored as the same press, UPS / DOWNS = stock's own counters of pen lifts (touch_up calls, byte 0x20808BF0) and accepted
   readings (touch_down calls, byte 0x20808BEF); both count 0-255 and wrap. N clean taps = UPS and DOWNS up by N. Set to 0 for a release. */
#define TOUCH_VIEW 0
static void touch_view(uint32_t f)
{
#if TOUCH_VIEW
    extern volatile int tv_x, tv_y, lean_tc, tv_n, tv_skip; extern volatile unsigned tv_fr; static int wipe;
    if (MENU_OPEN || panel_h < FULL_H) return;
    if (lean_frames - tv_fr > 150) { if (wipe > 0) { wipe--; volatile uint16_t *p = (volatile uint16_t *)f + 224 * 800; for (int i = 0; i < 18 * 800; i++) p[i] = 0; } return; }
    wipe = 2;
    volatile uint16_t *sv = fb; int sc = gclip; fb = (volatile uint16_t *)f; gclip = 480;
    fillr(0, 224, 800, 18, RGB(4, 4, 6));
    int v[7] = { tv_x, tv_y, lean_tc, tv_n % 1000, tv_skip % 1000, B8(0x20808BF0u), B8(0x20808BEFu) }; static const short X[7] = { 85, 130, 235, 360, 480, 595, 735 };
    text(&F_SK, 10, 226, RGB(255, 64, 0), "SCREEN"); text(&F_SK, 190, 226, RGB(255, 64, 0), "KEY"); text(&F_SK, 300, 226, RGB(255, 64, 0), "LOOK");
    text(&F_SK, 420, 226, RGB(255, 64, 0), "SKIP"); text(&F_SK, 545, 226, RGB(255, 64, 0), "UPS"); text(&F_SK, 650, 226, RGB(255, 64, 0), "DOWNS");
    for (int i = 0; i < 7; i++) {
        char t[8]; int n = 0, b = i == 2 ? 16 : 10; unsigned u = (unsigned)v[i] & 0xFFFF; char r[8]; int k = 0;
        do { int d = (int)(u % (unsigned)b); r[k++] = (char)(d < 10 ? '0' + d : 'A' + d - 10); u /= (unsigned)b; } while (u && k < 6);
        while (k) t[n++] = r[--k]; t[n] = 0; text(&F_SK, X[i], 226, 0xFFFF, t);
    }
    fb = sv; gclip = sc;
#endif
}
void panel_draw(uint32_t f)
{
    blk_refresh();
    int b = fbidx(f);
    if (b < 0) return;
    if (!panel_on()) { pan_live = 0; return; }
    mailbox_poll(); shot_tick(); mb_tick(); sk_cmd_tick();
    { static int rp; unsigned age = lean_frames - t_first; extern volatile int att_dirty; if ((rp == 0 && age >= 60) || (rp == 1 && age >= 150)) { rp++; force_all(); att_dirty = 1; } }
    { extern volatile int strip_on; if (strip_on && lean_frames - strip_fr > 8) strip_on = 0;   /* b32: 2D scope gone (3DSS, menu, scan): rows 402-419 see-through again */
      if (!strip_on && wf_low[b] && !MENU_OPEN) {   /* b35: not under the FUNC page: the hole showed the firmware's scale labels on GR0 */
        volatile uint16_t *p = (volatile uint16_t *)f + 402 * 800; for (int i = 0; i < 18 * 800; i++) p[i] = 0; wf_low[b] = 0; } }
    { extern volatile int att_dirty; if (att_hit && SWR_SCAN) { att_hit = 0; att_dirty = 1; } }   /* b31 */
    { static int att_done; extern void lean_att_redraw(void); extern volatile int att_dirty; if (!att_done || (att_dirty && panel_h == FULL_H)) { att_done = 1; att_dirty = 0; lean_att_redraw(); } }   /* repair the moved ATT row after the boot-time scope background */
    {   static const int SPN[10] = { 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000 };
        int width = blk[0x1C] << 8 | blk[0x1D], m = blk[0x2C], si = blk[0x10] & 0x1F, sp = SPN[si < 10 ? si : 7];   /* the firmware masks it the same way (FUN_2012cxxx: & 0x1f); upper bits are flags on the radio */
        if (width <= 0 || width > 12000) width = 2400;
        { int o = B8(0x208004D1u) ? 128 : 124, hz = (blk[o] & 15) << 24 | blk[o + 1] << 16 | blk[o + 2] << 8 | blk[o + 3];   /* b35: the scope window, FIX: its left edge, else its centre */
          sc_left = hz ? (o == 124 ? hz - sp / 2 : hz) : -1; sc_span = sp; }
        int amfm = (m >= 4 && m <= 7) || m == 10 || m == 11, lsb = !amfm && (m == 0 || m == 2 || m == 8 || m == 12);
        {   /* 19 Dec (the owner: in CURSOR the filter shape stayed in the middle): the firmware only draws its marker sprite with
               MARKER on and the VFO in view, so take the place from the same two numbers it uses: blk[120] the receive
               frequency, the window above. Its own formula (0x20124150): x = 4 + (f - left) * 791 / span */
            int vf = (blk[120] & 15) << 24 | blk[121] << 16 | blk[122] << 8 | blk[123];
            if (vf && sc_left >= 0) { long long q = (long long)(vf - sc_left) * 791 / sp; gl_mk = q < -2000 ? -2000 : q > 3000 ? 3000 : 4 + (int)q; }
        }
        { static int si0 = -1; extern volatile int sk_dirty; if (si != si0) { si0 = si; sk_dirty = 1; } }   /* the SPAN soft key's value */
        int far = (int)((long long)(300 + width) * 800 / sp), half = (int)((long long)width * 400 / sp), a, z;
        if (amfm) { a = gl_mk - half; z = gl_mk + half + 1; } else if (lsb) { a = gl_mk - far; z = gl_mk + 1; } else { a = gl_mk; z = gl_mk + far + 1; }
        if (z - a < 3) z = a + 3;
        if (a < 0) a = 0; if (a > 800) a = 800; if (z > 800) z = 800; if (z < a) z = a;   /* out of view: nothing */
        if (z > 796 && a < 796) z = 796;
        gl_x0 = a; gl_x1 = z;   /* b44: kept on TX too (the owner: the passband vanished on PTT; it should stay and fill) */
    }
    fb = (volatile uint16_t *)f; gclip = panel_h;
    if (changed(b, E_BG, 1)) { fillr(0, 0, 800, 150, BG); for (int e = E_MET; e < NE; e++) ok[b][e] = 0; }
    {   extern volatile int att_dirty; static int was[2];   /* b35: EXPAND (spec.c) */
        if (exp_on && lean_frames - exp_fr > 8) exp_on = 0;
        if (was[b] && !exp_on) { volatile uint16_t *p = (volatile uint16_t *)f; for (int r = 150; r < FULL_H; r++) for (int x = 0; x < 443; x++) p[r * 800 + x] = 0; ok[b][E_PB] = 0; att_dirty = 1; }   /* the ATT row shows again */
        was[b] = exp_on; }
    if (multi_on()) {                                     /* b35: MULTI panels in our theme (see mcol_main) */
        volatile uint16_t *p = (volatile uint16_t *)0x600BB800u, *m = (volatile uint16_t *)f;
        if (gr0_panels) { gr0_panels--; for (int y = 302; y < 420; y++) for (int x = 0; x < 800; x++) p[y * 800 + x] = mcol_gr0(p[y * 800 + x]); }
        else if (lean_frames % 10 == 0) for (int y = 302; y < 325; y++) for (int x = 0; x < 800; x++) p[y * 800 + x] = mcol_gr0(p[y * 800 + x]);   /* the headings: a changed setting */
        for (int y = 325; y < 404; y++) for (int x = 4; x < 400; x++) if (m[y * 800 + x] == 0x065Fu) m[y * 800 + x] = RGB(0x4A, 0x90, 0xEE);   /* the scope trace (drawn straight into the buffer) */
    }
    int ne = panel_h < FULL_H || exp_on ? E_PB : NE;      /* FUNC menu: no passband (the menu is there); EXPAND: the radio has none */
    for (int e = E_MET; e < ne; e++) if (ok[b][e] && sentinel(b, e, 0)) ok[b][e] = 0;
    draw_meter(b); draw_vfoa(b); draw_badges_a(b); draw_vfob(b); draw_status(b);
    if (ne == NE) draw_pb(b); else ok[b][E_PB] = 0;
    if (OUR_SCOPE) scope_draw(b, f, mb[1 - b], blk, txing());
    /* LANE-CW begin: CW DECODE (cw_sa.c): decoder tick + text window rows 402-419 (not under the FUNC page) */
    { extern void cw_frame(uint32_t f, int b, int mode, int can_show); cw_frame(f, b, blk[0x2C], panel_h == FULL_H && !MENU_OPEN); }
    /* LANE-CW end */
    { extern void lean_avg_draw(uint32_t f, int b, int can_show); extern int lean_swr_on(void); lean_avg_draw(f, b, panel_h == FULL_H && !MENU_OPEN && !lean_swr_on()); }   /* the AVERAGE pop-out */
    pan_live = 1;
    touch_view(f);
    { extern void lean_swr_draw(uint32_t f); lean_swr_draw(f); }   /* LANE-SWR: the SWR SCAN card / plot over the scope */
    for (int e = E_MET; e < ne; e++) sentinel(b, e, 1);
    lean_drawn++;
}

/* ---- the deciders: 1 = skip the firmware's draw. Ours: y < 128 across the screen, and the filter box column
   (x >= 443) down to 198 (not while the FUNC menu is open). The ATT / IPO / DNF / AGC row (x < 443, 128-197) is the
   firmware's again, as stock (13 Dec). ---- */
extern int lean_refont(uint32_t f, int y, int x, uint32_t spr);
#define TOP 150
#define PBX 443
#define SCOPE_END FULL_H                                  /* 420 with our scope (off: it does not follow FIX / CURSOR yet) */

volatile int pan_live;
/* ours: rows < 128 (all x); rows 128-197 at x >= 443; rows 198-419 (the scope) - the last two not with the FUNC menu */
static int row_ours(int y, int x, int w) { (void)w; if (y < (panel_h < FULL_H ? MENU_H : TOP)) return 1; if (panel_h < FULL_H || y >= FULL_H) return 0; return x >= PBX; }   /* the filter box column is ours (our trapezoid + the firmware's live bars) */
static int covered(int x, int y, int w, int h)
{
    if (y < 0 || h <= 0) return 0;
    int bands[4] = { MENU_H, TOP, FULL_H, 480 }, y0 = y, y1 = y + h;
    for (int k = 0, lo = 0; k < 4; lo = bands[k++]) {
        int a = y0 > lo ? y0 : lo, z = y1 < bands[k] ? y1 : bands[k];
        if (a < z && !row_ours(a, x, w)) return 0;
    }
    return 1;
}
static int overlaps(int x, int y, int w, int h)
{
    int bands[4] = { MENU_H, TOP, FULL_H, 480 }, y0 = y, y1 = y + h;
    for (int k = 0, lo = 0; k < 4; lo = bands[k++]) {
        int a = y0 > lo ? y0 : lo, z = y1 < bands[k] ? y1 : bands[k];
        if (a < z && row_ours(a, x, w)) return 1;
    }
    return 0;
}
static int decide(uint32_t f, int x, int y, int w, int h)
{
    if (fbidx(f) < 0) return 0;
    if (!panel_on()) { if (started()) force_all(); return 0; }
    if (covered(x, y, w, h)) { lean_skipped++; return 1; }
    if (overlaps(x, y, w, h)) force_all();
    return 0;
}
/* pop-up buttons (b29): SQ9PD builds each button in a scratch sprite (0x203FBC18) when it is drawn. On the pop-up layer
   we draw it ourselves, recoloured: light grey -> the dark shading of the FUNC tabs, the selected button's blue fill ->
   the same dark, the red box kept. Sprite format: u16 w, h; u32 nruns, runs*, pix*; run = (u16 start, u16 count). */
static int popup_fb(uint32_t f) { return f >= 0x60000000u && f < 0x60A00000u && f != 0x600BB800u && fbidx(f) < 0; }
static inline uint16_t dark_grey(uint16_t v, int keep_white)     /* our black theme for the pop-up / menu layer */
{
    int r = (v >> 11) * 255 / 31, g = ((v >> 5) & 63) * 255 / 63, b = (v & 31) * 255 / 31;
    if (v == 0xFC00u) return 0xFA00;                      /* the orange highlight -> our red */
    if (r > 2 * b + 20 && g * 8 > r * 3 && g * 8 < r * 5 && b < 60) return RGB(r, g / 2, b);   /* its softer edge shades */
    if (r > 180 && g < 100 && b < 100) return v;          /* red stays */
    int blue = b > r + 50, L = blue ? 36 : (r + g + b) / 3;
    if (!blue) {
        int d = r - g; if (d < 0) d = -d; int e = g - b; if (e < 0) e = -e;
        if (d > 28 || e > 28) return v;                   /* a colour (not grey): as it is */
        if (keep_white && L > 215) return v;              /* white text in a composed picture */
        if (L > 110) L = 22 + (L - 110) * 28 / 145; else if (L > 40) L = L * 45 / 100;
        else return v;
    }
    v = RGB(L, L, L + 2); return v ? v : 0x0020;
}
static int btn_draw(uint32_t f, int y, int x, uint32_t spr)
{
    const uint16_t *hd = (const uint16_t *)spr; int w = hd[0], h = hd[1];
    uint32_t n = *(const uint32_t *)(spr + 4); const uint16_t *rn = *(const uint16_t *const *)(spr + 8), *px = *(const uint16_t *const *)(spr + 12);
    if (w < 40 || w > 800 || h < 16 || h > 200 || n == 0 || n > 6000 || x + w > 800 || y + h > 480) return 0;
    volatile uint16_t *d = (volatile uint16_t *)f + y * 800 + x; int nblue = 0, nred = 0, button = h >= 40 && w <= 160;
    for (uint32_t i = 0; i < n; i++) {
        unsigned st = rn[2 * i], c = rn[2 * i + 1];
        for (unsigned k = 0; k < c; k++, st++) {
            uint16_t v = *px++; int r = v >> 11, bb = v & 31;
            if (r > 22 && ((v >> 5) & 63) < 25 && bb < 12) nred++; else if (bb > r + 6) nblue++;
            v = dark_grey(v, !button);
            if (st < (unsigned)(w * h)) d[(st / w) * 800 + st % w] = v;
        }
    }
    if (button && nblue > w * h / 4 && nred < 20) {       /* a selected button that only had the blue fill: give it the red box */
        uint16_t red = 0xFA00;
        for (int k = 2; k < w - 2; k++) { d[2 * 800 + k] = d[3 * 800 + k] = red; d[(h - 4) * 800 + k] = d[(h - 5) * 800 + k] = red; }
        for (int k = 2; k < h - 3; k++) { d[k * 800 + 2] = d[k * 800 + 3] = red; d[k * 800 + w - 3] = d[k * 800 + w - 4] = red; }
    }
    return 1;
}
/* b35: the FUNC page text in the soft-key font: the label words (spaced like the soft keys, at most 12 px a letter) and
   the small red value glyphs, one per 12-px cell (refont.c does the same for the soft keys). Tables: func_tab.c */
extern const uint32_t FW_ADDR[], G9_ADDR[47]; extern const char *const FW_TXT[]; extern const uint8_t FW_CLS[]; extern const int FW_N; extern const char G9_CH[48];
static void skbold(int x, int y, uint16_t c, const char *t) { text(&F_SK, x, y, c, t); text(&F_SK, x + 1, y, c, t); }
extern const uint32_t KB_ADDR[]; extern const char *const KB_TXT[]; extern const int KB_N;
static int func_text(uint32_t f, int y, int x, uint32_t spr)
{
    const uint16_t *hd = (const uint16_t *)spr; int w = hd[0], h = hd[1], i = -1;
    if (w == 106 && h == 16) { for (int k = 0; k < FW_N; k++) if (FW_ADDR[k] == spr) { i = k; break; } }
    else if (w == 12 && h == 16 && spr >= G9_ADDR[0] && spr <= G9_ADDR[46]) { for (int k = 0; k < 47; k++) if (G9_ADDR[k] == spr) { i = 100 + k; break; } }
    if (i < 0) return 0;
    volatile uint16_t *sv = fb; int sc = gclip; fb = (volatile uint16_t *)f; gclip = 480;
    if (i < 100) {
        const char *s = FW_TXT[i]; int n = 0; while (s[n]) n++;
        /* b44h (the owner: EXTENSION's S jammed against N and I): proportional, each letter its own width (+1 bold) and an
           even gap of 1..3 px, instead of fixed 100/n cells where a wide S filled its cell and an I sat in a hole */
        int tw = 0;
        for (int k = 0; k < n; k++) { char t[2] = { s[k], 0 }; tw += s[k] == ' ' ? 4 : text_w(&F_SK, t) + 1; }
        int gap = n > 1 ? (102 - tw) / (n - 1) : 0; if (gap > 3) gap = 3; if (gap < 1) gap = 1;
        uint16_t c = FW_CLS[i] == 3 ? TRED : FW_CLS[i] == 1 ? DIM : INK;   /* b35: the bottom row (class 2, blue on the radio) white too (the owner) */
        int cx = x + 53 - (tw + gap * (n - 1)) / 2, ty = y + (16 - F_SK.caph) / 2;
        for (int k = 0; k < n; k++) {
            char t[2] = { s[k], 0 }; int lw = s[k] == ' ' ? 4 : text_w(&F_SK, t) + 1;
            if (s[k] != ' ') skbold(cx, ty, c, t);
            cx += lw + gap;
        }
    } else {
        char t[2] = { G9_CH[i - 100], 0 };
        fillr(x, y, 12, 16, RGB(6, 6, 8));
        skbold(x + (12 - text_w(&F_SK, t) - 1) / 2, y + (16 - F_SK.caph) / 2, TRED, t);
    }
    fb = sv; gclip = sc; return 1;
}
/* b44 (the owner: the grey bar under the DSP knob's selected tab looked wrong; "a red box like the menus"): the selected
   SHIFT/WIDTH/NOTCH/CONTOUR/APF sprite (88x15, grey bar) -> the cell cleared, the word white (our grey tab of the same
   word, brightened) and a 2-px red frame round the 88x49 cell (x .. x+87, y-17 .. y+31, sim-measured). ON (red bar) kept. */
static const uint32_t TSEL[5] = { 0x201A2CB4u, 0x201A4884u, 0x201A6EA4u, 0x201AC44Cu, 0x201AB3C0u };
static const uint32_t TWRD[5] = { 0x201A3038u, 0x201A5130u, 0x201A74F8u, 0x201AB9E8u, 0x201AA95Cu };
static int tab_sel(uint32_t f, int y, int x, uint32_t spr)
{
    if (spr == 0x203FBC18u) spr = *(const uint32_t *)(spr + 16);   /* SQ9PD's scratch copy: +16 = the sprite it was decoded from */
    int i = -1; for (int k = 0; k < 5; k++) if (TSEL[k] == spr) i = k;
    if (i < 0 || x < 0 || x + 88 > 800 || y < 17 || y + 32 > 480) return 0;
    volatile uint16_t *d = (volatile uint16_t *)f; uint16_t bg = RGB(8, 4, 8), red = TRED;
    for (int r = y - 17; r <= y + 31; r++) for (int c = x; c < x + 88; c++) d[r * 800 + c] = bg;
    const uint16_t *hd = (const uint16_t *)TWRD[i]; int w = hd[0], h = hd[1];
    uint32_t n = *(const uint32_t *)(TWRD[i] + 4); const uint16_t *rn = *(const uint16_t *const *)(TWRD[i] + 8), *px = *(const uint16_t *const *)(TWRD[i] + 12);
    if (w == 88 && h == 15 && n > 0 && n < 2000)
        for (uint32_t j = 0; j < n; j++) { unsigned st = rn[2 * j], c = rn[2 * j + 1];
            for (unsigned k = 0; k < c; k++, st++) { uint16_t v = *px++; int g = ((v >> 5) & 63) * 255 / 63 * 165 / 100; if (g > 255) g = 255;
                if (st < 88u * 15u) d[(y + st / 88) * 800 + x + st % 88] = RGB(g, g, g) ? RGB(g, g, g) : 0x0020; } }
    for (int c = x + 2; c < x + 86; c++) { d[(y - 15) * 800 + c] = d[(y - 14) * 800 + c] = red; d[(y + 28) * 800 + c] = d[(y + 29) * 800 + c] = red; }
    for (int r = y - 15; r <= y + 29; r++) { d[r * 800 + x + 2] = d[r * 800 + x + 3] = red; d[r * 800 + x + 84] = d[r * 800 + x + 85] = red; }
    return 1;
}
static short sel_e[2][4]; static int sel_k;           /* b41b: the FUNC selection frame's horizontal edges */
static int meter_tick(uint32_t f, uint32_t caller)    /* STANDALONE: the meter sprite call = our frame tick; never drawn */
{
    if (caller == 0x20134C78u) return 1;                  /* stock peak-hold needle: not a frame tick */
    lean_frames++;
    { extern void lean_touch_tick(void), lean_sk_state(void); lean_touch_tick(); lean_sk_state(); }
    { extern volatile int sk_dirty, sk_stock, sk_seen; extern void lean_sk_draw(void);
      if (sk_dirty && sk_seen && !sk_stock && !MENU_OPEN) lean_sk_draw(); }   /* page change from touch */
    {   /* Yaesu's FUNC page key table (RAM 0x2080188C, built at boot from the packed data section: 35 records u16 x, y, w,
           h, id) drives both drawing (0x2012A9EC) and touch (0x2015C0DC). Its rows 116 / 194 / 262 / 340 sit under our
           138-px menu-mode panel: move them to 140 / 208 / 276 / 344 (50 tall, 68 apart); the BACK / SETTING row at 418
           stays. Rewritten only while it still holds the stock values. */
        volatile uint16_t *ft = (volatile uint16_t *)0x2080188Cu;
        if (ft[1] == 116 && ft[5 * 7 + 1] == 194) {
            for (int i = 0; i < 35; i++) {
                uint16_t yy = ft[5 * i + 1];
                ft[5 * i + 1] = yy == 116 ? 140 : yy == 194 ? 208 : yy == 262 ? 276 : yy == 340 ? 344 : yy;
            }
        }
    }
    panel_draw(f);
    return 1;                                             /* never the needle (its frames are our code now) */
}
volatile uint32_t lean_badspr, lean_badspr_n;          /* STANDALONE: last caller that passed a non-sprite pointer */
/* 19 Dec: the DSP knob panel (SHIFT / WIDTH / NOTCH / CONTOUR). Stock's painter (code 0x20121F00-0x20124480) puts it at y 109-327
   on the pop-up layer, over our filter box; everything it draws there goes DSP_DY lower. lean_spr returns 2 = "draw it, y + 20"
   (start.S), the fill / clear / blit hooks change y themselves. Its digits come through the text routine (0x20135DD4..). */
#define DSP_DY 20
static volatile unsigned dsp_fr = 0x80000000u;
static int dsp_code(uint32_t lr) { return lr >= 0x20121F00u && lr < 0x20124480u; }
int lean_dsp_on(void) { return lean_frames - dsp_fr < 6; }
static int dsp_move(uint32_t f, uint32_t lr, int x, int y)
{
    if (!popup_fb(f) || x < 440 || y < 100 || y >= 340) return 0;
    if (dsp_code(lr)) { dsp_fr = lean_frames; return 1; }
    return lr >= 0x20135700u && lr < 0x20135F80u && lean_dsp_on();   /* frames / lines (0x2013573C, 0x20135AD8) and text */
}
static int lean_spr1(uint32_t f, int y, int x, uint32_t spr, uint32_t caller);
int lean_spr(uint32_t f, int y, int x, uint32_t spr, uint32_t caller)
{
    y &= 0xFFFF; x &= 0xFFFF; int mv = dsp_move(f, caller, x, y);
    if (lean_spr1(f, mv ? y + DSP_DY : y, x, spr, caller)) return 1;
    return mv ? 2 : 0;
}
static int lean_spr1(uint32_t f, int y, int x, uint32_t spr, uint32_t caller)
{
    /* STANDALONE (18 Dec, sim): on stock, closing the FUNC page reached here with spr = ASCII text (0x30393839) and our
       header reads faulted. Only touch real sprites: the image (0x20100000-0x20460000) or RAM-built ones (0x208xxxxx). */
    if (!((spr >= 0x20100000u && spr < 0x20460000u) || (spr >= 0x20800000u && spr < 0x20900000u)) || (spr & 1)) {
        lean_badspr = caller; lean_badspr_n++; return 1;   /* skip: stock would fault on it too */
    }
    /* STANDALONE: a needle frame (Yaesu's analog meter, 0x203F0F10-0x2041EF74) is NEVER drawn: our code lives there now. */
    if (spr >= 0x203F0F10u && spr < 0x2041EF74u && !(y == 10 && x == 0 && f >= 0x60000000u && f < 0x60A00000u && caller != 0x20134C78u)) return 1;
    if (spr >= 0x203F0F10u && spr < 0x2041EF74u) return meter_tick(f, caller);   /* the meter tick: no header reads */
    if (spr == 0x2016D320u && f == 0x600BB800u) { gr0_panels = 3; multi_fr = lean_frames; }   /* b35: the MULTI panel frame on GR0: recolour it (panel_draw) */
    if (x == 691 && y >= 70 && y < 110 && fbidx(f) >= 0) {   /* b35: the FUNC-knob box word (SQ9PD: a soft-key tap puts its function there) */
        for (int k = 0; k < KB_N; k++) if (KB_ADDR[k] == spr) { if (kb_txt != KB_TXT[k]) { extern volatile int sk_dirty; kb_txt = KB_TXT[k]; ok[0][E_VB] = ok[1][E_VB] = 0; sk_dirty = 1; } break; }
    }
    if ((spr == 0x203FBC18u || spr == 0x2016D710u || spr == 0x2016D740u) && MENU_OPEN && fbidx(f) >= 0 && y >= 130) {   /* STANDALONE: + stock's FUNC key 0x2016D710 */   /* b35: the FUNC page keys (SQ9PD's scratch button, on the main layer) = the main page's soft keys */
        extern void lean_button(int x, int y, int w, int h);
        const uint16_t *hd = (const uint16_t *)spr; int w = hd[0], h = hd[1];
        if (w >= 40 && w <= 800 && h >= 30 && x + w <= 800 && y + h <= 480) {
            volatile uint16_t *sv = fb; int sc = gclip; fb = (volatile uint16_t *)f; gclip = 480;
            int top = y + 1 < MENU_H ? MENU_H : y + 1;     /* b36: the top row starts under our panel (y 0-137): its top edge was hidden (the owner) */
            fillr(x, top - 1 > y ? top - 1 : y, w, y + h - (top - 1 > y ? top - 1 : y), RGB(4, 4, 6)); lean_button(x + 2, top, w - 4, y + h - 1 - top);
            /* 19 Dec: stock leaves the DECODE place (460, 344) empty unless the mode is CW; lean shows the key greyed there */
            static int dec_seen; if (x == 345 && y == 344) dec_seen = 0; if (x == 460 && y == 344) dec_seen = 1;
            if (x == 575 && y == 344 && !dec_seen) {
                fillr(460, 344, 110, 50, RGB(4, 4, 6)); lean_button(462, 345, 106, 48);
                static const char D[] = "DECODE"; int tw = 0; for (int k = 0; k < 6; k++) { char t[2] = { D[k], 0 }; tw += text_w(&F_SK, t) + 4; }
                int cx = 515 - (tw - 3) / 2; for (int k = 0; k < 6; k++) { char t[2] = { D[k], 0 }; skbold(cx, 361 + (16 - F_SK.caph) / 2, DIM, t); cx += text_w(&F_SK, t) + 4; }
            }
            fb = sv; gclip = sc; return 1;
        }
    }
    if (MENU_OPEN && fbidx(f) >= 0 && y >= 130 && y < 480 && func_text(f, y, x, spr)) return 1;
    if (((spr >= 0x201A2000u && spr < 0x201AD000u) || spr == 0x203FBC18u) && (popup_fb(f) || fbidx(f) >= 0) && tab_sel(f, y, x, spr)) return 1;   /* b44 */
    /* 19 Dec: stock's own pop-up buttons: 110x50 plain 0x2016E5F0 / chosen 0x2016E5E0 (+ STOP 0x2016E634), BACK 0x2016DC38 */
    /* titles (90x22), the COLOR names (96x16): white on an opaque grey box -> our dark; the orange BACK word -> red */
    if (popup_fb(f) && spr >= 0x2016DB88u && spr < 0x2030D000u) {
        const uint16_t *hd = (const uint16_t *)spr;
        if (((hd[0] == 90 && hd[1] == 22) || (hd[0] == 96 && hd[1] == 16)) && hd[2] == 1 && hd[3] == 0 && btn_draw(f, y, x, spr)) return 1;
        if (spr == 0x2016DB88u && btn_draw(f, y, x, spr)) return 1;
    }
    if ((spr == 0x2016E11Cu || spr == 0x2016E12Cu || spr == 0x2016E13Cu /* ATT / IPO / DNF / AGC pop-ups, 107x60 */ || spr == 0x2016E5F0u || spr == 0x2016E5E0u || spr == 0x2016E634u || spr == 0x2016DC38u || (spr >= 0x20800000u && spr < 0x20900000u)) && popup_fb(f) && btn_draw(f, y, x, spr)) return 1;   /* SQ9PD's scratch sprites + the RAM-built ones (PRESET) */
    if ((f == 0x600BB800u || ((y == 429 || y == 453) && fbidx(f) >= 0)) && lean_refont(f, y, x, spr)) return 1;
    if (f == 0x600BB800u && y >= 100 && y < FULL_H && x < PBX) return 1;   /* b25: nothing of the firmware's own ATT row (old position) on GR0 */
    if (fbidx(f) >= 0 && started() && panel_h == FULL_H && y >= 100 && y < 198 && x < PBX) return 1;   /* b25: nor on the main layer (label overlays at the row's old place) */
    const uint8_t *s = (const uint8_t *)spr; int w = s[0] | s[1] << 8, h = s[2] | s[3] << 8;
    if (w <= 3 && h >= 20 && y >= 140 && y < 420 && !MENU_OPEN && !SWR_SCAN && (f == 0x600BB800u || fbidx(f) >= 0) && *(const uint32_t *)(spr + 4) > 0) {
        uint16_t c = **(const uint16_t *const *)(spr + 12);   /* b44d: the same red line as a sprite */
        if ((c >> 11) >= 24 && ((c >> 5) & 63) < 40 && (c & 31) < 14) return 1;
    }
    if (spr == 0x2016E410u && fbidx(f) >= 0) return 1;   /* STANDALONE: also before started(): drawn once at boot, 3DSS never repaints that strip (sim: red triangle under AGC) */
    if (spr == 0x2016E400u && fbidx(f) >= 0) return 1;
    if (fbidx(f) >= 0 && started() && y >= 198 && y < 226 && h <= 16 && panel_h == FULL_H) return 1;   /* b23: any small marker at the old spectrum top */                       /* the second (green) marker triangle: not drawn */   /* the VFO marker: position kept, triangle not drawn */
    if (y == 10 && x == 0 && f >= 0x60000000u && f < 0x60A00000u) return meter_tick(f, caller);   /* stock meter at y 10 (SQ9PD: 30) */
    (void)caller;
    return decide(f, x, y, w, h);
}
int lean_text(uint32_t f, uint32_t str, int y, int x) { (void)str; return decide(f, x & 0xFFFF, y & 0xFFFF, 1, 24); }
/* the filter graphic's row copies (FUN_201233d4: 69 rows x 356 px of the firmware's own picture, the live signal in it as
   warm-tinted grey bars - red above blue - over a neutral grey fill): per column we keep the highest warm pixel, publish
   the set when a new picture starts, and skip the copy - draw_pb draws our trapezoid with these bars in it (14 Dec) */
int lean_copy(uint32_t dst, uint32_t src, uint32_t n)
{
    if (n != 712u || !started()) return 0;
    uint32_t base = (dst - mb[0] < 480u * 1600u) ? mb[0] : mb[1];
    int y = (int)((dst - base) / 1600u);
    if (y <= fw_last_y) {                                 /* a new picture: publish the last one */
        int x0 = 356, x1 = -1, yb = 0;
        for (int i = 0; i < 356; i++) { fw_bar[i] = fw_top[i]; if (fw_top[i] != 255) { if (i < x0) x0 = i; x1 = i; } fw_top[i] = 255; }
        if (x1 >= x0) { fw_x0 = x0; fw_x1 = x1; }
        (void)yb; fw_pics++;
    }
    fw_last_y = y;
    const volatile uint16_t *s = (const volatile uint16_t *)src;
    for (int i = 0; i < 356; i++) {
        uint16_t v = s[i]; int r = v >> 11, bb = v & 31;
        if (r - bb >= 1 && r < 26 && r > 2 && fw_top[i] == 255) fw_top[i] = (uint8_t)(y - 128 < 0 ? 0 : y - 128);
        if (r - bb >= 1 && r < 26 && r > 2 && y - 128 > fw_base) fw_base = y - 128;
    }
    return 1;
}
/* every memcpy (0x20155180): light - any task, any stack. A one-row copy that lands wholly in our area is skipped; the
   2D waterfall's row copies (791 px from x 4, rows 302-401, every frame from the firmware's ring) are done here with the
   glass tint on the passband columns */
static volatile int att_hit;
extern volatile int strip_on;   /* spec.c */
#define STRIP_DY (17 + STRIP_DROP)                        /* rows that would pass 419 are dropped (the waterfall is that much shorter) */
void wf_row(volatile uint16_t *d, const volatile uint16_t *s, int y, int x, int w);   /* spec.c */
int lean_mcpy(uint32_t dst, uint32_t src, uint32_t n)
{
    if (n > 1600u || dst < 0x60000000u) return 0;
    for (int k = 0; k < 2; k++) if (dst - mb[k] < 480u * 1600u) {
        uint32_t o = dst - mb[k]; int y = (int)(o / 1600u), x = (int)(o % 1600u) / 2, w = (int)n / 2;
        if (x + w > 800) return 0;
        /* LANE-CW begin: the CW DECODE window (rows 402-419) is ours while shown: no row copies onto it (strip layout: +17) */
        { extern volatile int cw_win; extern volatile int exp_on; if (cw_win && w > 300 && y < 420 && y + (y >= 302 && y < 402 ? strip_on ? STRIP_DY : exp_on ? 22 : 0 : 0) >= cw_win) return 1; }
        /* LANE-CW end */
        { extern volatile int exp_on, wf_a, wf_b; extern volatile unsigned wf_fr;   /* b35: the waterfall band of the layout in use (spec.c) */
          if (w > 700 && lean_frames - wf_fr < 8 && y == wf_a - 1 && !strip_on && !MENU_OPEN) return 1;   /* MULTI: the firmware's white line under the pane */
          if (w > 700 && lean_frames - wf_fr < 8 && y >= wf_a && y <= wf_b) {
              if (exp_on) { if (y + 22 > wf_b) return 1; y += 22; dst += 22u * 1600u; }   /* EXPAND: 22 lower, the rows past the end dropped */
              else if (strip_on) { if (y + STRIP_DY > 419) return 1; y += STRIP_DY; dst += STRIP_DY * 1600u; wf_low[k] = 1; }
              wf_row((volatile uint16_t *)dst, (const volatile uint16_t *)src, y, x, w);
              return 1;
          } }
        if (y >= 302 && y < 404 && w >= 300 && multi_on()) { multi_copy((volatile uint16_t *)dst, (const volatile uint16_t *)src, x, y, w); return 1; }   /* b35: MULTI panels */
        if (y >= 302 && y < 402 && w > 700 && strip_on) { if (y + STRIP_DY > 419) return 1; y += STRIP_DY; dst += STRIP_DY * 1600u; wf_low[k] = 1; }   /* b32: the waterfall sits below the frequency strip */
        if (y >= 290 && y < 420 && w > 700) {             /* a waterfall row: level codes -> colours (always: the palette is codes) */
            wf_row((volatile uint16_t *)dst, (const volatile uint16_t *)src, y, x, w);
            return 1;
        }
        return pan_live && row_ours(y, x, w);
    }
    { uint32_t o = dst - 0x600BB800u; if (o >= 150u * 1600u && o < 220u * 1600u && o % 1600u < 886u) att_hit = 1; }   /* b31: a raw copy over the ATT row on GR0 (the stock CW DECODE window, which SWR SCAN opens under itself) */
    return 0;
}
/* clear / fill: one wholly in our area is skipped; one that only starts above our lower edge is cut to below it */
static int clip(uint32_t f, int x, int w, uint32_t *yp, uint32_t *hp)
{
    int y = *yp & 0xFFFF, h = *hp & 0xFFFF;
    if (h <= 2 && w >= 700 && y >= 398 && y <= 408 && (f == 0x600BB800u || fbidx(f) >= 0)) return 1;
    if (h <= 8 && w <= 3 && y >= 398 && y <= 410 && (f == 0x600BB800u || fbidx(f) >= 0)) return 1;   /* b26: its tick marks (the white speckles between the frequency labels) */   /* b25: the white line under the waterfall */
    if (f == 0x600BB800u && y + h > 420) { extern volatile int sk_force, sk_dirty; sk_force = 1; sk_dirty = 1; }   /* 19 Dec: somebody wipes the soft-key row: all our keys again */
    if (f == 0x600BB800u) {                               /* GR0 (b22), from power-on: the scope background must not repaint 198-219, the moved ATT row is there */
        if (y >= 128 && y < FULL_H && x < PBX) { if (y + h <= FULL_H) return 1; *hp = (uint32_t)(y + h - FULL_H); *yp = FULL_H; }   /* b25: from 128 - the whole ATT row band is ours on GR0 */
        return 0;
    }
    if (fbidx(f) >= 0 && started() && h <= 2 && w >= 700 && y >= 296 && y <= 304) return 1;   /* the white divider under the spectrum */
    if (fbidx(f) >= 0 && started() && y >= 198 && y < 226 && h <= 24 && panel_h == FULL_H) return 1;   /* b41: not on the FUNC page (row 2's red frame top is at 207) */   /* b23: the old spectrum top (VFO-B marker ticks etc.): the ATT row is there now */
    if (fbidx(f) < 0 || !panel_on()) return decide(f, x, y, w, h);
    if (covered(x, y, w, h)) { lean_skipped++; return 1; }
    if (w <= 2 && ((h >= 40 && y >= 198) || (h >= 20 && y >= 150)) && y < 420 && panel_h == FULL_H) return 1;   /* b44b: the red TX marker line (the owner's video) starts above 198 */   /* any marker line in the scope (b23: wherever it is - it leads our marker position while tuning) */
    int e = y;                                            /* the first row from y down that is not ours */
    while (e < y + h && row_ours(e, x, w)) e++;
    if (e > y && e < y + h) { *hp = (uint32_t)(y + h - e); *yp = (uint32_t)e; }
    if (overlaps(x, *yp & 0xFFFF, w, *hp & 0xFFFF)) force_all();
    return 0;
}
static void dsp_rect(uint32_t *r, int yi, int x, int w, uint32_t *hp)   /* a fill / clear / blit of the knob panel: lower; its wipe by other code: 20 rows taller */
{
    int y = (int)(r[yi] & 0xFFFF);
    if (dsp_move(r[0], r[5], x, y)) r[yi] = (r[yi] & ~0xFFFFu) | (uint32_t)(y + DSP_DY);
    else if (hp && popup_fb(r[0]) && x == 443 && w >= 350 && w <= 357 && y >= 100 && y < 340) { int h = (int)(*hp & 0xFFFF); if (y + h + DSP_DY <= 480) *hp = (*hp & ~0xFFFFu) | (uint32_t)(h + DSP_DY); }
}
int lean_clearp(uint32_t *r, uint32_t *hp) { dsp_rect(r, 1, (int)(r[2] & 0xFFFF), (int)(r[3] & 0xFFFF), hp); return clip(r[0], (int)(r[2] & 0xFFFF), (int)(r[3] & 0xFFFF), &r[1], hp); }   /* clear(fb, y, x, w; h) */
volatile int att_dirty;
int lean_blitp(uint32_t *r, uint32_t *hp)                 /* blit(fb, y, x, src; w, h) */
{
    dsp_rect(r, 1, (int)(r[2] & 0xFFFF), 0, 0);
    {   int y = (int)(r[1] & 0xFFFF), x = (int)(r[2] & 0xFFFF), w = (int)(hp[-1] & 0xFFFF), h = (int)(*hp & 0xFFFF);   /* b35: MULTI panels */
        if (y >= 302 && y + h <= 404 && w >= 300 && x + w <= 800 && fbidx(r[0]) >= 0 && multi_on()) {
            for (int j = 0; j < h; j++) multi_copy((volatile uint16_t *)r[0] + (y + j) * 800 + x, (const volatile uint16_t *)r[3] + j * w, x, y + j, w);
            return 1;
        }
    }
    int y = (int)(r[1] & 0xFFFF), x = (int)(r[2] & 0xFFFF), w = (int)(hp[-1] & 0xFFFF), h = (int)(*hp & 0xFFFF);
    if (r[0] == 0x600BB800u && y + h > 420) { extern volatile int sk_force, sk_dirty; sk_force = 1; sk_dirty = 1; }
    if (r[0] == 0x600BB800u) {                            /* GR0 (b25): the firmware restores its cached ATT row (FUNC close) */
        if (x < PBX && y < FULL_H && y + h > 128) { if (y >= 100 && y + h <= FULL_H && x + w <= PBX + 4) return 1; att_dirty = 1; }
        return 0;
    }
    { extern volatile int wf_a; extern volatile unsigned wf_fr; if (w > 700 && h <= 2 && y == wf_a - 1 && lean_frames - wf_fr < 8 && !MENU_OPEN && fbidx(r[0]) >= 0) return 1; }   /* b35: the same line as a blit */
    return decide(r[0], x, y, w, h);
}   /* blit(fb, y, x, src; w, h) */
int lean_fillp(uint32_t *r, uint32_t *hp)                 /* fill(fb, colour, y, x; w, h) */
{
    dsp_rect(r, 2, (int)(r[3] & 0xFFFF), (int)(hp[-1] & 0xFFFF), (r[1] & 0xFFFF) ? 0 : hp);
    extern volatile int wf_a, strip_on; extern volatile unsigned wf_fr;
    {   int y = (int)(r[2] & 0xFFFF);
        if (y >= 302 && y < 420 && (r[0] == 0x600BB800u || fbidx(r[0]) >= 0) && multi_on()) r[1] = r[0] == 0x600BB800u ? mcol_gr0((uint16_t)r[1]) : mcol_main((uint16_t)r[1], (int)(r[3] & 0xFFFF), y);   /* b35: MULTI panels */
    }
    if ((r[1] & 0xFFFF) == 0xFC00u) r[1] = 0xFA00u;
    if (MENU_OPEN && fbidx(r[0]) >= 0) {                    /* b36: the FUNC page */
        int y = (int)(r[2] & 0xFFFF), w = (int)(hp[-1] & 0xFFFF), h = (int)(*hp & 0xFFFF);
        if ((r[1] & 0xFFFF) == 0x4A69u && w >= 700 && h <= 3) return 1;   /* its grey separators above MIC GAIN and MESSAGE (the owner) */
        if ((r[1] & 0xFFFF) == 0xFA00u && w >= 40 && h <= 3 && y >= 128 && y < MENU_H) { r[2] = (r[2] & ~0xFFFFu) | MENU_H; if (h > 2) *hp = (*hp & ~0xFFFFu) | 2; }   /* the selection frame's top edge: under our panel too */
        if ((r[1] & 0xFFFF) == 0xFA00u && w >= 40 && h <= 3) {   /* b41b: remember the frame's last two horizontal edges (lean_spr redraws them over a key drawn later) */
            int ny = (int)(r[2] & 0xFFFF), nh = (int)(*hp & 0xFFFF), xx = (int)(r[3] & 0xFFFF);
            sel_e[sel_k][0] = (short)xx; sel_e[sel_k][1] = (short)ny; sel_e[sel_k][2] = (short)w; sel_e[sel_k][3] = (short)nh; sel_k ^= 1;
        }
    }       /* b28: the firmware's orange highlight (255, 129, 0) -> our red, everywhere */
    if (popup_fb(r[0])) r[1] = dark_grey((uint16_t)r[1], 0);   /* b30: the pop-up / menu layer's grey panels and frames -> dark */
    {   int y = (int)(r[2] & 0xFFFF), w = (int)(hp[-1] & 0xFFFF), h = (int)(*hp & 0xFFFF);   /* b35: the firmware's thin full-width divider lines inside our scope */
        if (w >= 700 && h <= 2 && !MENU_OPEN && (r[0] == 0x600BB800u || fbidx(r[0]) >= 0)
            && (((r[1] & 0xFFFF) == 0xFFFFu && y >= 150 && y < 300) || (exp_on && y >= 128 && y < 232)
                || (y == wf_a - 1 && lean_frames - wf_fr < 8 && !strip_on))) return 1;   /* MULTI: its clear of the row under the pane (GR0's white line showed through) */   /* MULTI: white at 241; EXPAND: the old pane end at 188 */
    }
    {   int y = (int)(r[2] & 0xFFFF), w = (int)(hp[-1] & 0xFFFF), h = (int)(*hp & 0xFFFF); uint16_t c = (uint16_t)r[1];
        if (w <= 3 && h >= 4 && y >= 140 && y < 420 && (c >> 11) >= 24 && ((c >> 5) & 63) < 40 && (c & 31) < 14 && !MENU_OPEN && !SWR_SCAN
            && (r[0] == 0x600BB800u || fbidx(r[0]) >= 0)) return 1;   /* b44d: a thin red vertical line in the scope (the owner: on TX), by colour */
    }
    return clip(r[0], (int)(r[3] & 0xFFFF), (int)(hp[-1] & 0xFFFF), &r[2], hp);
}   /* fill(fb, colour, y, x; w, h) */
/* the 3D scope renderer copies its picture into the screen from row 180: start it at row 198 */
typedef void *(*mc_fn)(void *, const void *, unsigned);
void *lean_memcpy3d(uint8_t *dst, const uint8_t *src, unsigned n)
{
    mc_fn mc = (mc_fn)0x20155180u;
    { extern volatile int cw_win; if (cw_win) for (int k = 0; k < 2; k++) {   /* 3DSS: not over the CW window */
        uint32_t o = (uint32_t)dst - mb[k], e = (uint32_t)cw_win * 1600u; if (o < 480u * 1600u && o + n > e) { if (o >= e) return dst; n = e - o; } } }
    if (panel_on() && panel_h == FULL_H) for (int k = 0; k < 2; k++) if ((uint32_t)dst >= mb[k] && (uint32_t)dst < mb[k] + (uint32_t)SCOPE_END * 1600u) {
        unsigned cut = mb[k] + (uint32_t)SCOPE_END * 1600u - (uint32_t)dst;
        if (cut >= n) return dst;
        mc(dst + cut, src + cut, n - cut); return dst;
    }
    return mc(dst, src, n);
}
int lean_panel_on(void) { return panel_on(); }
int lean_panel_h(void) { return panel_h; }
void lean_meter_toggle(void) { meter_bars = !meter_bars; force_all(); }
int lean_txing(void) { return have_blk && txing(); }
