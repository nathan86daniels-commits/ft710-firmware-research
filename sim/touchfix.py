# 19 Dec: touch fix check (docs/display.md). One action per press, even when the panel loses contact for a moment.
# bash sim/runsa.sh touchfix.py tfix   -> RESULT lines. The sim's panel is perfect: contact loss is made by a short lift.
import sys, tempfile
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
from unicorn.arm_const import *
from unicorn import UC_HOOK_CODE
D_ = "/root/tfix/"
_LOG = open("/root/cold/geo_tfix.txt", "w")
def say(*a): print(*a, flush=True); print(*a, file=_LOG, flush=True)
SY = {p[2]: int(p[0], 16) for p in (l.split() for l in open(D_ + "syms.txt")) if len(p) == 3}
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D_ + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D_ + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
uc = r.disp.uc; sent = []
u32 = lambda a: int.from_bytes(bytes(uc.mem_read(a, 4)), "little")
u8 = lambda a: bytes(uc.mem_read(a, 1))[0]
def h(u, addr, size, ud):
    p = u.reg_read(UC_ARM_REG_R0); n = u.reg_read(UC_ARM_REG_R1)
    sent.append(bytes(u.mem_read(p, min(max(n, 1), 8))).hex(" "))
uc.hook_add(UC_HOOK_CODE, h, None, 0x201150F8, 0x201150F8)
def keys(): return [s for s in sent if s.startswith("e0 01") or s.startswith("e0 00")]
def downs(): return [s for s in sent if s.startswith("e0 01")]
def cnt(): return dict(look=u32(SY["tv_n"]), skip=u32(SY["tv_skip"]), ups=u8(0x20808BF0), dns=u8(0x20808BEF), page=u32(SY["sk_page"]), setup=u32(SY["sk_setup"]))
X = lambda k: k * 133 + 66
fails = []
def check(name, ok, info):
    say("PASS" if ok else "FAIL", name, info)
    if not ok: fails.append(name)
def tap(k, hold=0.25, after=1.2):
    r.tap(X(k), 450); r.run(hold); r.tap(0, 0, False); r.run(after)
def bounce(k, first=0.15, gap=0.03, second=0.2, after=1.2):   # a press that loses contact for `gap` s in the middle
    r.tap(X(k), 450); r.run(first); r.tap(0, 0, False); r.run(gap); r.tap(X(k) + 3, 452); r.run(second); r.tap(0, 0, False); r.run(after)

r.run(21)
t0 = u32(0x20800408); r.run(0.5); t1 = u32(0x20800408)
check("kernel clock runs", 300000 <= (t1 - t0) & 0xFFFFFFFF <= 700000, (t0, t1))
c0 = cnt(); say("start", c0)
# A: PAGE, three clean taps
p = []
for i in range(3): tap(0); p.append(cnt()["page"])
check("PAGE clean taps step once each", p == [(c0["page"] + i + 1) % 3 for i in range(3)], p)
while cnt()["page"] != 1: tap(0)
# B: SPAN (page 2 slot 4), three clean taps -> three DOWNs
sent.clear(); a = cnt()
for i in range(3): tap(4)
b = cnt(); check("SPAN clean taps: one DOWN each", len(downs()) == 3, (downs(), a, b))
check("clean taps: UPS and DOWNS up by 3", (b["ups"] - a["ups"]) % 256 == 3 and (b["dns"] - a["dns"]) % 256 == 3, (a, b))
# C: SPAN with contact lost for 30 ms in the middle -> still one DOWN, one skipped look-up
for gap in (0.02, 0.03, 0.06):
    sent.clear(); a = cnt(); bounce(4, gap=gap); b = cnt()
    check("SPAN bounce %d ms: one DOWN" % (gap * 1000), len(downs()) == 1, (keys(), "look +%d skip +%d ups +%d dns +%d" % (b["look"] - a["look"], b["skip"] - a["skip"], (b["ups"] - a["ups"]) % 256, (b["dns"] - a["dns"]) % 256)))
# D: two deliberate taps 0.3 s apart -> two DOWNs
sent.clear(); tap(4, hold=0.15, after=0.3); tap(4, hold=0.15); check("two real taps 0.3 s apart: two DOWNs", len(downs()) == 2, keys())
# E: PAGE with contact loss -> page steps once
a = cnt(); bounce(0, gap=0.03); b = cnt(); check("PAGE bounce: page steps once", b["page"] == (a["page"] + 1) % 3, (a, b))
# F: PAGE held 1.5 s -> setup; tap -> leaves setup
tap(0, hold=1.5, after=1.0); s1 = cnt()["setup"]; tap(0); s2 = cnt()["setup"]
check("PAGE hold opens setup, tap leaves it", s1 == 1 and s2 == 0, (s1, s2))
# G: page 3 D-MODE: one DOWN per tap
while cnt()["page"] != 2: tap(0)
sent.clear(); tap(1); check("D-MODE tap: one DOWN", len(downs()) == 1, keys())
sent.clear(); bounce(1, gap=0.03); check("D-MODE bounce: one DOWN", len(downs()) == 1, keys())
say("final", cnt(), "stopped", r.disp.stopped)
say("RESULT", "PASS" if not fails else "FAIL " + ", ".join(fails))
r.screenshot("/root/cold/swr_tfix.png")
