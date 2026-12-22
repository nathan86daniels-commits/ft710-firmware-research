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
def md(): return (u8(0x208004D0), u8(0x208004D1))
while cnt()["page"] != 2: tap(0)
say("start mode (style, mode)", md())
for i in range(4):
    sent.clear(); r.tap(X(1), 450); r.run(0.2); r.tap(0, 0, False)
    seq = []
    for j in range(8): r.run(0.25); seq.append(md())
    say("D-MODE tap", i + 1, keys(), "mode over 2 s:", seq, cnt())
r.screenshot("/root/cold/swr_tdm.png")
say("end")
