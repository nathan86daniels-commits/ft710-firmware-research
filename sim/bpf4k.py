# LANE-4K (21 Dec 2026): the 50-4000 Hz SSB TX BPF on a non-US region radio. D_/TAG are substituted per run (sed).
# Default pair: stock gate refuses value 6 (menu steps to 4, a stored 6 is reset to 1). 4K pair: 6 is offered and kept.
import sys, tempfile, struct
sys.path.insert(0, "system"); sys.path.insert(0, "tools"); sys.path.insert(0, "sim")
import sfl
from cosim import Radio
D_ = "/root/sa_4k/"; TAG = "bpf4k"
_LOG = open("/root/cold/geo_%s.txt" % TAG, "w")
def say(*a): print(*a, flush=True); print(*a, file=_LOG, flush=True)
f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(sfl.decode(open(D_ + "FT-710_MAIN_V0112.SFL", "rb").read()[sfl.HDR:])); f.close()
r = Radio(main_image=f.name, display_image=sfl.decode(open(D_ + "FT-710_DISPLAY_V0108.SFL", "rb").read()[sfl.HDR:]), disp_ips=300 * 10**6)
cpu = r.main.cpu
pk = lambda a, n=1: bytes(cpu.peek(a, n)); b8 = lambda a: pk(a)[0]; u32 = lambda a: struct.unpack("<I", pk(a, 4))[0]
SENT, V = 0xFFF80000, 0x9A36
def call(fn, r1=0):
    regs = [cpu.reg(i) for i in range(29)]; s = (cpu.reg(0) - 0x200) & ~0xF
    cpu.load(s, SENT.to_bytes(4, "little")); cpu.set_reg(0, s); cpu.set_reg(1, r1); cpu.set_reg(17, fn)
    done = False
    for _ in range(200000):
        cpu.run(1)
        if cpu.pc == SENT: done = True; break
    for i in range(29): cpu.set_reg(i, regs[i])
    return done
r.run(18)
say("TAG", TAG, "W=%04X 4760=%d" % ((b8(0x475E) << 8) | b8(0x475F), b8(0x4760)),
    "sites CE079/CE087/CA020/CA02E =", pk(0xFFFCE079, 2).hex(), pk(0xFFFCE087).hex(), pk(0xFFFCA020, 2).hex(), pk(0xFFFCA02E).hex())
say("MD02 ->", repr(r.cat("MD02;"))); r.run(0.5)
say("EX010113 read ->", repr(r.cat("EX010113;")), "9A36 =", b8(V))
for v in (6, 5, 4, 6):
    say("EX01011%d set ->" % (30 + v), repr(r.cat("EX01011%d;" % (30 + v))), "read ->", repr(r.cat("EX010113;")), "9A36 =", b8(V))
r.run(2); say("after 2 s: 9A36 =", b8(V), "read ->", repr(r.cat("EX010113;")))
# the menu step routine, direction byte [*0x25D60]+0x421 (0 = up, else down)
dp = u32(0x25D60) + 0x421; od = b8(dp)
for start, d in ((4, 0), (6, 0), (6, 1), (5, 0), (3, 0)):
    cpu.load(V, bytes([start])); cpu.load(dp, bytes([d])); ok = call(0xFFFCE013)
    say("menu step from %d %s -> 9A36 = %d (returned %s)" % (start, "up" if d == 0 else "down", b8(V), ok))
cpu.load(dp, bytes([od]))
# the value -> label routine: a stored 6 is shown, or reset to 1 when the region gate refuses it
for start in (6, 2):
    buf = (cpu.reg(0) - 0x800) & ~0xF; cpu.load(buf, bytes(48)); cpu.load(V, bytes([start])); ok = call(0xFFFC9FD9, buf)
    say("label for %d -> 9A36 = %d, text %r (returned %s)" % (start, b8(V), "".join(chr(c) if 32 <= c < 127 else "." for c in pk(buf, 48)), ok))
cpu.load(V, b"\x06"); r.run(2); say("stored 6, after 2 s: 9A36 =", b8(V), "read ->", repr(r.cat("EX010113;")))
say("end")
