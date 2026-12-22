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
/*TABLES*/
/*PARAMS*/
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
#define TXT 96
static char txt[TXT]; static int ntxt; static volatile uint32_t cw_ver;
static uint8_t lut[128];
/*MORSE*/
static void put_ch(char c)
{
    if (ntxt == TXT) { for (int i = 1; i < TXT; i++) txt[i - 1] = txt[i]; ntxt--; }
    txt[ntxt++] = c; cw_ver++;
}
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
