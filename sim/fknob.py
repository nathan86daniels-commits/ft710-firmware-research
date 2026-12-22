# Phase 3: draw-call geometry at our hook points (args as our hooks see them). TAG/D_ substituted per run.
import sys, tempfile, collections, json
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
from unicorn.arm_const import *
from unicorn import UC_HOOK_CODE
D_ = "/root/sa/"; TAG = "fknob"
_LOG = open("/root/cold/geo_%s.txt" % TAG, "w")
def say(*a): print(*a, flush=True); print(*a, file=_LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D_ + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D_ + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
def tap(x, y): r.tap(x, y); r.run(0.3); r.tap(0, 0, False); r.run(1.2)
r.run(20); tap(200, 450); r.run(1.5)
r.tap_key("FUNC"); r.run(2.0)
r.turn("func", 1); r.run(1.0); r.screenshot("/root/cold/swr_fk_0.png"); say("knob +1", r.disp.stopped)
r.turn("func", 8); r.run(1.0); r.screenshot("/root/cold/swr_fk_1.png"); say("knob +9", r.disp.stopped)
tap(400, 300); r.run(1.0); r.screenshot("/root/cold/swr_fk_2.png"); say("tap BK-IN", r.disp.stopped)
r.tap_key("FUNC"); r.run(2); r.screenshot("/root/cold/swr_fk_3.png"); say("closed", r.disp.stopped)
say("end")
