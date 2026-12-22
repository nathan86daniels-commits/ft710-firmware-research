# 19 Dec: AVERAGE, AUTO LEVEL and the CW window in one run. PNGs + a log in /root/cap/lvl/
from capcommon import *
import os
D = "/root/capnew/"; S = {p[2]: int(p[0], 16) for p in (l.split() for l in open(D + "syms.txt")) if len(p) == 3}
F = [46.0]
import capcommon
r = boot(D); rf = r.scope.rf; o_line = rf.line
def line():                                                   # the noise floor moved by F (the recording band is at 46)
    b = o_line(); d = int(F[0] - 46); return bytes(max(1, min(255, v - d)) for v in b)
rf.line = line
uc = r.disp.uc; i32 = lambda n, k=0: int.from_bytes(bytes(uc.mem_read(S[n] + 4 * k, 4)), "little", signed=True); os.makedirs("/root/cap/lvl", exist_ok=True)
def shot(n): r.screenshot("/root/cap/lvl/%s.png" % n)
def say(*a): print(*a, "| page", i32("sk_page"), "avg", i32("lv_avg"), "auto", i32("lv_auto"), "off", i32("lv_off"), "level", i32("mb_set", 5), "main", r.main.stopped, r.disp.stopped, flush=True)
say("boot"); r.run(3)
for _ in range(4):
    if i32("sk_page") == 2: break
    tap(r, 66)
r.run(1); say("page 3"); shot("1_page3")
shot("2_avg4"); tap(r, 333); say("AVERAGE tap"); shot("3_popout"); tap(r, 333 - 144, 380); say("OFF picked"); r.run(1); shot("3b_avg_off"); tap(r, 333); tap(r, 333 + 144, 380); r.run(2); say("8 picked"); shot("3c_avg8")
tap(r, 600, hold=1.5, after=2); say("LEVEL held"); r.run(5); say("settled"); shot("4_auto")
F[0] = 100; r.run(3); say("floor +54"); shot("5_auto_loud"); F[0] = 20; r.run(3); say("floor -26"); shot("6_auto_quiet"); F[0] = 46; r.run(2)
r.cat("SS04+10.0;"); r.run(2); say("SS04 +10 (the manual level)")
tap(r, 600, hold=1.5, after=3); say("LEVEL held again"); shot("7_manual")

import math, random
MC = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?=", ".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. --.- .-. ... - ..- ...- .-- -..- -.-- --.. ----- .---- ..--- ...-- ....- ..... -.... --... ---.. ----. -..-. ..--.. -...-".split()))
Q = collections.deque(); CNT = [1600, 1400, 1800, 1604]; st = [0]; rng = random.Random(7); orig = r.scope.af.frame
def frame():
    b = bytearray(orig()); n = CNT[st[0] % 4]; st[0] += 1; s = [Q.popleft() if Q else int(rng.gauss(0, 300)) for _ in range(n)]
    struct.pack_into("<HH", b, 600, n, 0x77); struct.pack_into("<%dh" % n, b, 604, *s); return bytes(b)
r.scope.af.frame = frame
u = int(16000 * 1.2 / 30); k = [0] * 8000
for w, word in enumerate("CQ CQ DE N0CALL N0CALL K = N0CALL DE N0CALL GM UR RST 599 599 NAME JAN QTH KRAKOW = HW CPY? N0CALL DE N0CALL KN TNX FER CALL DR OM UR RST 579 579 RIG FT710 ANT DIPOLE UP 10M WX RAIN 73 ES GL".split()):
    k += [0] * 7 * u
    for i, ch in enumerate(word):
        if i: k += [0] * 3 * u
        for j, e in enumerate(MC[ch]):
            if j: k += [0] * u
            k += [1] * (u if e == "." else 3 * u)
g = 0.0
for n, q in enumerate(k): g = min(1, g + .0125) if q else max(0, g - .0125); Q.append(int(9000 * g * math.sin(2 * math.pi * 700 * n / 16000) + rng.gauss(0, 300)))
r.cat("MD03;"); tap(r, 66, hold=1.4); [tap(r, 733, after=.3) for _ in range(3)]; tap(r, 66); tap(r, 733); print("cw_on", i32("cw_on"), "win", i32("cw_win"))
r.run(25); shot("8_cw_part"); say("cw"); tap(r, 333); shot("9_cw_popout"); tap(r, 600, 250); r.run(30); shot("10_cw_full"); print("lines", bytes(uc.mem_read(S["ln"], 216)), "left", len(Q))
r.cat("SS0680000;"); r.cat("SS0500000;"); r.run(2); shot("11_cw_other"); tap(r, 733); r.run(1); shot("12_cw_off"); say("end")
