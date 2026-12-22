# Phase 3: draw-call geometry at our hook points (args as our hooks see them). TAG/D_ substituted per run.
import sys, tempfile, collections, json
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
from unicorn.arm_const import *
from unicorn import UC_HOOK_CODE
D_ = "/root/sa/"; TAG = "setupA"
_LOG = open("/root/cold/geo_%s.txt" % TAG, "w")
def say(*a): print(*a, flush=True); print(*a, file=_LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D_ + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D_ + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
uc = r.disp.uc; ee = r.board.eeprom
st = lambda: (list(bytes(uc.mem_read(0x20402578, 16))), int.from_bytes(bytes(uc.mem_read(0x2042d550, 4)), "little"), int.from_bytes(bytes(uc.mem_read(0x2042d55c, 4)), "little"))
def tap(k, hold=0.2): r.tap(k * 133 + 66, 450); r.run(hold); r.tap(0, 0, False); r.run(1.0)
r.run(35); say("t=35 cfg/page/setup", st(), "ee 7F00:", bytes(ee.mem[0x7F00:0x7F13]).hex())
tap(0, 1.4); say("after long PAGE", st()); r.screenshot("/root/cold/swr_setupA_0.png")
tap(1); tap(1); say("after 2 taps on key 1", st()); r.screenshot("/root/cold/swr_setupA_1.png")
tap(0); r.run(6); say("after PAGE (save)", st(), "ee 7F00:", bytes(ee.mem[0x7F00:0x7F13]).hex())
tap(0); r.run(6); say("after PAGE (page 2)", st(), "ee 7F00:", bytes(ee.mem[0x7F00:0x7F13]).hex())
r.screenshot("/root/cold/swr_setupA_2.png")
open("/root/cold/eeprom_setup.bin", "wb").write(bytes(ee.mem))
say("end")
