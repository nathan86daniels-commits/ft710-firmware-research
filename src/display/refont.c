/* Re-font (13 Dec): the firmware draws the soft-key row (y 429 labels, 453 values; 12x18 glyph images, one per char)
   and the ATT / IPO / DNF / AGC row (56x16 label words at y 140, 64x22 value words at y 147) into the background layer
   GR0 (0x600BB800). Each of those draws is swapped for ours: the cell is cleared row by row with the key's own colour
   at its left edge (the gradients are vertical), then our glyph / word is drawn in our font and colours. */
#include "gfx.h"
#define GR0 0x600BB800u
#define TRED  RGB(0xFF, 0x40, 0x00)   /* b35: lighter (dim on the radio) */
#define DY 22                       /* b22: the ATT row is drawn 22 px lower (the top panel is 150 tall) */      /* brighter than the panel red: thin strokes on a small screen */
#define INK   RGB(0xFF, 0xFF, 0xFF)
#define GBLUE RGB(0x30, 0x90, 0xFF)
#define DIMG  RGB(0x70, 0x74, 0x7A)
extern const uint32_t SK_ADDR[95], AW_ADDR[40]; extern const char SK_CH[95];
#define BTN_FILL RGB(6, 6, 8)
static void our_button(int x, int y, int w, int h)                   /* the panel's button (gfx.c button) */
{
    fillr(x, y, w, h, BTN_FILL);
    fillr(x, y, w, 1, RGB(58, 60, 64)); fillr(x, y + h - 1, w, 1, RGB(58, 60, 64));   /* b44: one outline colour all */
    fillr(x, y, 1, h, RGB(58, 60, 64)); fillr(x + w - 1, y, 1, h, RGB(58, 60, 64));   /* round (dark bottom edge vanished on the LCD) */
}
void lean_button(int x, int y, int w, int h) { our_button(x, y, w, h); }   /* b35: the FUNC page keys (panel.c lean_spr) */
static void bold(const font_t *f, int x, int y, uint16_t c, const char *s) { text(f, x, y, c, s); text(f, x + 1, y, c, s); }
static const char *const WORDS[12] = { "IPO", "AMP1", "AMP2", "OFF", "6dB", "12dB", "18dB", "AUTO", "FAST", "MID", "SLOW", "ON" };
static const char *const LABS[4] = { "AGC", "ATT", "IPO", "DNF" };
static int find(const uint32_t *t, int n, uint32_t a) { int lo = 0, hi = n - 1; while (lo <= hi) { int m = (lo + hi) / 2; if (t[m] == a) return m; if (t[m] < a) lo = m + 1; else hi = m - 1; } return -1; }
static void clear_cell(int x, int y, int w, int h, int cleanx)
{
    for (int j = 0; j < h; j++) { uint16_t c = fb[(y + j) * 800 + cleanx]; volatile uint16_t *r = fb + (y + j) * 800 + x; for (int i = 0; i < w; i++) r[i] = c; }
}
static int8_t att_val[4] = { -1, -1, -1, -1 };          /* the value word each cell shows (index into AW_ADDR), for lean_att_redraw */
static void att_value(int cell, int i)
{
    int x = cell * 110 + 24, y = 167 + DY;
    clear_cell(x - 2, y - 2, 68, 26, cell * 110 + 5);
    bold(&F_CV, x + 32 - text_w(&F_CV, WORDS[i % 12]) / 2, y + (22 - F_CV.caph) / 2, i < 12 ? INK : i < 24 ? GBLUE : DIMG, WORDS[i % 12]);
}
void lean_att_redraw(void)                              /* the whole row, from what we remember (panel.c, once the panel starts) */
{
    static const char *const CL[4] = { "ATT", "IPO", "DNF", "AGC" };
    volatile uint16_t *sv = fb; int sc = gclip; fb = (volatile uint16_t *)GR0; gclip = 480;
    fillr(0, 128 + DY, 443, 70, RGB(4, 4, 6));
    for (int k = 0; k < 4; k++) {
        our_button(110 * k + 2, 129 + DY, 106, 66);   /* b44: was 68: its bottom edge (y 218) was under the scope's first row */
        bold(&F_CT, 110 * k + 56 - text_w(&F_CT, CL[k]) / 2, 140 + DY + (16 - F_CT.caph) / 2, TRED, CL[k]);
        if (att_val[k] >= 0) att_value(k, att_val[k]);
    }
    fb = sv; gclip = sc;
}
/* ---- STANDALONE phase 4 (18 Dec): our soft-key pages on stock's soft-key row (GR0, y 420-480, six keys).
   Stock draws its row (background 0x2016E27C at y 420, 104x22 words at y 439) only when it changes; each time it does we
   note the state it shows (D-MODE word, 3DSS / MULTI / EXPAND on = blue variants), hide its words and draw our page.
   A special stock row (RX / TX LEVEL, DEC LVL / OFF) is left to the firmware (sk_stock = 1) and touch passes through.
   Keys: stock functions go to stock's own key (touch.c moves the touch onto it); FUNC items are sent as their key code
   (send_key, touch.c). Page 1 transmit, 2 scope, 3 the owner's (D-MODE, SPEED, SPAN, LEVEL, SWR SCAN placeholder). ---- */
enum { K_NONE, K_PAGE, K_STOCK, K_FUNC, K_SETUP, K_SWR, K_DMODE };   /* K_DMODE (19 Dec): we send the scope mode itself */   /* LANE-SWR: K_SWR = SWR SCAN (swr_sa.c) */
#define K_AVG 10                                         /* 19 Dec: AVERAGE OFF / 2 / 4 / 8 (spec.c), from a pop-out */
#define K_CW 9                                           /* LANE-CW: a toggle (touch.c -> cw_toggle) */
typedef struct { const char *lab; uint8_t kind; uint16_t code; uint8_t state; } sk_t;   /* state: 1 D-MODE word, 2 3DSS, 3 MULTI, 4 EXPAND */
/* BUTTON SETUP catalog (function ids 0-14; 15 = the slot's default). Stock functions: code = stock soft-key slot; FUNC
   items: code = the item's key code (picks it for the FUNC knob). */
static const sk_t FN[16] = {
    { "RF POWER", K_FUNC, 0x00DE, 0 }, { "MIC GAIN", K_FUNC, 0x00D7, 0 }, { "AMC LEVEL", K_FUNC, 0x00DA, 0 },
    { "PROC LEVEL", K_FUNC, 0x00D9, 0 }, { "LEVEL", K_FUNC, 0x00D0, 0 }, { "3DSS", K_STOCK, 1, 2 }, { "MULTI", K_STOCK, 2, 3 },
    { "EXPAND", K_STOCK, 3, 4 }, { "SPAN", K_STOCK, 4, 0 }, { "SPEED", K_STOCK, 5, 0 }, { "D-MODE", K_STOCK, 0, 1 },
    { "SWR SCAN", K_SWR, 0, 0 } /* LANE-SWR */, { "MIC EQ", K_FUNC, 0x00D8, 0 }, { "VOX GAIN", K_FUNC, 0x00DB, 0 },
    /* LANE-CW begin: id 14 (was the blank entry): CW DECODE on / off (cw_sa.c) */ { "CW DECODE", K_CW, 0, 0 } /* LANE-CW end */,
    { "AVERAGE", K_AVG, 0, 0 } };                        /* id 15: a saved 15 means "the slot's default", so AVERAGE is saved as the default's own id (never saved otherwise) */
static const uint8_t DEF[15] = { 0, 1, 2, 3, 12,  5, 6, 7, 8, 9,  10, 15, 8, 4, 11 };   /* page 1 transmit, 2 scope, 3 the owner's */
static const sk_t PAGEK = { "PAGE", K_PAGE, 0, 0 };
volatile uint8_t sk_cfg[16] = { 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15 };   /* MAIN EEPROM copy */
volatile int sk_setup; static uint16_t sk_changed; static int sk_page_user;   /* setup mode; slots edited in it */
static int fn_of(int p, int j) { int k = p * 5 + j - 1, v = sk_cfg[k]; return v >= 15 ? DEF[k] : v == DEF[k] ? 15 : v; }
volatile int lv_auto, lv_avg = 2;                        /* 19 Dec: AUTO LEVEL on (MAIN says so); AVERAGE 0-3 = OFF 2 4 8. Entry 15 = page + 3 x ((average + 2) & 3), so an older saved page gives average 2 */
extern void lean_sk_cmd(int k, int v);                   /* panel.c: "SKkv;" to MAIN (EEPROM 0x7F00) */
static void page_save(void) { extern volatile int sk_page; lean_sk_cmd(15, sk_page + 3 * ((lv_avg + 2) & 3)); }
static const sk_t *sk_get(int p, int j) { return j == 0 ? &PAGEK : &FN[fn_of(p, j)]; }
static const uint32_t SKW_ADDR[15] = { 0x2016DF3Cu, 0x2016DF4Cu, 0x202F79FCu, 0x202F81C4u, 0x202F8BE4u, 0x202F979Cu, 0x202FA0B0u,
    0x202FAA7Cu, 0x202FB548u, 0x202FC014u, 0x202FC400u, 0x202FCB28u, 0x202FD250u, 0x202FD9F0u, 0x202FE290u };
volatile int sk_page, sk_stock, sk_seen, sk_dirty;
static const char *sk_dmode = "CENTER"; static int sk_on3d, sk_multi, sk_expand;
static int sk_w(const char *s)                          /* letter by letter: bold (+1) + 2 px gap; a space is 5 px */
{
    int w = 0; for (int i = 0; s[i]; i++) { char t[2] = { s[i], 0 }; w += s[i] == ' ' ? 5 : text_w(&F_SK, t) + 3; }
    return w > 0 ? w - 2 : 0;
}
static void sk_str(int cx, int y, uint16_t c, const char *s)
{
    int x = cx - sk_w(s) / 2;
    for (int i = 0; s[i]; i++) { char t[2] = { s[i], 0 }; if (s[i] == ' ') { x += 5; continue; } bold(&F_SK, x, y, c, t); x += text_w(&F_SK, t) + 3; }
}
/* 19 Dec (the owner: the row flashes now and then): stock repaints its whole row for any change, one word at a time, and each
   word made us wipe and redraw all six keys on the layer that is on screen. Now a key is only painted when what it shows
   changed (sk_sig), or when somebody else wrote on the row (sk_force). */
volatile int sk_force = 1; static uint32_t sk_sig[6];
static int sk_same(int k, const char *lab, const char *val, uint16_t c, int extra)
{
    uint32_t h = 2166136261u ^ c ^ (uint32_t)extra << 16;
    for (; *lab; lab++) h = (h ^ (uint8_t)*lab) * 16777619u;
    h = (h ^ 255u) * 16777619u; if (val) for (; *val; val++) h = (h ^ (uint8_t)*val) * 16777619u;
    if (!sk_force && sk_sig[k] == h) return 1;
    sk_sig[k] = h; return 0;
}
static const char *const AVT[4] = { "OFF", "2", "4", "8" };
static int sk_wait;                                      /* D-MODE: our command is not through yet */
static void sk_key(int k, const sk_t *s)
{
    int x0 = k * 800 / 6, x1 = (k + 1) * 800 / 6, w = x1 - x0, cx = x0 + w / 2;
    char pg[4] = { (char)('1' + sk_page), '/', '3', 0 };
    const char *val = s->kind == K_PAGE ? (sk_setup ? "SAVE" : pg) : s->state == 1 ? (sk_wait ? "WAIT" : sk_dmode) : 0;
    /* LANE-CW begin */ extern volatile int cw_on; if (s->kind == K_CW) val = cw_on ? "ON" : "OFF"; /* LANE-CW end */
    if (s->kind == K_AVG) val = AVT[lv_avg & 3];
    const char *lab = s->kind == K_FUNC && s->code == 0x00D0 && lv_auto ? "AUTO LEVEL" : s->lab;
    static char vb[6][10];                               /* value keys: MAIN mailbox 51-56 (panel.c mb_set) */
    if (s->kind == K_FUNC && !val) {
        extern volatile int mb_set[6]; char *o = vb[k]; int n = -1, v;
        switch (s->code) {
        case 0x00DE: n = 0; break; case 0x00D7: n = 1; break; case 0x00DA: n = 2; break; case 0x00D9: n = 3; break; case 0x00D0: n = 5; break; case 0x00D8: n = 4; break; }
        if (n >= 0 && (v = mb_set[n]) >= 0) {
            int i = 0;
            extern int lean_proc_on(void);
            if (n == 3 && !lean_proc_on()) { o[i++] = 'O'; o[i++] = 'F'; o[i++] = 'F'; }
            else if (n == 4) { o[i++] = 'O'; if (v) o[i++] = 'N'; else { o[i++] = 'F'; o[i++] = 'F'; } }   /* MIC EQ: a tap toggles it (stock's key) */
            else if (n == 5) {                           /* scope LEVEL: 60 + 2 x dB, shown like stock (-5.0dB) */
                int t = v - 60, neg = t < 0; if (neg) t = -t;
                if (neg) o[i++] = '-'; else if (t) o[i++] = '+';
                if (t / 2 >= 10) o[i++] = (char)('0' + t / 20);
                o[i++] = (char)('0' + (t / 2) % 10); o[i++] = '.'; o[i++] = t & 1 ? '5' : '0'; o[i++] = 'd'; o[i++] = 'B';
            } else {
                if (v >= 100) o[i++] = (char)('0' + v / 100);
                if (v >= 10) o[i++] = (char)('0' + (v / 10) % 10);
                o[i++] = (char)('0' + v % 10); if (n == 0) o[i++] = 'W';
            }
            o[i] = 0; val = o;
        }
    }
    static const char *const SPV[10] = { "1 kHz", "2 kHz", "5 kHz", "10 kHz", "20 kHz", "50 kHz", "100 kHz", "200 kHz", "500 kHz", "1 MHz" };
    extern int lean_span_i(void);                         /* 19 Dec: as lean: ON / OFF and the span under the name */
    if (s->state >= 2) val = (s->state == 2 ? sk_on3d : s->state == 3 ? sk_multi : sk_expand) ? "ON" : "OFF";
    if (s->kind == K_STOCK && s->code == 4) val = SPV[lean_span_i()];
    uint16_t c = s->kind == K_NONE ? DIMG : INK;
    if (s->kind == K_CW && cw_on) c = GBLUE;             /* LANE-CW */
    { extern int lean_on_knob(const char *lab); if (s->kind == K_FUNC && lean_on_knob(s->lab)) c = GBLUE; }   /* 19 Dec: this function is on the FUNC knob now (a tap puts it there) */
    if (sk_same(k, lab, val, c, sk_setup ? 1 : 0)) return;
    our_button(x0 + 2, 421, w - 4, 58);
    if (sk_setup && k > 0) { fillr(x0 + 2, 421, w - 4, 2, TRED); fillr(x0 + 2, 477, w - 4, 2, TRED); fillr(x0 + 2, 421, 2, 58, TRED); fillr(x1 - 4, 421, 2, 58, TRED); }
    if (s->kind == K_PAGE && sk_setup) { sk_str(cx, 429 + (18 - F_SK.caph) / 2, INK, "SETUP"); sk_str(cx, 453 + (18 - F_SK.caph) / 2, TRED, val); return; }
    if (val) {
        sk_str(cx, 429 + (18 - F_SK.caph) / 2, c, lab);
        sk_str(cx, 453 + (18 - F_SK.caph) / 2, TRED, val);
    } else sk_str(cx, 441 + (18 - F_SK.caph) / 2, c, lab);
}
void lean_sk_state(void)                                 /* every frame: the scope keys follow the firmware's state bytes */
{
    static const char *const M[3] = { "CENTER", "CURSOR", "FIX" };
    int d = *(volatile uint8_t *)0x208004D1u, on = *(volatile uint8_t *)0x208004D0u == 0;
    if (d < 3 && sk_dmode != M[d]) { sk_dmode = M[d]; sk_dirty = 1; }
    if (on != sk_on3d) { sk_on3d = on; sk_dirty = 1; }
    { extern int lean_cmd_wait(void); static int n; n = lean_cmd_wait() ? n + 1 : 0; int w = n > 30; if (w != sk_wait) { sk_wait = w; sk_dirty = 1; } }   /* > ~1 s */
}
void lean_sk_draw(void)                                  /* the whole row on GR0, in our style */
{
    volatile uint16_t *sv = fb; int sc = gclip; fb = (volatile uint16_t *)GR0; gclip = 480;
    if (sk_force) fillr(0, 420, 800, 60, RGB(4, 4, 6));
    extern int lean_swr_on(void); extern const char *lean_swr_lab(int k, const char **val, uint16_t *col);
    if (lean_swr_on()) {                                  /* LANE-SWR: the SWR page's own row (BW PWR TUNER START STOP EXIT) */
        for (int k = 0; k < 6; k++) {
            int x0 = k * 800 / 6, x1 = (k + 1) * 800 / 6, w = x1 - x0, cx = x0 + w / 2; const char *val; uint16_t c;
            const char *lab = lean_swr_lab(k, &val, &c); if (sk_same(k, lab, val, c, 2)) continue; our_button(x0 + 2, 421, w - 4, 58);
            if (val) { sk_str(cx, 429 + (18 - F_SK.caph) / 2, c, lab); sk_str(cx, 453 + (18 - F_SK.caph) / 2, c == INK ? TRED : c, val); }
            else sk_str(cx, 441 + (18 - F_SK.caph) / 2, c, lab);
        }
    } else for (int k = 0; k < 6; k++) sk_key(k, sk_get(sk_page, k));
    fb = sv; gclip = sc; sk_dirty = 0; sk_force = 0;
}
void lean_dmode_next(void)                               /* CENTER -> CURSOR -> FIX -> CENTER (stock's order), staying in 3DSS / 2D / EXPAND as it is */
{
    /* 19 Dec (the owner: D-MODE still forced 3DSS on the radio): the firmware's own state, not the words it last drew:
       0x208004D0 scope style (0 = 3DSS, else 2D), 0x208004D1 mode (0 CENTER 1 CURSOR 2 FIX). A quick second tap goes on
       from the mode just sent (the radio answers ~0.5 s later). */
    extern void lean_scope_mode(int v); extern unsigned lean_frames; static int want; static unsigned want_fr = 0x80000000u;
    int m = lean_frames - want_fr < 25 ? want : *(volatile uint8_t *)0x208004D1u;
    m = m >= 2 ? 0 : m + 1; want = m; want_fr = lean_frames;
    lean_scope_mode(*(volatile uint8_t *)0x208004D0u == 0 ? m : 3 * m + (sk_expand ? 3 : 4));
}
int lean_sk_action(int k, uint16_t *code)                /* touch.c: what key k of the page does: K_* ; code / stock slot */
{
    if (k < 0 || k > 5) return K_NONE;
    if (sk_setup && k > 0) return K_SETUP;
    const sk_t *s = sk_get(sk_page, k); *code = s->code; return s->kind;
}
/* 19 Dec (the owner: an averaging button with a pop-out, OFF 2 4 8, the steps of Yaesu's SCU-LAN10 slider): four keys over the scope, above
   the AVERAGE key; drawn into each picture after the scope (panel.c), gone after a choice, a touch anywhere else or ~6 s */
#define AV_W 96
#define AV_Y 350
#define AV_H 66
static volatile int av_x = -1; static volatile unsigned av_t0; static int av_left[2] = { -1, -1 }; extern unsigned lean_frames;
void lean_avg_key(int k) { int x = k * 800 / 6 + 66 - 2 * AV_W; if (x < 2) x = 2; if (x > 798 - 4 * AV_W) x = 798 - 4 * AV_W; av_t0 = lean_frames; av_x = av_x >= 0 ? -1 : x; }   /* the AVERAGE key */
int lean_avg_touch(int x, int y)                         /* a press while it is open: 1 = ours */
{
    if (av_x < 0) return 0;
    if (y >= AV_Y - 8 && y < 420 && x >= av_x && x < av_x + 4 * AV_W) { lv_avg = (x - av_x) / AV_W; sk_page_user = 1; page_save(); sk_dirty = 1; av_x = -1; return 1; }
    if (y >= 420) { uint16_t c; if (lean_sk_action(x * 6 / 800, &c) != K_AVG) av_x = -1; return 0; }   /* the key itself closes it; another key works as always */
    av_x = -1; return 1;
}
void lean_avg_draw(uint32_t f, int b, int can_show)
{
    extern volatile uint32_t cw_ver;
    if (av_x >= 0 && (!can_show || lean_frames - av_t0 > 200)) av_x = -1;
    if (b < 0 || b > 1) return;
    int x = av_x; volatile uint16_t *p = (volatile uint16_t *)f;
    if (av_left[b] >= 0 && x < 0) {                       /* closed: see-through again, the scope (or the CW window) paints over it */
        if (can_show) for (int y = AV_Y; y < AV_Y + AV_H; y++) for (int i = 0; i < 4 * AV_W; i++) p[y * 800 + av_left[b] + i] = 0;
        av_left[b] = -1; cw_ver++;
    }
    if (x < 0) return;
    volatile uint16_t *sv = fb; int sc = gclip; fb = p; gclip = 420;
    fillr(x, AV_Y, 4 * AV_W, AV_H, RGB(4, 4, 6));
    for (int k = 0; k < 4; k++) {
        int x0 = x + k * AV_W, on = k == (lv_avg & 3); our_button(x0 + 2, AV_Y + 2, AV_W - 4, AV_H - 4);
        if (on) { fillr(x0 + 2, AV_Y + 2, AV_W - 4, 2, TRED); fillr(x0 + 2, AV_Y + AV_H - 4, AV_W - 4, 2, TRED); fillr(x0 + 2, AV_Y + 2, 2, AV_H - 4, TRED); fillr(x0 + AV_W - 4, AV_Y + 2, 2, AV_H - 4, TRED); }
        sk_str(x0 + AV_W / 2, AV_Y + (AV_H - F_SK.caph) / 2, on ? TRED : INK, AVT[k]);
    }
    fb = sv; gclip = sc; av_left[b] = x;
}
void lean_auto_toggle(void) { lean_sk_cmd(15, lv_auto ? 12 : 13); }   /* LEVEL held: MAIN (auto_sa.s) switches and reports back */
void lean_sk_cycle(int j)                                /* setup mode: key j (1-5) -> the next function */
{
    int k = sk_page * 5 + j - 1, v = (fn_of(sk_page, j) + 1) % 16;
    sk_cfg[k] = (uint8_t)(v == DEF[k] ? 15 : v == 15 ? DEF[k] : v); sk_changed |= (uint16_t)(1u << k); sk_dirty = 1;
}
void lean_sk_page_release(int long_press)                /* PAGE let go: short = next page, long = setup on / off */
{
    if (sk_setup) {                                       /* any PAGE press leaves setup: save what changed */
        for (int k = 0; k < 15; k++) if (sk_changed & (1u << k)) lean_sk_cmd(k, sk_cfg[k]);
        sk_changed = 0; sk_setup = 0;
    } else if (long_press) sk_setup = 1;
    else { sk_page = (sk_page + 1) % 3; sk_page_user = 1; page_save(); }
    sk_dirty = 1;
}
void lean_sk_cfg(int k, int v)                           /* MAIN mailbox index 57: one saved entry */
{
    if (k < 0 || k > 15 || sk_setup) return;
    if (k == 15) { if (v < 12 && !sk_page_user) { sk_page = v % 3; lv_avg = (v / 3 + 2) & 3; } }
    else sk_cfg[k] = (uint8_t)v;
    sk_dirty = 1;
}
static int sk_word(uint32_t spr, int x)                  /* a stock soft-key word at y 439: 1 = ours now (hide it) */
{
    int i = -1; for (int k = 0; k < 15; k++) if (SKW_ADDR[k] == spr) { i = k; break; }
    if (i < 0) return 0;
    if (i == 0 || i == 1 || i == 6 || i == 7) {
        if (!sk_stock) { sk_stock = 1; for (int k = 0; k < 6; k++) our_button(k * 800 / 6 + 2, 421, (k + 1) * 800 / 6 - k * 800 / 6 - 4, 58); }   /* our page off the row first */
        return 0; }   /* a special row: the firmware's */
    int slot = x * 6 / 800;
    if (slot == 0) { if (sk_stock || !sk_seen) sk_force = 1; sk_stock = 0; sk_seen = 1; }
    if (i == 11 || i == 12) sk_multi = i == 12;
    if (i == 8 || i == 9) sk_expand = i == 9;
    if (sk_stock) return 0;
    sk_dirty = 1; return 1;
}
int lean_refont(uint32_t f, int y, int x, uint32_t spr)
{
    const uint8_t *s = (const uint8_t *)spr; int w = s[0] | s[1] << 8, h = s[2] | s[3] << 8;
    /* STANDALONE (18 Dec, sim-measured on stock V01-08): the ATT row on GR0 is drawn 20 px higher than in SQ9PD's
       layout, in ONE pass: background 0x2016E080 at y 109, label words (56 wide) at 120, value words (64 wide) at 147.
       Map them onto the positions this code was written for (129 / 140 / 167). */
    if (f == GR0 && x < 443 && ((y == 109 && spr == 0x2016E080u) || (y == 120 && w == 56) || (y == 147 && w == 64))) y += 20;
    if (f != GR0 && !((y == 429 || y == 453) && h == 18)) return 0;   /* main layer: only the soft-key glyphs */
    volatile uint16_t *sv = fb; int sc = gclip; fb = (volatile uint16_t *)f; gclip = 480; int done = 0;
    if (f == GR0 && spr == 0x2016E080u) {                 /* the ATT row background: our four buttons (the early y 109 pass: nothing) */
        if (y == 129) { fillr(0, 128 + DY, 443, 70, RGB(4, 4, 6)); for (int k = 0; k < 4; k++) our_button(110 * k + 2, 129 + DY, 106, 68); }
        fb = sv; gclip = sc; return 1;
    }
    if (f == GR0 && h == 22 && w == 104 && y == 439 && sk_word(spr, x)) { fb = sv; gclip = sc; return 1; }   /* STANDALONE: our page (drawn once, by the next frame tick: sk_dirty) */
    if (f == GR0 && spr == 0x2016E27Cu && y == 420) {     /* the soft-key row background: six buttons */
        if (sk_seen && !sk_stock) { sk_dirty = 1; fb = sv; gclip = sc; return 1; }   /* 19 Dec: our page is on the row: leave it */
        fillr(0, 420, 800, 60, RGB(4, 4, 6));
        for (int k = 0; k < 6; k++) { int x0 = k * 800 / 6, x1 = (k + 1) * 800 / 6; our_button(x0 + 2, 421, x1 - x0 - 4, 58); }
        fb = sv; gclip = sc; return 1;
    }
    if ((y == 429 || y == 453) && h == 18) {
        int i = find(SK_ADDR, 95, spr);
        if (i >= 0) {
            int slot = x * 6 / 800, left = slot * 800 / 6 + 5;
            clear_cell(x, y, w, h, left);
            char t[2] = { SK_CH[i], 0 };
            int aw = text_w(&F_SK, t) + 1;
            bold(&F_SK, x + (w - aw) / 2, y + (18 - F_SK.caph) / 2, y == 429 ? INK : TRED, t);   /* mockup: white labels, red values */
            done = 1;
        }
    } else if (y == 140 && w == 56 && x < 443) {
        y += DY;
        int i = find(AW_ADDR + 36, 4, spr);     /* the four labels are the last 4, sorted? search linearly */
        if (i < 0) for (int k = 36; k < 40; k++) if (AW_ADDR[k] == spr) i = k - 36;
        if (i >= 0) { int cell = x / 110; clear_cell(x - 6, y - 6, w + 12, h + 26, cell * 110 + 5); bold(&F_CT, x + w / 2 - text_w(&F_CT, LABS[i]) / 2, y + (h - F_CT.caph) / 2, TRED, LABS[i]); done = 1; }
    } else if (y == 147 && w == 64 && x < 443) {
        for (int k = 0; k < 36; k++) if (AW_ADDR[k] == spr) { done = 1; break; }   /* an early pass: the value is drawn again at 167 */
    } else if (y == 167 && w == 64 && x < 443) {
        y += DY;
        int i = -1; for (int k = 0; k < 36; k++) if (AW_ADDR[k] == spr) { i = k; break; }
        if (i >= 0) {
            int cell = x / 110; if (cell < 4) att_val[cell] = (int8_t)i; clear_cell(x - 2, y - 2, w + 4, h + 4, cell * 110 + 5);
            bold(&F_CV, x + w / 2 - text_w(&F_CV, WORDS[i % 12]) / 2, y + (h - F_CV.caph) / 2, i < 12 ? INK : i < 24 ? GBLUE : DIMG, WORDS[i % 12]); done = 1;
        }
    }
    fb = sv; gclip = sc; return done;
}
