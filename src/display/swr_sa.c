/* LANE-SWR: SWR SCAN on the DISPLAY side (our own code). MAIN does the scan (main/swr_sa.s); this file is the page.
   Commands to MAIN through our command channel (panel.c sk_cmd_tick): "SWx;" with x = 'a' + bw * 2 + (10 W ? 1 : 0)
   starts a scan (bw 0-4 = 10/20/50/100/200 kHz centred on VFO-A, kept inside its amateur band), "SW0;" stops it.
   MAIN publishes through the mailbox: 61 = N points (first; 0 = refused), 58 = state (bits 0-1: 1 running, 2 done,
   3 aborted; bits 2-7 reason), 59 = point k, 60 = SWR x 10 of point k (0 TX refused, 251 = 25 or more, 253 no carrier,
   254 skipped). MAIN re-sends the points (and then the state) after the end.
   UI (19 Dec, laid out like the SWR page the owner used on the SQ9PD build; our code): the SWR SCAN soft key OPENS the page
   (no transmission); its own soft-key row: BW, PWR, TUNER (THRU: the scan needs the ATU off), START, STOP, EXIT.
   While scanning, a touch on the page or any front-panel key / PTT / dial stops it (MAIN also stops by itself). */
#include "gfx.h"
#define B8(a)   (*(volatile uint8_t *)(a))
#define MENU_OPEN (B8(0x20800483u) != 0)
#define INK     RGB(0xFF, 0xFF, 0xFF)
#define GREY    RGB(0x9A, 0x9E, 0xA4)
#define DIM     RGB(0x40, 0x44, 0x4A)
#define TRED    RGB(0xFF, 0x40, 0x00)
#define GBLUE   RGB(0x30, 0x90, 0xFF)
#define SGRN    RGB(0x3C, 0xCF, 0x7A)
#define BGC     RGB(6, 8, 12)
extern void lean_swr_cmd(char d);                 /* panel.c: queue "SWd;" */
extern unsigned lean_swr_fa(void);                /* panel.c: VFO-A in Hz from the status block */
extern volatile int sk_dirty;                     /* refont.c: redraw the soft-key row */
enum { U_OFF, U_IDLE, U_RUN = 5 };                  /* page closed / page open (maybe with a result) / scanning */
static volatile int ui, have_res, seen_hdr, n_pts, st_code = -1, cur_k = -1, last_i = -1, bw = 2, pw10;
static volatile uint8_t pt[32];
static unsigned f_lo, f_hi, f_c;
static const uint16_t BANDS[10][2] = { { 1800, 2000 }, { 3500, 4000 }, { 7000, 7300 }, { 10100, 10150 }, { 14000, 14350 },
    { 18068, 18168 }, { 21000, 21450 }, { 24890, 24990 }, { 28000, 29700 }, { 50000, 54000 } };   /* kHz (band plan facts) */
static const unsigned HALF[5] = { 5000, 10000, 25000, 50000, 100000 };   /* = MAIN's bwtab */
static const char *const BWL[5] = { "10kHz", "20kHz", "50kHz", "100kHz", "200kHz" };
int lean_swr_on(void) { return ui != U_OFF; }
int lean_swr_busy(void) { return ui > U_IDLE; }   /* = U_RUN (written as > so GCC does not emit its clz equality idiom, which the gate flags) */
static void window(unsigned fa)                  /* the same window MAIN works out (swr_sa.s preflight) */
{
    f_lo = f_hi = 0; f_c = fa;
    for (int i = 0; i < 10; i++) { unsigned lo = BANDS[i][0] * 1000u, top = BANDS[i][1] * 1000u; if (fa >= lo && fa < top) {
        unsigned hi = top - 1000, h = HALF[bw]; f_lo = fa - h < lo ? lo : fa - h; f_hi = fa + h > hi ? hi : fa + h;
    } }
}
static void clear_res(void) { for (int i = 0; i < 32; i++) pt[i] = 0xFF; have_res = 0; st_code = -1; cur_k = -1; }
void lean_swr_key(void)                          /* the SWR SCAN soft key on a normal page: open the page */
{
    if (ui == U_OFF) { clear_res(); window(lean_swr_fa()); ui = U_IDLE; sk_dirty = 1; }
}
/* 19 Dec (sim): MAIN sends the header and the end state only once or twice; if one is lost the page stayed on SCANNING.
   No news for ~4 s while we think it scans: "SW2;" makes MAIN send header, state and points again (never stops a scan). */
extern volatile unsigned lean_frames; static unsigned news_fr; static int news_v = -1;
static int stop_left; static unsigned stop_fr;          /* STOP: sent again every second (3 times) until MAIN says the scan is over */
static void stop_scan(void) { lean_swr_cmd('0'); stop_left = 3; stop_fr = lean_frames; }
static void stop_tick(void) { if (stop_left > 0 && lean_frames - stop_fr > 33) { stop_left--; stop_fr = lean_frames; lean_swr_cmd('0'); } }
static void news_tick(void) { if (ui == U_RUN && lean_frames - news_fr > 130) { news_fr = lean_frames; lean_swr_cmd('2'); } }
void lean_swr_news(void) { news_fr = lean_frames; news_v = -1; }
static void start(void)
{
    window(lean_swr_fa()); clear_res(); seen_hdr = 0; stop_left = 0; n_pts = 0; ui = U_RUN; have_res = 1;
    { extern void lean_swr_news(void); lean_swr_news(); }
    lean_swr_cmd((char)('a' + bw * 2 + (pw10 ? 1 : 0)));
}
void lean_swr_touch(int k)                        /* touch.c while the page is open: k = soft key 0-5, -1 = the page */
{
    if (ui == U_OFF) return;
    if (ui == U_RUN) { if (k == 4 || k == 5 || k < 0) stop_scan(); if (k == 5) ui = U_OFF; sk_dirty = 1; return; }
    switch (k) {
    case 0: bw = (bw + 1) % 5; window(lean_swr_fa()); clear_res(); break;          /* BW */
    case 1: pw10 = !pw10; break;                                                    /* PWR 5 / 10 W */
    case 3: start(); break;                                                         /* START */
    case 5: ui = U_OFF; break;                                                      /* EXIT */
    default: return;                                                                /* TUNER, STOP, the page */
    }
    sk_dirty = 1;
}
const char *lean_swr_lab(int k, const char **val, uint16_t *col)   /* refont.c: the page's soft-key row */
{
    *val = 0; *col = INK;
    switch (k) {
    case 0: *val = BWL[bw]; if (ui == U_RUN) *col = DIM; return "BW";
    case 1: *val = pw10 ? "10W" : "5W"; if (ui == U_RUN) *col = DIM; return "PWR";
    case 2: *val = "THRU"; *col = DIM; return "TUNER";
    case 3: if (ui == U_RUN) *col = GBLUE; return "START";
    case 4: if (ui != U_RUN) *col = DIM; return "STOP";
    default: return "EXIT";
    }
}
void lean_swr_mailbox(int i, int d)               /* panel.c mailbox_poll: indexes 58-62 (called every frame) */
{
    if (i >= 58 && (i << 8 | d) != news_v) { news_v = i << 8 | d; news_fr = lean_frames; }
    int li = last_i; last_i = i;
    if (i == 58 && (d & 3) >= 2) stop_left = 0;
    if (ui == U_IDLE && have_res && (i == 59 || i == 60)) goto points;   /* MAIN re-sends every point after the end */
    if (ui != U_RUN) return;
    if (i == 61) { if (!seen_hdr || n_pts != d) { seen_hdr = 1; n_pts = d > 32 ? 32 : d; } return; }
    if (!seen_hdr) return;
    if (i == 58) { st_code = d; if ((d & 3) >= 2) { ui = U_IDLE; sk_dirty = 1; } }
    else {
points: if (i == 59) cur_k = d;
        else if (i == 60 && li == 59 && cur_k >= 0 && cur_k < 32) pt[cur_k] = (uint8_t)d;
    }
}
static const char *const WHY[19] = { "", "STOPPED", "PTT / TX REQUEST", "VFO MOVED", "POWER / MODE CHANGED", "FORWARD TOO HIGH",
    "TX DROPPED / INHIBIT", "TIME LIMIT", "RADIO NOT IN RX", "SPLIT OR VFO-B", "TUNER / TX INHIBIT", "NOT IN A HAM BAND",
    "AM REFUSED", "POWER REFUSED", "NO CARRIER", "TX WAS SLOW TO STOP", "RESTORE INCOMPLETE", "FREQ REFUSED", "TX STUCK - SWITCH THE RADIO OFF" };
static char *put_n(char *o, unsigned v) { char d[12]; int n = 0; do d[n++] = (char)('0' + v % 10); while (v /= 10); while (n) *o++ = d[--n]; *o = 0; return o; }
static char *put_s(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *put_mhz(char *o, unsigned hz) { o = put_n(o, hz / 1000000); *o++ = '.'; unsigned k = hz / 1000 % 1000; *o++ = (char)('0' + k / 100); *o++ = (char)('0' + k / 10 % 10); *o++ = (char)('0' + k % 10); *o = 0; return o; }
static char *put_swr(char *o, int v) { o = put_n(o, (unsigned)v / 10); *o++ = '.'; *o++ = (char)('0' + v % 10); *o = 0; return o; }
#define PX0 60
#define PX1 780
#define PY0 250
#define PY1 392
/* F_SK has a zero-width space glyph (it was made for single soft-key words; the radio showed the card run together,
   19 Dec): draw word by word with a half-N gap. */
static int stext(const font_t *fo, int x, int y, uint16_t c, const char *s)
{
    int x0 = x, sp = text_w(fo, "N") / 2; char w[64];
    while (*s) {
        if (*s == ' ') { x += sp; s++; continue; }
        int n = 0; while (s[n] && s[n] != ' ' && n < 63) { w[n] = s[n]; n++; } w[n] = 0; s += n;
        x += text(fo, x, y, c, w);
    }
    return x - x0;
}
static int stext_w(const font_t *fo, const char *s) { int w = 0, sp = text_w(fo, "N") / 2; char t[2] = { 0, 0 };
    for (; *s; s++) { if (*s == ' ') w += sp; else { t[0] = *s; w += text_w(fo, t); } } return w; }
static int ypos(int v)                            /* SWR x 10 -> row; 1.0 .. 5.0 piecewise (1, 1.5, 2, 3, 5), INF above */
{
    static const short V[5] = { 10, 15, 20, 30, 50 }, F[5] = { 0, 252, 431, 683, 860 };
    if (v <= 10) return PY1; if (v > 250) return PY0;
    if (v >= 50) return PY1 - (PY1 - PY0) * 860 / 1000 - (PY1 - PY0) * 140 / 1000 * (v - 50) / 200;
    int i = 0; while (v > V[i + 1]) i++;
    int f = F[i] + (F[i + 1] - F[i]) * (v - V[i]) / (V[i + 1] - V[i]);
    return PY1 - (PY1 - PY0) * f / 1000;
}
static int xpos(int k, int n) { return n > 1 ? PX0 + (PX1 - PX0) * k / (n - 1) : (PX0 + PX1) / 2; }
void lean_swr_draw(uint32_t f)                    /* panel_draw, every frame on the main layer: the page over the scope */
{
    /* 19 Dec: page closed: take its picture off both main buffers once and have the ATT row and the soft keys drawn again
       (3DSS and the parts of the 2D layout nobody repaints kept our grid) */
    static int left; extern volatile int att_dirty;
    stop_tick();
    if (ui == U_OFF) {
        if (left > 0) { left--; volatile uint16_t *p = (volatile uint16_t *)f + 222 * 800; if (!MENU_OPEN) for (int i = 0; i < 198 * 800; i++) p[i] = 0; att_dirty = 1; }
        return;
    }
    left = 3; news_tick();
    if (MENU_OPEN) { if (ui != U_RUN) { ui = U_OFF; sk_dirty = 1; } return; }
    if (ui == U_IDLE && !have_res) window(lean_swr_fa());     /* the centre follows VFO-A until a scan */
    volatile uint16_t *sv = fb; int sc = gclip; fb = (volatile uint16_t *)f; gclip = 420;
    fillr(0, 222, 800, 198, BGC);
    char b[64], *o;
    int n = n_pts > 0 ? n_pts : 21, best = -1, done = 0;
    for (int k = 0; k < n; k++) { int v = pt[k]; if (v == 0xFF) continue; done++; if (v >= 10 && v <= 251 && (best < 0 || v < pt[best])) best = k; }
    /* header: SWR SCAN (red) + status left, STEP right */
    stext(&F_SK, 12, 228, TRED, "SWR SCAN");
    o = b; uint16_t sc_c = INK;
    if (ui == U_RUN) { o = put_s(o, "SCANNING "); o = put_n(o, (unsigned)done); o = put_s(o, "/"); put_n(o, (unsigned)n); }
    else if (!have_res) put_s(o, f_hi ? "READY - PRESS START" : "VFO-A IS NOT IN A HAM BAND");
    else if ((st_code & 3) == 2) put_s(o, "DONE");
    else if (st_code >= 0) { int r = st_code >> 2; put_s(o, r < 19 ? WHY[r] : "ABORTED"); sc_c = TRED; }
    else put_s(o, "WAITING FOR THE RADIO");
    stext(&F_SK, 150, 228, sc_c, b);
    if (f_hi) {
        unsigned st = (f_hi - f_lo) / 20; o = put_s(b, "STEP ");
        if (st >= 1000) { o = put_n(o, st / 1000); if (st % 1000 >= 100) { *o++ = '.'; o = put_n(o, st % 1000 / 100); } o = put_s(o, " kHz"); } else { o = put_n(o, st); o = put_s(o, " Hz"); }
        stext(&F_SK, 788 - stext_w(&F_SK, b), 228, INK, b);
    }
    /* grid: SWR rows (1, 1.5, 2, 3, 5, INF) and 4 vertical divisions, centre line on VFO-A */
    static const short GV[5] = { 10, 15, 20, 30, 50 }; static const char *const GL[5] = { "1", "1.5", "2", "3", "5" };
    for (int i = 0; i < 5; i++) { int y = ypos(GV[i]); fillr(PX0, y, PX1 - PX0, 1, DIM); stext(&F_SK, PX0 - 6 - stext_w(&F_SK, GL[i]), y - 7, GREY, GL[i]); }
    fillr(PX0, PY0, PX1 - PX0, 1, DIM); stext(&F_SK, PX0 - 6 - stext_w(&F_SK, "INF"), PY0 - 7, GREY, "INF");
    for (int i = 0; i <= 4; i++) fillr(PX0 + (PX1 - PX0) * i / 4, PY0, 1, PY1 - PY0 + 1, DIM);
    if (f_hi && f_c >= f_lo && f_c <= f_hi) fillr(PX0 + (int)((unsigned)(PX1 - PX0) * ((f_c - f_lo) / 100) / ((f_hi - f_lo) / 100)), PY0, 1, PY1 - PY0 + 1, GREY);
    /* x labels: -span k (left), the centre frequency, +span k (right) */
    if (f_hi) {
        unsigned lk = (f_c - f_lo) / 1000, hk = (f_hi - f_c) / 1000;
        o = put_s(b, "-"); o = put_n(o, lk); put_s(o, "k"); stext(&F_SK, PX0, 400, INK, b);
        o = put_mhz(b, f_c); stext(&F_SK, (PX0 + PX1) / 2 - stext_w(&F_SK, b) / 2, 400, INK, b);
        o = put_s(b, "+"); o = put_n(o, hk); put_s(o, "k"); stext(&F_SK, PX1 - stext_w(&F_SK, b), 400, INK, b);
    }
    /* the points */
    int px = -1, py = 0;
    for (int k = 0; k < n; k++) {
        int v = pt[k], x = xpos(k, n);
        if (v == 0xFF) { px = -1; continue; }
        if (v < 10 || v > 251) { fillr(x - 3, PY1 - 6, 7, 4, GREY); px = -1; continue; }   /* refused / no carrier / skipped */
        int y = ypos(v);
        if (px >= 0) line2(px, py, x, y, GBLUE);
        fillr(x - 3, y - 3, 7, 7, v <= 20 ? SGRN : v <= 30 ? GBLUE : TRED); px = x; py = y;
    }
    if (best >= 0 && ui != U_RUN) {
        int x = xpos(best, n); fillr(x, PY0, 2, PY1 - PY0, TRED);
        o = put_s(b, "BEST ");
        if (f_hi) { unsigned st = (f_hi - f_lo) / 20; o = put_mhz(o, best == n - 1 ? f_hi : f_lo + st * (unsigned)best); o = put_s(o, " MHZ  "); }
        o = put_s(o, "SWR "); put_swr(o, pt[best] > 250 ? 250 : pt[best]);
        stext(&F_SK, x > 520 ? x - 270 : x + 8, PY0 + 4, TRED, b);
    }
    fb = sv; gclip = sc;
}
