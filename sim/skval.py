# Phase 3: draw-call geometry at our hook points (args as our hooks see them). TAG/D_ substituted per run.
import sys, tempfile, collections, json
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
from unicorn.arm_const import *
from unicorn import UC_HOOK_CODE
D_ = "/root/sa/"; TAG = "skval"
_LOG = open("/root/cold/geo_%s.txt" % TAG, "w")
def say(*a): print(*a, flush=True); print(*a, file=_LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D_ + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D_ + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
import struct
uc = r.disp.uc
rd6 = lambda: list(struct.unpack("<6i", bytes(uc.mem_read(0x20401ed0, 24))))
r.run(20); say("t=20 mb_set", rd6())
for c in ("PC050;", "MG030;", "AO070;", "PL040;", "PR01;", "SS04-10.0;"): r.cat(c); r.run(0.3)
for k in range(6): r.run(5); say("t", round(r.disp.now), "mb_set", rd6())
r.screenshot("/root/cold/swr_skval.png"); say("end")
