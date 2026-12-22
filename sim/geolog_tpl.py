# Phase 3: draw-call geometry at our hook points (args as our hooks see them). TAG/D_ substituted per run.
import sys, tempfile, collections, json
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
from unicorn.arm_const import *
from unicorn import UC_HOOK_CODE
D_ = "@D@"; TAG = "@TAG@"
_LOG = open("/root/cold/geo_%s.txt" % TAG, "w")
def say(*a): print(*a, flush=True); print(*a, file=_LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D_ + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D_ + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
uc = r.disp.uc
R = lambda q: uc.reg_read(q)
def stk(i): return int.from_bytes(bytes(uc.mem_read(R(UC_ARM_REG_SP) + 4 * i, 4)), "little")
cur = {"name": None}; calls = collections.defaultdict(collections.Counter)
def h(u, addr, size, kind):
    if cur["name"] is None: return
    fb = R(UC_ARM_REG_R0)
    if kind == "spr":   k = ("spr", fb, R(UC_ARM_REG_R1) & 0xFFFF, R(UC_ARM_REG_R2) & 0xFFFF, R(UC_ARM_REG_R3), R(UC_ARM_REG_LR))
    elif kind == "fill": k = ("fill", fb, R(UC_ARM_REG_R2) & 0xFFFF, R(UC_ARM_REG_R3) & 0xFFFF, stk(0) & 0xFFFF, stk(1) & 0xFFFF, R(UC_ARM_REG_R1) & 0xFFFF, R(UC_ARM_REG_LR))
    elif kind == "clear": k = ("clear", fb, R(UC_ARM_REG_R1) & 0xFFFF, R(UC_ARM_REG_R2) & 0xFFFF, R(UC_ARM_REG_R3) & 0xFFFF, stk(0) & 0xFFFF, R(UC_ARM_REG_LR))
    elif kind == "blit": k = ("blit", fb, R(UC_ARM_REG_R1) & 0xFFFF, R(UC_ARM_REG_R2) & 0xFFFF, stk(0) & 0xFFFF, stk(1) & 0xFFFF, R(UC_ARM_REG_R3), R(UC_ARM_REG_LR))
    elif kind == "text": k = ("text", fb, R(UC_ARM_REG_R2) & 0xFFFF, R(UC_ARM_REG_R3) & 0xFFFF, R(UC_ARM_REG_R1), R(UC_ARM_REG_LR))
    elif kind == "spec": k = ("spec", fb, R(UC_ARM_REG_R1), R(UC_ARM_REG_R2), R(UC_ARM_REG_R3), stk(0), R(UC_ARM_REG_LR))
    elif kind == "vline": k = ("vline", fb, R(UC_ARM_REG_R1) & 0xFFFF, R(UC_ARM_REG_R2) & 0xFFFF, R(UC_ARM_REG_R3) & 0xFFFF, stk(1) & 0xFFFF, R(UC_ARM_REG_LR))
    calls[cur["name"]][k] += 1
for a, kind in ((0x201358D4, "spr"), (0x20135658, "fill"), (0x201355BC, "clear"), (0x20135534, "blit"), (0x20135DD4, "text"), (0x2015DB80, "spec"), (0x20135AD8, "vline")):
    uc.hook_add(UC_HOOK_CODE, h, kind, a, a)
def tap(x, y): r.tap(x, y); r.run(0.3); r.tap(0, 0, False); r.run(1.2)
def grab(name, secs):
    cur["name"] = name; r.run(secs); cur["name"] = None
    r.screenshot("/root/cold/swr_geo%s_%s.png" % (TAG, name)); say(name, "calls", len(calls[name]), "stopped", r.disp.stopped)
r.run(18); r.cat("FA014169800;"); r.cat("SS0640000;"); r.cat("SS0560000;"); r.run(3)
grab("main", 1.0)
r.tap_key("FUNC"); r.run(2.0); grab("func", 1.0)
r.tap_key("FUNC"); r.run(2.0); grab("back", 0.5)
json.dump({n: [[list(k), c] for k, c in v.items()] for n, v in calls.items()}, open("/root/cold/geo_%s.json" % TAG, "w"))
say("end")
