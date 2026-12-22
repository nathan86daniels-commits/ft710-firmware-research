# 19 Dec: FIX window follows the dial in MAIN (main/roll_sa.s). One boot, dial only.
import sys, tempfile
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
D = "/root/glide/"; LOG = open("/root/cold/glide.txt", "w")
def say(*a): print(*a, file=LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
SY = {p[2]: int(p[0], 16) for p in (l.split() for l in open(D + "syms.txt")) if len(p) == 3}
g = lambda n: int.from_bytes(bytes(r.disp.uc.mem_read(SY[n], 4)), "little", signed=True)
r.scope.rf.period = .05; r.scope.rf.floor = 40; r.scope.rf.noise = 40
r.run(20); say("booted", r.disp.stopped, r.main.stopped, r.cat("ID;"))
r.cat("FA014330000;"); r.cat("MD02;"); r.cat("SS0570000;"); r.cat("SS06A0000;"); r.cat("SS0560000;"); r.cat("FD002014200000;"); r.add_station(14325000, 60); r.add_station(14360000, 50); r.run(2.5)
def st(t): say(t, r.cat("FA;"), r.cat("FD002;"), r.cat("SS05;"), "left", g("sc_left"), "glass", g("gl_x0"), g("gl_x1"), r.disp.stopped, r.main.stopped)
st("start")
f0 = 14330000
for i in range(40):
    f0 += 1000; r.main_cat.feed(b"FA%09d;" % f0); r.run(.05)
    if i % 5 == 4: say(i, f0, "left", g("sc_left"), "glass", g("gl_x0"), g("gl_x1"))
r.screenshot("/root/cold/swr_glide_0.png"); r.run(1.2); r.screenshot("/root/cold/swr_glide_3.png"); st("up 40 kHz")

P=lambda a,k=1:int.from_bytes(bytes(r.main.cpu.peek(a,k)),"little")
def tap(x,y=450): r.tap(x,y); r.run(.25); r.tap(0,0,False); r.run(.8)
def lv(t): say(t, r.cat("SS04;"), "mirror", P(0x3F078), "key shows", int.from_bytes(bytes(r.disp.uc.mem_read(SY["mb_set"]+20,4)),"little",signed=True), "knob", P(0x464F+22394), "scr", hex(r.disp.uc.mem_read(0x208F0B2A,1)[0]), "tc", hex(g("lean_tc")), r.disp.stopped, r.main.stopped)
lv("A 20m"); r.cat("SS04-30.0;"); r.run(1.5); lv("A -30"); r.cat("VS1;"); r.run(1.5); lv("VFO-B"); r.cat("SS04-12.0;"); r.run(1.5); lv("B -12")
tap(200); lv("tapped RF POWER"); tap(733); lv("tapped LEVEL"); r.disp.panel.turn("func",3,run=r.run); r.run(1.5); lv("FUNC knob +3")
r.screenshot("/root/cold/swr_glide_1.png"); say("end")
