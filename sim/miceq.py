# 19 Dec: FIX window follows the dial in MAIN (main/roll_sa.s). One boot, dial only.
import sys, tempfile
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
D = "/root/miceq/"; LOG = open("/root/cold/miceq.txt", "w")
def say(*a): print(*a, file=LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
SY = {p[2]: int(p[0], 16) for p in (l.split() for l in open(D + "syms.txt")) if len(p) == 3}
g = lambda n: int.from_bytes(bytes(r.disp.uc.mem_read(SY[n], 4)), "little", signed=True)
r.scope.rf.period = .05; r.scope.rf.floor = 40; r.scope.rf.noise = 40
r.run(20); say("booted", r.disp.stopped, r.main.stopped, r.cat("ID;"))

r.cat("FA014330000;"); r.cat("MD02;"); r.run(1)
P=lambda a,k=1:int.from_bytes(bytes(r.main.cpu.peek(a,k)),"little")
for i in range(3):
    say("EQ", P(0x9BF0), "pass done", P(0x3F085)==0, "key value", int.from_bytes(bytes(r.disp.uc.mem_read(SY["mb_set"]+16,4)),"little",signed=True), r.disp.stopped, r.main.stopped)
    r.tap(733,450); r.run(.25); r.tap(0,0,False); r.run(2)
r.screenshot("/root/cold/swr_miceq.png"); say("end")
