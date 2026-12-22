/* Our 2D scope look (b20, 14 Dec): 710 Console's processing on the firmware's own data, so every mode / span / marker the
   firmware handles stays as it is.
   SPECTRUM - replaces FUN_2015db80 (the 2D spectrum painter: fb, y0, x0, w; h, src, window). The levels are the
   firmware's (SQ9PD's FUN_202f8d10, Thumb: one height 0..h per screen column). On them, as fwbuild/scope.c (mod.js C.):
   noise floor / peak from the percentiles, eased; each column eased toward its level; the soft level curve SC_U; Solid
   fill (SC_FILL) with an anti-aliased bright crest; near-black above (no grid: GR0 is hidden); Ice Glass on the passband.
   WATERFALL - patch.py makes SQ9PD's palettes hold level codes 1..64; wf_row() (called from the memcpy hook for each row
   the firmware copies to the screen) turns codes into colours through WLUT, rebuilt from the newest row's floor / peak:
   auto-ranging, so LEVEL does not flood it. */
#include <stdint.h>
extern const uint16_t SC_FILL[64], SC_WF[256], SC_U[1025]; extern const int SC_ICE[3], SC_ADD[3];
extern volatile int gl_x0, gl_x1;
#include "gfx.h"
#define NB 0x0020                                       /* near-black (pure 0 is see-through on the main layer) */
static uint8_t lv[1024];
/* ---- b40 (the owner, route C): 710 Console's FT-710 mode on the radio. Each new waterfall row's 800 level bytes (0..255, the
   radio's own, LEVEL and SQ9PD's averaging included) come through SQ9PD's colour routine 0x202FAAF0; patch.py points its two
   calls (0x202FAAA0, 0x202FAACC) at lean_wfcol, which colours them with ftFall + the Radio-N palette of the COLOR scheme in
   use (ft710_pal.c). COLOR = the scheme table pointer at 0x20470298 (sub: 0x20474C6C): 0x203E58AC + 0x88 x (COLOR - 1). ---- */
extern const uint16_t FT_WF[11][256], FT_INK[11], FT_FILL[11][64], FT_LIFT[257];
static uint8_t Lq[800]; static int lq_ok;   /* b44j: b34's per-column easing of the crest (0..255; bytes: image space) */
static int ft_scheme(int p4)
{
    uint32_t p = *(volatile uint32_t *)(p4 ? 0x20474C6Cu : 0x20470298u), o = p - 0x203E58ACu;
    return p >= 0x203E58ACu && o % 0x88u == 0 && o / 0x88u <= 10 ? (int)(o / 0x88u) : 0;
}
int lean_wfcol(uint16_t *out, const uint8_t *lv8, int n, int p4)
{
    const uint16_t *L = FT_WF[ft_scheme(p4)];
    for (int i = 0; i < n; i++) out[i] = L[lv8[i]];
    return 1;                                             /* handled: the firmware skips its own colouring */
}
/* STANDALONE (18 Dec): stock's waterfall row painter (0x20157E40..0x20157F60). Its whole-row loop colours each level byte
   clamp(level + offset, 0..255) (0x201341CC; offset = the LEVEL setting in sl, fast path when 0) with stock's palette;
   start.S wf_main_hook replaces its branch at 0x20157E88 and calls this, then goes on at 0x20157EE0. */
static uint8_t wf_lv[800];
/* 19 Dec (the owner: the picture jumps when the window moves): each row of the firmware's waterfall ring (1600-byte rows from
   0x2047963C + 0x1B130, 133 per receiver) remembers the window it was received in; wf_row draws it shifted to the window on
   show, so old signals stay on their frequency and the whole waterfall slides with the dial. FIX and CURSOR only. */
#define RING 0x2049476Cu
static struct { int left, span, run; } wf_at[266]; extern volatile int sc_left, sc_span;   /* left in pixels of that span */
static int wpx(int hz, int span) { return (int)((long long)hz * 791 / span); }
static int med = 40 << 6, mad = 6 << 6;                   /* the raw line's running median and spread, Q6 codes (lean_spec) */
/* The window position (status block, ~26 a second) and the scope lines do not come at the same moment, so while the window
   slides a line can be a few pixels off its label. Each new line is matched with the one before on what stands above the
   noise, up to 24 px round the label; without signals, or once the window has been still for 6 lines, the label counts.
   One waterfall row is the highest of several lines (SPEED); the firmware stacks them as they come, so a sliding signal is
   smeared. acc = the same, but every line moved into place first; used only while sliding. All static: this runs on the
   firmware's own stack. */
static uint8_t ln_e[800], ln_ref[800], acc[800]; static int ln_p, ln_s, ln_last, ln_still = 100, acc_n, wf_own, run = 1;
/* 19 Dec (the owner: AUTO LEVEL): keeps the noise at one place whatever the band, aerial or preamp. The floor = the level 65 % of
   the columns are above, followed line by line (not during TX or just after); everything the scope shows is moved by lv_off so it
   lands on AUTO_AT, just under where the waterfall's colours begin (64). The knob's trim (MAIN, 0.5 dB a step) is one code each. */
#define AUTO_AT 54
static int lv_off; extern volatile int lv_auto, lv_avg, mb_set[6];
static void auto_lv(uint8_t *d, int n)
{
    extern int lean_txing(void); extern unsigned lean_frames; static int q = 50 << 6, o; static unsigned tx;
    if (lean_txing()) tx = lean_frames;
    else if (lean_frames - tx > 20) {
        int c = -(n * 65 / 100); for (int i = 0; i < n; i++) c += (d[i] << 6) > q;
        q += c > n / 4 || c < -n / 4 ? c / 2 : c / 8; if (q < 0) q = 0; if (q > 255 << 6) q = 255 << 6;
        int e = (AUTO_AT << 4) - q / 4 - o; o += e > 192 || e < -192 ? e / 4 : e > 16 || e < -16 ? e / 16 : 0;
    }
    if (!lv_auto) { lv_off = 0; return; }
    int t = mb_set[5]; lv_off = (o >> 4) + (t < 0 ? 0 : t - 60);
    for (int i = 0; i < n; i++) { int v = d[i] + lv_off; d[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
}
void lean_line(uint32_t a, uint8_t *dst, const uint8_t *src, uint32_t n)   /* for the 'bl 0x201577F8' at 0x2015809C: a new scope line */
{
    ((void (*)(uint32_t, uint8_t *, const uint8_t *, uint32_t))0x201577F8u)(a, dst, src, n); if (n == 800) auto_lv(dst, 800);
    int left = sc_left, sp = sc_span; if (n != 800 || left < 0 || sp < 1000) { acc_n = 0; ln_s = 0; return; }
    int P = wpx(left, sp), thr = (med >> 6) + 2 * (mad >> 6) + 8 + lv_off, old = ln_p;
    if (left != ln_last) { ln_last = left; ln_still = 0; } else if (ln_still < 100) ln_still++;
    for (int i = 0; i < 800; i++) ln_e[i] = dst[i] > thr ? (uint8_t)(dst[i] - thr) : 0;
    int s0 = P - old;
    if (ln_still <= 6 && ln_s == sp && s0 > -400 && s0 < 400) {
        int best = 0, bc = 0, zero = 0;
        for (int q = 0; q <= 48; q++) {                   /* 0, 1, -1, 2, -2, ...: the nearest wins a tie */
            int t = q & 1 ? (q + 1) / 2 : -(q / 2), sh = s0 + t, i = sh < 0 ? -sh : 0, z = sh > 0 ? 800 - sh : 800, m = 0;
            for (; i < z; i++) { int u = ln_e[i], v = ln_ref[i + sh]; m += u < v ? u : v; }
            if (q == 0) zero = m;
            if (m > best) { best = m; bc = t; }
        }
        if (best > 80 && best > zero + zero / 4) {
            if (ln_still < 6) P += bc;                    /* sliding: in step with the line before */
            else { for (int k = 0; k < 266; k++) if (wf_at[k].run == run) wf_at[k].left -= bc; old -= bc; }   /* stopped: the label is exact now; the rows of this slide move onto it */
        }
        if (ln_still == 6) run++;
    }
    int sh = P - old; if (ln_s != sp || sh >= 800 || sh <= -800) acc_n = 0;
    if (acc_n) {
        if (sh > 0) for (int i = 0; i < 800; i++) acc[i] = i + sh < 800 ? acc[i + sh] : 0;
        if (sh < 0) for (int i = 799; i >= 0; i--) acc[i] = i + sh >= 0 ? acc[i + sh] : 0;
        for (int i = 0; i < 800; i++) if (dst[i] > acc[i]) acc[i] = dst[i];
    } else for (int i = 0; i < 800; i++) acc[i] = dst[i];
    for (int i = 0; i < 800; i++) ln_ref[i] = ln_e[i];
    ln_p = P; ln_s = sp; acc_n++;
}
static void wf_note(const uint16_t *row)
{
    uint32_t k = ((uint32_t)row - RING) / 1600u; if (k >= 266) return;
    wf_at[k].left = ln_p; wf_at[k].span = ln_s; wf_at[k].run = ln_still < 6 ? run : 0;
}
static int wf_shift(const volatile uint16_t *s)
{
    uint32_t k = ((uint32_t)s - RING) / 1600u; if (k >= 266 || sc_left < 0 || *(volatile uint8_t *)0x208004D1u == 0) return 0;
    if (wf_at[k].span != sc_span || sc_span < 1000) return 0;
    int d = wf_at[k].left - wpx(sc_left, sc_span); return d > 800 ? 800 : d < -800 ? -800 : d;
}
void lean_wf_main(int off, uint16_t *out, const uint8_t *lv8)   /* start.S wf_main_hook */
{
    wf_own = acc_n > 0 && ln_still < 12 && *(volatile uint8_t *)0x208004D1u != 0; if (wf_own) lv8 = acc; acc_n = 0;
    for (int i = 0; i < 800; i++) { int v = lv8[i] + off; wf_lv[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
    lean_wfcol(out, wf_lv, 800, 0); wf_note(out);
}
void lean_wf_sub(const uint8_t *lv8, uint16_t *out, int start, int end)   /* start.S wf_sub_hook: one passband range */
{
    if (end > start && start >= 0 && end <= 800) lean_wfcol(out + start, (wf_own ? wf_lv : lv8) + start, end - start, 1);
}
/* 19 Dec (the owner: grey block under the AF-FFT): MULTI's audio waterfall (rows 365-403, x 405-795) comes in stock's own blues,
   from 0x000F (nothing) over 0x087B, 0x10BB, 0x633D to white; they were taken for the blue setting texts and turned grey.
   Put through the waterfall colours of the COLOR scheme in use, by strength. */
uint16_t lean_afcol(uint16_t v)
{
    int t = (v >> 11) + ((v >> 5 & 63) >> 1) + (v & 31) - 15; uint8_t l;   /* 0 (0x000F) .. 78 (white) */
    if (t < 0) t = 0; l = (uint8_t)(56 + t);
    uint16_t c; lean_wfcol(&c, &l, 1, 0); return c ? c : NB;
}
static uint16_t glass(uint16_t v)
{
    int cr = SC_ICE[0] >> 3, cg = SC_ICE[1] >> 2, cb = SC_ICE[2] >> 3, br = v >> 11, bg = (v >> 5) & 63, bb = v & 31;
    /* 710 Console Ice Glass at its strongest (the owner's setting): mix .60 (the cap, K = 9), add .012 x 9 x (.85, .92, 1) */
    int r = br + (cr - br) * 77 / 255 + 2, g = bg + (cg - bg) * 77 / 255 + 4, b = bb + (cb - bb) * 77 / 255 + 2;   /* b35: .30 (the owner: .40 too strong); b21: .40 (.60 was too strong, .21 too weak on the radio) */
    return (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
}
static inline uint16_t mixc(uint16_t a, uint16_t b, int t)       /* t 0..16 of b */
{
    int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31, br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    return (uint16_t)((ar + (br - ar) * t / 16) << 11 | (ag + (bg - ag) * t / 16) << 5 | (ab + (bb - ab) * t / 16));
}
static inline uint16_t lift(uint16_t c) { return mixc(c, 0xFFFF, 9); }
/* ---- b32 / b35: the frequency strip between the spectrum and the waterfall, as 710 Console (FrequencyScale.cs Ticks): round
   frequencies (1, 2 or 5 x a power of ten apart, at least 85 px), with only as many decimals as the step needs. Window from
   panel.c sc_left / sc_span. The waterfall rows move down by 17 and cover the firmware's own labels (GR0 406-414). Only in
   the normal 2D layout (y0 201, h 100): EXPAND / MULTI / 3DSS keep theirs. ---- */
volatile int strip_on; extern volatile int sc_left, sc_span;
extern unsigned lean_frames; extern volatile unsigned strip_fr;
#define STRIP_Y (301 + STRIP_DROP)
static void strip_draw(volatile uint16_t *f)
{
    volatile uint16_t *sv = fb; int sc = gclip; fb = f; gclip = 480;
    fillr(0, STRIP_Y, 800, 18, NB); fillr(0, 402, 4, 18, NB); fillr(795, 402, 5, 18, NB); fillr(0, 419, 800, 1, NB);   /* + the old labels' ends */
    if (sc_left >= 0 && sc_span >= 1000) {
        int raw = sc_span / 791 * 85 + sc_span % 791 * 85 / 791, step = 10;
        for (int k = 0; step < raw; k++) step = k % 3 == 1 ? step / 2 * 5 : step * 2;
        int dec = 3, div = 1000; while (dec < 6 && step % div) { dec++; div /= 10; }
        for (int hz = (sc_left + step - 1) / step * step; hz <= sc_left + sc_span; hz += step) {
            char t[14], *o = t, d[4]; int n = 0, m = hz / 1000000, r = hz % 1000000;
            do d[n++] = (char)('0' + m % 10); while (m /= 10);
            while (n) *o++ = d[--n];
            *o++ = '.'; for (int k = 0, p = 100000; k < dec; k++, p /= 10) *o++ = (char)('0' + r / p % 10);
            *o = 0;
            int w = text_w(&F_S, t), x = 4 + (int)((long long)(hz - sc_left) * 791 / sc_span) - w / 2;
            if (x < 5) x = 5; if (x > 794 - w) x = 794 - w;
            text(&F_S, x, STRIP_Y + (18 - F_S.caph) / 2, RGB(0xE0, 0xE2, 0xE6), t);
        }
    }
    for (int r = 0; r < 18; r++) for (int x = gl_x0; x < gl_x1; x++) { volatile uint16_t *p = f + (STRIP_Y + r) * 800 + x; *p = glass(*p); }   /* b34: the glass in front */
    fb = sv; gclip = sc;
}
/* b35: the firmware's scope layouts (sim-measured, sim/layoutlog.py): painter y0 201 h 100 normal, 201/40 MULTI,
   128/60 EXPAND, 128/50 EXPAND+MULTI; its waterfall = rows y0+h+1 .. 401 (283 with MULTI). wf_a / wf_b for panel.c lean_mcpy.
   EXPAND: the whole scope moves 22 px down (under our taller top panel) over the ATT row and filter box, which the radio
   hides in EXPAND too; waterfall rows that would pass wf_b are dropped. */
volatile int exp_on, wf_a = 290, wf_b = 419; volatile unsigned exp_fr, wf_fr;
static int med_step(int above, int w) { int d = above - w / 2; return d > w / 4 || d < -w / 4 ? d / 4 : d / 16; }   /* Q6: far off = quickly */
uint32_t lean_lv3d(uint32_t src, uint8_t *out) { return ((uint32_t (*)(uint32_t, uint32_t, uint8_t *, int))0x20157C50u)(0x2047963Cu, src, out, lv_off); }   /* 3DSS's newest line (patch_sa.py) */
void lean_spec(uint32_t fb, int y0, int x0, int w, const uint32_t *stk)
{
    int h = (int)stk[0]; uint32_t src = stk[1];
    ((void (*)(uint32_t, uint32_t, uint8_t *, int))0x20157C50u)(0x2047963Cu, src, lv, lv_off);   /* STANDALONE: the stock level routine (stock 0x2015DBA8 reaches it through 0x2013437C, offset 0); lv_off: AUTO LEVEL */
    if (h <= 30 || h > 400 || w <= 0 || x0 < 0 || x0 + w > 800) return;
    {   static unsigned last; extern volatile int att_dirty;   /* b41 (the owner): back from 3DSS (no 2D frames for a while): its grid */
        if (lean_frames - last > 15) att_dirty = 1;           /* lines are left on GR0 over the ATT row -> repaint the row */
        last = lean_frames; }
    volatile uint16_t *f = (volatile uint16_t *)fb;
    /* b25: wipe the strip the ATT row now sits in (main layer 198-219, x < 443 -> see-through): the firmware's scope
       furniture drawn before this painter each frame (marker line, scroll arrow, VFO-B ticks) never shows there */
    int expd = y0 == 128;
    if (w > 700) { wf_a = y0 + h + 1; wf_b = *(volatile uint8_t *)0x20800482u ? 283 : 401;   /* b42: the firmware's MULTI flag (was guessed from h: the 60 px tap layout looked like MULTI) */ wf_fr = lean_frames; }
    if (expd) { exp_on = 1; exp_fr = lean_frames; }
    else for (int r = 198; r < 220; r++) { volatile uint16_t *p = f + r * 800; for (int i = 0; i < 443; i++) p[i] = 0; }
    strip_on = y0 == 201 && h == 100 && w > 700; if (strip_on) strip_fr = lean_frames;
    int hf = h; y0 += 22; if (!expd) h -= 22; if (strip_on) h += STRIP_DROP;   /* 19 Dec (the owner): the strip and the foot of the grass 20 px lower, more room for the signals */
                          /* b22: the pane starts 22 px lower (the ATT row moved down); levels are 0..hf */
    /* b39 (the owner): no auto-ranging and no easing any more: the crest is the firmware's own height for the column, so LEVEL
       moves the grass and the signals as on a stock radio (the ranging cancelled LEVEL and kept recolouring signals) */
    /* b44j (the owner: "B, styled like b34 with working COLOR"): the firmware's heights (LEVEL works), eased per column as b34
       did, filled with b34's depth gradient in the colours of the COLOR scheme in use (FT_FILL, gen_ft710_pal.py) */
    int top = 5, base = h - 3, g0 = gl_x0, g1 = gl_x1; const uint16_t *FL = FT_FILL[ft_scheme(0)];
    if (!lq_ok) { for (int i = 0; i < 800; i++) Lq[i] = 0; lq_ok = 1; }
    /* 19 Dec (the owner: at LEVEL -25 the grass is almost flat): the firmware's height table gives 0 for everything below its
       threshold, though the noise is still in the raw level bytes (the waterfall shows it). So: the running median and
       spread of the raw line, and low grass drawn from each column's own distance to it. Real data, nothing invented;
       only the larger of this and the firmware's height is used, so signals and a raised LEVEL are as before.
       Raw line = what 0x20157C50 reads: 0x2047963C + 0x9C98, or + 0x9FEA (src 8 / 9 while 0x20800498 is set), inverted. */
    static int tmed;               /* Q6 codes; each column nudges them 1/64 towards itself */
    const volatile uint8_t *raw = (const volatile uint8_t *)(0x2047963Cu + ((src == 8 || src == 9) && *(volatile uint8_t *)0x20800498u ? 0x9FEAu : 0x9C98u));
    /* 19 Dec (the owner): AVERAGE has its own key, OFF / 2 / 4 / 8, and LEVEL is only level. gav = a running average of each
       column's raw level over about that many sweeps, moved along when the window slides; its grass shrinks as averaged noise does
       (1 / sqrt(2n - 1)), and act does the same to what lies within the noise in the firmware's own heights. Signals only fall back slower. la = how tall the grass is: LEVEL. */
    static uint16_t gav[800]; static int gmed = 40 << 6, tspr; static const uint8_t AV[4][4] = { { 1, 64, 2, 3 }, { 2, 37, 3, 3 }, { 4, 24, 5, 4 }, { 8, 16, 8, 6 } };
    const uint8_t *A = AV[lv_avg & 3];
    int nt = 0, ns = 0, ng = 0, tm = tmed >> 6, n = 8 + 3 * (tspr >> 6), as = mad < 64 ? 64 : mad;   /* medians: fixed within a frame, moved once at its end by how many columns lie above, or the grass bobs with them */
    int act = A[1], la = mb_set[5] < 0 ? 15 : lv_auto ? mb_set[5] - 20 : mb_set[5]; la = la >= 40 ? 64 : la < 8 ? 12 : la * 64 / 40;
    static int lleft, lspan; static unsigned lmv;
    if (sc_left != lleft) {
        int sh = lleft > 0 && sc_left > 0 && lspan == sc_span && sc_span >= 1000 ? wpx(sc_left, sc_span) - wpx(lleft, sc_span) : 0;
        if (sh > 0 && sh < 800) for (int i = 0; i < 800; i++) gav[i] = i + sh < 800 ? gav[i + sh] : (uint16_t)med;
        if (sh < 0 && sh > -800) for (int i = 799; i >= 0; i--) gav[i] = i + sh >= 0 ? gav[i + sh] : (uint16_t)med;
        lleft = sc_left; lspan = sc_span; lmv = lean_frames;
    }
    int slide = lean_frames - lmv < 6 && *(volatile uint8_t *)0x208004D1u != 0;   /* the window is sliding: no easing, or every signal drags a trail */
    for (int i = 0; i < w; i++) {
        int x = x0 + i, L = lv[x] > hf ? hf : lv[x];
        int T = L > 0 ? FT_LIFT[L * 256 / hf] >> 4 : 0; if (T > 255) T = 255;   /* lifted low end (b34 band), eased */
        /* 19 Dec (the owner): everything 40 % taller; what stands above the noise (median + 8 + 3 x its spread) doubled again.
           Above 170 of 256 squeezed, so strong peaks still differ and none is cut off flat (255 -> at most 255) */
        int dv = slide ? 1 : 3, d = T - tm;
        nt += (T << 6) > tmed; ns += ((d < 0 ? -d : d) << 6) > tspr;
        if (d <= n) { T = tm + d * act / 64; if (dv == 3) dv = A[2]; } else T = tm + n * act / 64 + (d - n) * 2;
        T = T < 0 ? 0 : T * 7 / 5; if (T > 170) { T = 170 + (T - 170) * 5 / 32; if (T > 255) T = 255; }
        int v = 255 - raw[x], e = v - (med >> 6);          /* med / mad: also for lean_line */
        med += (v << 6) > med ? 1 : -1; if (e < 0) e = -e; mad += (e << 6) > mad ? 1 : -1;
        gav[x] = (uint16_t)(gav[x] + ((v << 6) - gav[x]) / A[0]); e = gav[x] - gmed; ng += e > 0;
        int G = 6 + 14 * la / 64 + e * 14 * la / (as * 64);
        if (G > 68) G = 68; if (G < 3) G = 3; if (strip_on) G = G * 25 / 32;   /* the grass: 1 to 20 px, same height in the taller pane */
        if (G > T) { T = G; if (dv > 2) dv = 2; }
        int dq = T - Lq[x]; if (dq < 0 && dv == 3) dv = A[3]; Lq[x] = (uint8_t)(Lq[x] + (dq > 0 ? (dq + dv - 1) / dv : -((dv - 1 - dq) / dv)));
        int cq = (base << 4) - Lq[x] * ((base - top) << 4) / 256;         /* the crest row, Q4 from the top of the box */
        if (cq < top << 4) cq = top << 4; if (cq > (h - 1) << 4) cq = (h - 1) << 4;
        int cr = cq >> 4, part = 16 - (cq & 15), g = x >= g0 && x < g1;
        volatile uint16_t *p = f + y0 * 800 + x;
        for (int r = 0; r < h; r++, p += 800) {
            uint16_t col = NB;
            int fi = r * 64 / h; if (fi > 63) fi = 63;   /* b35: never past the table (EXPAND+MULTI showed a yellow row) */
            if (r > cr) col = FL[fi];
            else if (r == cr) col = mixc(NB, FL[fi], part);   /* only the soft edge (b21: no bright outline) */
            *p = g ? glass(col) : col;
        }
        for (int r = 0; r < 3; r++, p += 800) *p = g ? glass(NB) : NB;   /* the firmware's white divider under the pane: covered */
        if (!expd) { p = f + (y0 - 6) * 800 + x; for (int r = 0; r < 6; r++, p += 800) *p = NB; }   /* 220-225: the old pane top (GR0 grid) hidden */
    }
    tmed += med_step(nt, w); tspr += med_step(ns, w); gmed += med_step(ng, w);
    if (strip_on) strip_draw(f);
}
void lean_spec_s(uint32_t fb, int y0, int x0, int w, const uint32_t *stk) { lean_spec(fb, y0, x0, w, stk); }

/* ---- the waterfall rows ---- */
static inline uint16_t wglass(uint16_t v) { return glass(v); }   /* the same glass down the waterfall */
/* one waterfall row: s = the firmware's row (level codes), d = the screen, y = its row, x = its first column */
void wf_row(volatile uint16_t *d, const volatile uint16_t *s, int y, int x, int w)
{
    int a = gl_x0 - x, z = gl_x1 - x; if (a < 0) a = 0; if (z > w) z = w; if (z < a) z = a;
    int sh = w > 700 ? wf_shift(s) : 0;
    for (int i = 0; i < w; i++) {
        int j = i - sh; uint16_t c = j >= 0 && j < w && s[j] ? s[j] : NB;                 /* b40: the row is already coloured (lean_wfcol); 0 would be see-through */
        d[i] = (i >= a && i < z) ? wglass(c) : c;
    }
}
