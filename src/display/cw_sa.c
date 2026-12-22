/* LANE-CW (18 Dec 2026): CW DECODE for the standalone DISPLAY (stock V01-08). Clean room: written from the stock
   disassembly (analysis/standalone/docs/, the skeptic's corrected design); nothing from SQ9PD.

   Audio: every audio-scope frame from the DSP (RSPI4 -> DMA ch4, buffers 0x60502000 / 0x60503450, 4600 bytes) carries at
   +600 a receive-audio block: u16 count, u16 status, count x int16 mono samples at 16 kHz (the stock SD recorder's
   format). The frame-end callback 0x201331DC calls 0x201331C8(frame + 600) at 0x20133284 ('bl', stock word 0xEBFFFFCF,
   asserted in patch_sa.py); that call goes through cw_af_hook below.

   Interrupt side (cw_af_copy): COPY ONLY into a .bss ring. Rules: never write 0x208000B0/B1/B2 (recorder / playback
   flags), DMAC 0xE8200000 or RSPI 0xE800E800 / 0xE800D800; never call 0x201058DC (recorder) or the stock memcpy
   0x20155180 (hooked by us); no drawing, no floats (the build is soft-float); accept only the two known buffer
   pointers (uncached alias, read exactly as passed in). The sample count is the only clock: frames vary, can be empty.

   Task side (cw_frame, from panel.c's frame tick): the decoder between the CWCORE marks is made by tools/cwlab/mkfw.py from
   tools/cwlab/core.c (19 Dec 2026, our own design; its constants were tuned on synthetic Morse and scored on other recordings,
   see the project notes). Change it there, not here. Text window: three lines over the waterfall (one line at the foot
   while MULTI is open), only while the feature is on (soft key CW DECODE, catalog id 14) and the mode is CW-L / CW-U. */
#include "gfx.h"
#define B8(a) (*(volatile uint8_t *)(a))
#define MENU_OPEN (B8(0x20800483u) != 0)

/* ---- the hook: r0 = audio block (frame + 600), lr = 0x20133288 after our bl; the stock leaf 0x201331C8 returns there */
__asm__(
    "    .section .text.cw_af_hook, \"ax\"\n"
    "    .arm\n"
    "    .global cw_af_hook\n"
    "cw_af_hook:\n"
    "    push {r0-r3, ip, lr}\n"
    "    bl cw_af_copy\n"
    "    pop {r0-r3, ip, lr}\n"
    "    ldr pc, =0x201331C8\n"
    "    .ltorg\n"
    "    .text\n");

#define RING 8192u                         /* int16 samples: 0.5 s at 16 kHz (16 KB .bss) */
static int16_t cw_pcm[RING];
static volatile uint32_t cw_wr, cw_rd;    /* one producer (the callback), one consumer (the frame tick) */
volatile int cw_run;                      /* the task wants samples (feature on, CW mode) */
volatile uint32_t cw_fr, cw_nz, cw_empty, cw_err, cw_ovf, cw_bad;   /* diagnostics: frames, non-empty, 0-count, >1998, ring full, bad ptr */
volatile uint32_t cw_lastn, cw_stat, cw_peak;

void cw_af_copy(const volatile uint16_t *blk)
{
    uint32_t a = (uint32_t)blk;
    cw_fr++;
    if (a != 0x60502258u && a != 0x605036A8u) { cw_bad++; return; }
    uint32_t n = blk[0];
    cw_lastn = n; cw_stat = blk[1];
    if (n == 0) { cw_empty++; return; }
    if (n > 1998) { cw_err++; return; }
    cw_nz++;
    if (!cw_run) return;
    uint32_t w = cw_wr;
    if (w - cw_rd + n > RING) { cw_ovf++; return; }
    const volatile uint32_t *s = (const volatile uint32_t *)(a + 4);   /* +4 is word aligned for both buffers */
    int pk = 0;
    for (uint32_t i = 0; i + 1 < n; i += 2) {
        uint32_t v = s[i >> 1]; int16_t lo = (int16_t)(v & 0xFFFF), hi = (int16_t)(v >> 16);
        cw_pcm[(w + i) & (RING - 1)] = lo; cw_pcm[(w + i + 1) & (RING - 1)] = hi;
        int m = lo < 0 ? -lo : lo; if (m > pk) pk = m;
        m = hi < 0 ? -hi : hi; if (m > pk) pk = m;
    }
    if (n & 1) { int16_t v = (int16_t)blk[2 + n - 1]; cw_pcm[(w + n - 1) & (RING - 1)] = v; if ((v < 0 ? -v : v) > pk) pk = v < 0 ? -v : v; }
    cw_peak = (uint32_t)pk;
    __asm__ volatile("" ::: "memory");
    cw_wr = w + n;
}

/* CWCORE begin (tools/cwlab/mkfw.py) */
static void memset_(void *p, unsigned n) { volatile uint8_t *q = p; while (n--) *q++ = 0; }
/* ---- DSP and decoder (task context, integers only). Rewritten 19 Dec 2026, our own design.
   16 kHz -> 4 kHz. A bank of 33 tone filters (300..1100 Hz) finds the pitch; the audio waits 0.5 s in a delay line so the pitch is known before
   the first letter is looked at. One mixer brings the tone to 0 Hz (I / Q per ms). Then twelve decoders side by side, 8 to 50 wpm: each has a
   filter of a third of its own dot, and finds the most likely run of dots, dashes and gaps for the whole stretch (dynamic programming over
   segment lengths), not mark by mark. The text comes from the one that fits best, about 1 s after it was sent. ---- */
#define NBIN 33
#define GWIN 160
#define GHOP 80
#define DLY 2048u                          /* 4 kHz samples (0.5 s) */
#define NT 12
#define HSC 64                             /* steps of scores kept (the longest segment is 56) */
#define HBP 512                            /* steps of back pointers kept */
/* made by gen_tab.py */
static const int16_t C_DIT[7] = { -979, -335, -68, 0, -48, -169, -335 };
static const int16_t C_DAH[17] = { -500, -339, -218, -130, -69, -29, -7, 0, -6, -23, -49, -83, -124, -171, -222, -279, -339 };
static const int16_t C_EG[8] = { -678, -232, -47, 0, -34, -117, -232, -368 };
static const int16_t C_CG[18] = { -86, -58, -38, -22, -12, -5, -1, 0, -1, -4, -8, -14, -21, -29, -38, -48, -58, -69 };
static const int16_t C_WG[28] = { -281, -232, -189, -151, -119, -91, -68, -49, -33, -21, -11, -5, -1, 0, -1, -4, -10, -17, -26, -37, -49, -62, -77, -93, -111, -129, -149, -169 };
static const int16_t SINQ[65] = { 0, 402, 804, 1205, 1606, 2005, 2404, 2801, 3196, 3590, 3981, 4370, 4756, 5139, 5519, 5896, 6270, 6639, 7005, 7366, 7723, 8075, 8423, 8765, 9102, 9433, 9759, 10079, 10393, 10701, 11002, 11297, 11585, 11865, 12139, 12405, 12664, 12915, 13159, 13394, 13622, 13841, 14052, 14255, 14449, 14634, 14810, 14977, 15136, 15285, 15425, 15556, 15678, 15790, 15892, 15985, 16068, 16142, 16206, 16260, 16304, 16339, 16363, 16378, 16383 };
static const int32_t GC[NBIN] = { 29197, 28590, 27939, 27246, 26510, 25733, 24917, 24062, 23170, 22243, 21281, 20286, 19261, 18205, 17121, 16011, 14876, 13719, 12540, 11342, 10126, 8895, 7650, 6393, 5126, 3851, 2571, 1286, 0, -1286, -2571, -3851, -5126 };   /* 2cos(2pi f / 4000), Q14, f = 300..1100 step 25 */

#define K_GAIN 94
#define K_INV 2710
#define K_ET 167
#define K_SAME 73
#define K_LONG 132
#define K_CHAR 459
#define K_LAG 143
#define K_SQ 1
#define K_SW 14
#define K_SA 1
#define K_SN 20
#define K_RT 1171
#define K_HU 20
#define K_HD 1
#define K_MID 29
#define K_CF 174
#define K_CG 36
#define K_NZ 64
#define K_DAH 135
#define K_ED 18
#define K_CD 1240
#define K_LMS 700
#define K_LZ 2200
#define K_FL 46
#define K_FN 24
#define K_FM 12

static const uint8_t STEP[NT] = { 4, 5, 6, 7, 8, 9, 10, 12, 14, 17, 20, 25 };   /* ms; 6 steps = one dot: 50 40 33 29 25 22 20 17 14 12 10 8 wpm */
static int16_t dly[DLY]; static uint32_t dw; static int dfill; static int32_t dacc; static int dcnt;
static int16_t gh[GWIN]; static int gp, gn; static int32_t bavg[NBIN]; static int lock, want, wantn, fhz;
static uint32_t nco; static int32_t iacc, qacc; static int mcnt; static uint32_t ci[64], cq[64], ms;      /* running sums per ms */
static struct track {
    int32_t hi, lo, cum, conf, rate, last;
    uint32_t n; int32_t cs[HSC], sm[HSC], ss[HSC], er[64]; int32_t si; uint8_t cm[HSC], bm[HBP], bs[HBP], cmh[HBP], lg[HBP]; uint8_t bi; int left;
} tk[NT];
static int cur, curn; static uint32_t emit_ms; static int unit_h, lastsp;
static uint32_t isqrt64(uint64_t v)
{
    uint64_t r = 0, b = (uint64_t)1 << 62;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return (uint32_t)r;
}
static int32_t isin(uint32_t p) { uint32_t q = p >> 30, i = p >> 24 & 63; int32_t v = q & 1 ? SINQ[64 - i] : SINQ[i]; return q & 2 ? -v : v; }
volatile uint32_t cw_ver;
static uint8_t lut[128];
static const uint8_t MC[][2] = {
    {'A', 5}, {'B', 24}, {'C', 26}, {'D', 12}, {'E', 2}, {'F', 18}, {'G', 14}, {'H', 16}, {'I', 4}, {'J', 23}, {'K', 13},
    {'L', 20}, {'M', 7}, {'N', 6}, {'O', 15}, {'P', 22}, {'Q', 29}, {'R', 10}, {'S', 8}, {'T', 3}, {'U', 9}, {'V', 17},
    {'W', 11}, {'X', 25}, {'Y', 27}, {'Z', 28}, {'0', 63}, {'1', 47}, {'2', 39}, {'3', 35}, {'4', 33}, {'5', 32},
    {'6', 48}, {'7', 56}, {'8', 60}, {'9', 62}, {'.', 85}, {',', 115}, {'?', 76}, {'/', 50}, {'=', 49}, {'+', 42},
    {'-', 97}, {':', 120} };   /* (1 << elements) | pattern, first element = most significant, dah = 1 */

static void put_ch(char c);                               /* the text window, below */
static int ilog(int32_t v) { int n = 0; uint32_t u = v < 1 ? 1u : (uint32_t)v; while (u > 31) { u >>= 1; n++; } if (u < 16) return 0; n = n * 16 + (int)(u - 16); return n > 255 ? 255 : n; }   /* 16 steps = 6 dB */
static int lref;                                           /* the strength of the letters given out lately */
static int32_t ccost(int code)                             /* a letter ends: how believable it is */
{
    if (code < 2 || code > 127 || !lut[code]) return -K_INV;
    int n = 0, c = code; while (c > 1) { c >>= 1; n++; }
    c = code == (1 << n) || code == (2 << n) - 1;          /* all dots or all dashes: what noise and a wrong speed look like */
    return -(K_CHAR + (c ? (n == 1 ? K_ET : K_SAME) + (code & 1 ? K_DAH : 0) : 0) + (n > 5 ? K_LONG : 0));
}
/* trace the best path back and give out the letters that ended more than `lag` steps ago */
static void emit(struct track *t, int T, int lag)
{
    uint32_t n = t->n; int st = t->sm[n % HSC] > t->ss[n % HSC] ? 0 : 1; struct { uint32_t e, s; uint8_t c, w; int16_t q, m; } out[40]; int no = 0, back = 0; uint8_t wide = 0;
    if (t->si > t->ss[n % HSC] && t->si > t->sm[n % HSC]) st = 2;
    while (back < HBP - 60 && no < 40) {
        if (st == 2) { int d = t->bi; wide = 1; n -= d; back += d; st = 0; if (d == 0) break; }
        else if (st == 1) { int d = t->bs[n % HBP]; if (!d) break; wide = d >= 29; if (d < 11) wide = 2; n -= d; back += d; st = 0; }
        else {
            if (wide != 2 && back > 0) { out[no].e = n; out[no].c = t->cmh[n % HBP]; out[no].s = n; out[no].q = out[no].m = 0; out[no++].w = wide; }
            int d = t->bm[n % HBP]; if (!d) break; if (no) { out[no - 1].q += t->lg[(n - d / 2) % HBP]; out[no - 1].m++; } n -= d; if (no) out[no - 1].s = n; back += d; st = 1;
        }
    }
    for (int i = no - 1; i >= 0; i--) {
        uint32_t age = (t->n - out[i].e) * STEP[T], end = ms - age, beg = ms - (t->n - out[i].s) * STEP[T];
        if ((int32_t)((beg + end) / 2 - emit_ms) <= 0) continue;                 /* its middle before the end of the last one: given out already (by another speed) */
        /* the first letter after a pause waits longer, until the speed is certain; the rest then follow at once */
        uint32_t need = (uint32_t)lag * STEP[T], cap = (HBP - 72u) * STEP[T]; if (need < K_LMS) need = K_LMS; if (end - emit_ms > 3000 && need < K_LZ) need = K_LZ; if (need > cap) need = cap;
        if (age < need) continue;
        int q = out[i].m ? out[i].q / out[i].m : 0, r = ilog(t->hi), fl = K_FL + (end - emit_ms < 1500 ? K_FM : 0); if (end - emit_ms < 4000 && lref > r) r = lref;
        if (t->conf < K_SQ || q < r - fl || q < ilog(t->lo) + K_FN) { if (ms - end > 3 * K_LZ || q >= r - fl) emit_ms = end; continue; }   /* much weaker than the station: noise before, between or after its letters */
        lref = end - emit_ms < 4000 ? lref + (q - lref) / 4 : q; emit_ms = end;
        put_ch(out[i].c < 128 && lut[out[i].c] ? (char)lut[out[i].c] : '*'); lastsp = 0; if (out[i].w) { put_ch(' '); lastsp = 1; }
    }
}
#define BAD (-1000000000)
static void tstep(int T)
{
    struct track *t = &tk[T]; int s = STEP[T]; uint32_t a = ms & 63, b = (ms - 2 * s) & 63;
    int64_t I = (int32_t)(ci[a] - ci[b]), Q = (int32_t)(cq[a] - cq[b]); int32_t e = (int32_t)isqrt64((uint64_t)(I * I + Q * Q)) / s + 1;
    /* levels: the 85 % and 25 % points of the envelope, quick up and slow down */
    int32_t u = t->hi / (800 / s) + 1; t->hi += e > t->hi ? K_HU * u : -K_HD * u; if (t->hi < 8) t->hi = 8;
    u = t->lo / (2000 / s) + 1; t->lo += e > t->lo ? 5 * u : -15 * u; if (t->lo < 2) t->lo = 2;
    /* the levels run K_ED steps ahead of the letters, so the first one is judged with the right levels too */
    t->er[t->n & 63] = e; e = t->er[(t->n - K_ED) & 63];
    t->lg[(t->n + 1) % HBP] = (uint8_t)ilog(e);
    int32_t hi = t->hi, lo = t->lo, mid = lo + (hi - lo) * K_MID / 64, hf = hi > lo ? (hi - lo) / 2 + 1 : 1, z = (e - mid) * 256 / hf; if (z > 320) z = 320; if (z < -320) z = -320;
    int32_t cf = hi * 64 / lo - K_CF; if (cf < 0) cf = 0; if (cf > 400) cf = 400; t->conf += cf > t->conf ? (cf - t->conf) * s / 60 + 1 : (cf - t->conf) * s / K_CD;
    int32_t g = 30 + cf * K_CG / 16; if (g > 256) g = 256; z = z * g / 256; z -= (256 - g) * K_NZ / 256; z = z * K_GAIN / 256;
    uint32_t n = ++t->n, k = n % HSC; t->cum += z; t->cs[k] = t->cum;
    int32_t best = BAD, v; int bd = 0, bc = 1, d;
#define CS(x) (t->cs[(n - (x)) % HSC])
    for (d = 3; d <= 9; d++) if ((v = t->ss[(n - d) % HSC] + t->cum - CS(d) + C_DIT[d - 3]) > best) { best = v; bd = d; bc = 0; }
    for (d = 11; d <= 27; d++) if ((v = t->ss[(n - d) % HSC] + t->cum - CS(d) + C_DAH[d - 11]) > best) { best = v; bd = d; bc = 1; }
    {   uint32_t p = n - bd; int d0 = t->bs[p % HBP], pc = d0 >= 3 && d0 < 11 ? t->cmh[(p - d0) % HBP] : 1;   /* a gap inside the letter: its code goes on */
        int c2 = pc * 2 + bc; if (c2 > 255) c2 = 255; t->cm[k] = t->cmh[n % HBP] = (uint8_t)c2; t->sm[k] = best; t->bm[n % HBP] = (uint8_t)bd; }
    best = BAD; bd = 0;
    for (d = 3; d <= 10; d++) if (t->cm[(n - d) % HSC] < 64 && ((v = t->sm[(n - d) % HSC] - t->cum + CS(d) + C_EG[d - 3]) > best)) { best = v; bd = d; }
    for (d = 11; d <= 28; d++) if ((v = t->sm[(n - d) % HSC] - t->cum + CS(d) + C_CG[d - 11] + ccost(t->cm[(n - d) % HSC])) > best) { best = v; bd = d; }
    for (d = 29; d <= 56; d++) if ((v = t->sm[(n - d) % HSC] - t->cum + CS(d) + C_WG[d - 29] + ccost(t->cm[(n - d) % HSC])) > best) { best = v; bd = d; }
    /* silence: any length */
    int32_t sj = t->si - z, en = t->sm[(n - 56) % HSC] - t->cum + CS(56) - 256 + ccost(t->cm[(n - 56) % HSC]);
    if (en > sj) { t->si = en; t->bi = 56; } else { t->si = sj; if (t->bi && t->bi < 250) t->bi++; else t->bi = 0; }
    if (t->si > best) { best = t->si; bd = t->bi; }
    t->ss[k] = best; t->bs[n % HBP] = (uint8_t)bd;
    v = best > t->sm[k] ? best : t->sm[k]; int32_t r = (v - t->last) * 16; t->last = v; t->rate += (r - t->rate) * s / K_RT + (r > t->rate ? 1 : -1);
    if (v > 500000000) { for (int i = 0; i < HSC; i++) { t->sm[i] -= v; t->ss[i] -= v; } t->si -= v; t->last = 0; }
}
static void bank(void)                                     /* every 20 ms: which pitch */
{
    int best = 0;
    for (int k = 0; k < NBIN; k++) {
        int32_t c = GC[k], s1 = 0, s2 = 0;
        for (int j = 0, p = gp; j < GWIN; j++) { int32_t s0 = gh[p] + (int32_t)(((int64_t)c * s1) >> 14) - s2; s2 = s1; s1 = s0; if (++p == GWIN) p = 0; }
        int64_t pw = (int64_t)s1 * s1 + (int64_t)s2 * s2 - (((int64_t)c * s1) >> 14) * s2; int32_t m = (int32_t)isqrt64(pw < 0 ? 0 : (uint64_t)pw);
        bavg[k] += (m - bavg[k]) / (m > bavg[k] ? 16 : 48); if (bavg[k] > bavg[best]) best = k;
    }
    if (best == want) wantn++; else { want = best; wantn = 0; }
    int near = best - lock; if (near < 0) near = -near;
    if (near <= 1 ? wantn > 3 : wantn > 8 && bavg[best] > bavg[lock] + bavg[lock] / 4) lock = best;
    if (lock > 0 && lock < NBIN - 1) {                      /* between the filters */
        int32_t l = bavg[lock - 1], m = bavg[lock], r = bavg[lock + 1], den = 2 * m - l - r, o = den > 0 ? (int32_t)((int64_t)(r - l) * 12 / den) : 0; if (o > 12) o = 12; if (o < -12) o = -12;
        int f = 300 + 25 * lock + o; fhz += f > fhz + 30 || f < fhz - 30 ? f - fhz : (f - fhz) / 4;
    } else fhz = 300 + 25 * lock;
}
static void msec(void)
{
    ms++; ci[ms & 63] = ci[(ms - 1) & 63] + (uint32_t)iacc; cq[ms & 63] = cq[(ms - 1) & 63] + (uint32_t)qacc; iacc = qacc = 0;
    for (int T = 0; T < NT; T++) if (--tk[T].left <= 0) { tk[T].left = STEP[T]; tstep(T); }
    if (ms % 40) return;
    int b = 0; for (int T = 1; T < NT; T++) if (tk[T].rate > tk[b].rate) b = T;
    if (b != cur && tk[b].rate > tk[cur].rate + (tk[cur].rate > 0 ? tk[cur].rate : 0) * K_SW / 256 + K_SA) { if (++curn > K_SN || ms - emit_ms > 3500 + K_LZ) { cur = b; curn = 0; } } else curn = 0;
    unit_h = STEP[cur] * 6 / 4; emit(&tk[cur], cur, K_LAG);
}
static void dsp_reset(void)
{
    memset_(tk, sizeof tk); memset_(bavg, sizeof bavg); memset_(ci, sizeof ci); memset_(cq, sizeof cq); memset_(gh, sizeof gh);
    dw = 0; dfill = 0; dacc = dcnt = gp = gn = 0; lock = want = 16; wantn = 0; fhz = 700; nco = 0; iacc = qacc = 0; mcnt = 0; ms = 0; emit_ms = 0; cur = 6; curn = 0; unit_h = 15; lastsp = 1;
    for (int T = 0; T < NT; T++) { for (int i = 0; i < HSC; i++) tk[T].sm[i] = BAD / 2; tk[T].hi = 60; tk[T].lo = 30; tk[T].n = HBP; }
}
static void dsp_run(void)
{
    uint32_t w = cw_wr, r = cw_rd;
    if (w - r > RING / 2) { cw_rd = w; dsp_reset(); return; }   /* fell behind: skip forward, start again */
    for (; r != w; r++) {
        dacc += cw_pcm[r & (RING - 1)]; if (++dcnt < 4) continue;
        int16_t x = (int16_t)(dacc / 4); dacc = 0; dcnt = 0;
        gh[gp] = x; if (++gp == GWIN) gp = 0; if (++gn >= GHOP) { gn = 0; bank(); }
        int16_t o = dly[dw % DLY]; dly[dw++ % DLY] = x; if (dfill < (int)DLY) { dfill++; continue; }
        nco += (uint32_t)fhz * 1073742u; iacc += o * isin(nco + 0x40000000u) >> 12; qacc += o * isin(nco) >> 12;
        if (++mcnt == 4) { mcnt = 0; msec(); }
    }
    cw_rd = w;
}
/* CWCORE end */

/* ---- the text window (main layer): 19 Dec (the owner: the box and the text were very small, and only one line): three lines of
   26 px lettering over the waterfall; pitch and speed at the left. With MULTI open its panels are there: one line at the foot. ---- */
volatile int cw_on;                          /* the soft key */
volatile int cw_win;                         /* the first row of the window while it is on screen (0 = not): panel.c keeps the scope's rows off it */
#define NL 3
#define LH 24
#define TX0 84                               /* the text's left edge */
#define WBG  RGB(10, 11, 14)
#define WEDGE RGB(58, 60, 64)
#define TRED RGB(0xFF, 0x40, 0x00)
#define INK  RGB(0xFF, 0xFF, 0xFF)
#define GREY RGB(0x9A, 0x9E, 0xA4)
#define ONE (B8(0x20800482u) != 0)           /* MULTI */
#define WY (ONE ? 396 : 420 - (NL * LH + 3))
static char ln[NL][72]; static uint8_t lc[NL];   /* the lines, oldest first; text goes into the last one */
static int ch_w(char c) { char t[2] = { c, 0 }; return c == '*' ? 10 : text_w(&F_CW, t); }
static int ln_w(int k) { int w = 0; for (int i = 0; i < lc[k]; i++) w += ch_w(ln[k][i]); return w; }
static void ln_clear(void) { for (int k = 0; k < NL; k++) lc[k] = 0; cw_ver++; }
static void put_ch(char c)
{
    int k = NL - 1; cw_ver++;
    if (c == ' ' && lc[k] == 0) return;
    if (lc[k] >= 70 || ln_w(k) + ch_w(c) > 792 - TX0) {    /* full: everything up one line; a word just begun goes along */
        int n = lc[k], p = n; while (p > 0 && ln[k][p - 1] != ' ') p--;
        if (c == ' ' || p == 0 || n - p > 12) p = n;
        for (int j = 0; j + 1 < NL; j++) { for (int i = 0; i < lc[j + 1]; i++) ln[j][i] = ln[j + 1][i]; lc[j] = lc[j + 1]; }
        lc[k - 1] = (uint8_t)p; int m = 0; for (int i = p; i < n; i++) ln[k][m++] = ln[k][i]; lc[k] = (uint8_t)m;
        if (c == ' ' && m == 0) return;
    }
    ln[k][lc[k]++] = c;
}
void cw_toggle(void)
{
    extern volatile int sk_dirty;
    cw_on = !cw_on; sk_dirty = 1;
    if (cw_on) ln_clear();
}
static void ln_draw(int x, int y, int k, int from)
{
    for (int i = from; i < lc[k]; i++) {
        char c = ln[k][i]; char t[2] = { c, 0 };
        if (c == '*') fillr(x + 2, y + F_CW.caph / 2 - 2, 5, 5, GREY); else text(&F_CW, x, y, INK, t);
        x += ch_w(c);
    }
}
static int why;                               /* 1 no audio frames, 2 frames but all empty (cw_frame, every 64 ticks) */
static char *put_n(char *o, int v) { char d[6]; int n = 0; do d[n++] = (char)('0' + v % 10); while ((v /= 10) && n < 5); while (n) *o++ = d[--n]; return o; }
static void win_draw(volatile uint16_t *f)
{
    volatile uint16_t *sv = fb; int sc = gclip, wy = WY; fb = f; gclip = 420;
    fillr(0, wy, 800, 1, WEDGE); fillr(0, wy + 1, 800, 419 - wy, WBG);
    char hz[12], wp[12], *o = put_n(hz, fhz); const char *s;
    for (s = " Hz"; *s; ) *o++ = *s++; *o = 0;
    o = put_n(wp, 200 / STEP[cur]); for (s = " WPM"; *s; ) *o++ = *s++; *o = 0;
    if (why) { for (o = hz, s = "NO"; *s; ) *o++ = *s++; *o = 0; for (o = wp, s = "AUDIO"; *s; ) *o++ = *s++; *o = 0; }
    int dy = (LH - F_CW.caph) / 2 + 1, sy = (LH - F_BG.caph) / 2 + 1;
    if (wy > 380) {                           /* MULTI: the newest part of the last line */
        int i = lc[NL - 1], w = 0; while (i > 0 && w + ch_w(ln[NL - 1][i - 1]) <= 792 - TX0) w += ch_w(ln[NL - 1][--i]);
        text(&F_BG, 8, wy + sy, GREY, wp); ln_draw(TX0, wy + dy, NL - 1, i);
    } else {
        text(&F_BG, 8, wy + sy, TRED, "CW"); text(&F_BG, 8, wy + LH + sy, GREY, hz); text(&F_BG, 8, wy + 2 * LH + sy, GREY, wp);
        for (int k = 0; k < NL; k++) ln_draw(TX0, wy + 1 + k * LH + dy, k, 0);
    }
    fb = sv; gclip = sc;
}
void cw_frame(uint32_t f, int b, int mode, int can_show)   /* panel.c panel_draw, every frame, buffer b (0/1) */
{
    static int ready; static uint32_t drawn[2], ver_d[2]; static unsigned n_tick;   /* drawn: the window's first row in that buffer */
    if (!ready) { for (unsigned i = 0; i < sizeof MC / sizeof MC[0]; i++) lut[MC[i][1]] = MC[i][0]; ready = 1; }
    int cwm = mode == 2 || mode == 3;
    int run = cw_on && cwm;
    if (run && !cw_run) { cw_rd = cw_wr; dsp_reset(); }
    cw_run = run;
    if (run) dsp_run(); else cw_rd = cw_wr;
    int show = run && can_show && b >= 0 && b < 2, wy = WY;
    volatile uint16_t *p = (volatile uint16_t *)f;
    if (b >= 0 && b < 2 && drawn[b] && (!show || drawn[b] != (uint32_t)wy)) {
        if (!MENU_OPEN) for (int i = (int)drawn[b] * 800; i < 420 * 800; i++) p[i] = 0;   /* see-through again */
        drawn[b] = 0;
    }
    if (!show) { cw_win = 0; return; }
    cw_win = wy;
    n_tick++;
    { static uint32_t fr0, nz0; static unsigned age; if (++age >= 64) { int w = cw_fr == fr0 ? 1 : cw_nz == nz0 ? 2 : 0; if (w != why) { why = w; cw_ver++; } fr0 = cw_fr; nz0 = cw_nz; age = 0; } }
    if (drawn[b] && ver_d[b] == cw_ver && (n_tick & 31) && p[wy * 800] == WEDGE && p[419 * 800 + 799] == WBG && p[(wy + 2) * 800 + 2] == WBG && p[(wy + 12) * 800 + 797] == WBG) return;
    win_draw(p); drawn[b] = (uint32_t)wy; ver_d[b] = cw_ver;
}
