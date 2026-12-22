# Phase 3: draw-call geometry at our hook points (args as our hooks see them). TAG/D_ substituted per run.
import sys, tempfile, collections, json
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
from unicorn.arm_const import *
from unicorn import UC_HOOK_CODE
D_ = "/root/sa/"; TAG = "skp"
_LOG = open("/root/cold/geo_%s.txt" % TAG, "w")
def say(*a): print(*a, flush=True); print(*a, file=_LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D_ + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D_ + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
from unicorn import UC_HOOK_CODE
uc = r.disp.uc; sent = []
def h(u, addr, size, ud):
    p = u.reg_read(UC_ARM_REG_R0); n = u.reg_read(UC_ARM_REG_R1)
    sent.append(bytes(u.mem_read(p, min(max(n, 1), 8))).hex(" "))
uc.hook_add(UC_HOOK_CODE, h, None, 0x201150F8, 0x201150F8)
n = [0]
def shot(t): r.screenshot("/root/cold/swr_skp_%d.png" % n[0]); say("shot", n[0], t, "stopped", r.disp.stopped); n[0] += 1
def tap(k, name):
    sent.clear(); x = k * 133 + 66; r.tap(x, 450); r.run(0.3); r.tap(0, 0, False); r.run(1.5)
    say(name, "slot", k, "->", [s for s in sent if s.startswith("e0")])
r.run(21); shot("page 1 at start")
tap(1, "p1 RF POWER"); shot("after RF POWER")
tap(0, "PAGE"); shot("page 2")
tap(1, "p2 3DSS"); shot("after 3DSS (2D now?)")
tap(2, "p2 MULTI"); shot("after MULTI")
tap(2, "p2 MULTI again")
tap(0, "PAGE"); shot("page 3")
tap(1, "p3 D-MODE"); shot("after D-MODE")
tap(4, "p3 LEVEL"); shot("after LEVEL")
tap(5, "p3 SWR SCAN (placeholder)")
tap(0, "PAGE"); shot("page 1 again")
say("end")
