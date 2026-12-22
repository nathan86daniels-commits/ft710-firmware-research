# tables for cw2: segment length costs (Q8) in steps, 6 steps = 1 unit; sine table
import math, sys
P = dict(sdit=.30, sdah=.22, seg=.36, scg=.38, swg=.40, pc=0.0)
for a in sys.argv[1:]: k, v = a.split("="); P[k] = float(v)
def tab(lo, hi, c, s, g=256): return [int(round(-g * min(6, (math.log(d / c) ** 2) / (2 * s * s)))) for d in range(lo, hi + 1)]
print("/* made by gen_tab.py */")
for n, t in (("C_DIT", tab(3, 9, 6, P["sdit"])), ("C_DAH", tab(11, 27, 18, P["sdah"])), ("C_EG", tab(3, 10, 6, P["seg"])), ("C_CG", tab(11, 28, 18, P["scg"])), ("C_WG", tab(29, 56, 42, P["swg"]))): print("static const int16_t %s[%d] = { %s };" % (n, len(t), ", ".join(map(str, t))))
print("static const int16_t SINQ[65] = { %s };" % ", ".join(str(int(round(16383 * math.sin(math.pi / 2 * i / 64)))) for i in range(65)))
print("static const int32_t GC[NBIN] = { %s };   /* 2cos(2pi f / 4000), Q14, f = 300..1100 step 25 */" % ", ".join(str(int(round(32768 * math.cos(2 * math.pi * (300 + 25 * k) / 4000)))) for k in range(33)))
