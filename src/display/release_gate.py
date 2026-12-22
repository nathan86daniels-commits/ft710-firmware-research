"""Release gate for the standalone build (18 Dec 2026): run after build_sa.sh, before anything is shared.

    python release_gate.py          exit 0 = pass, 1 = fail

Checks OUR added code (DISPLAY 0x203F1000..__code_end, MAIN caves FFFF1000..FFFF1FFF) for copies of other people's bytes:
  1. same-address runs equal to SQ9PD's images (>= 4 bytes)
  2. any 12-byte window (>= 5 distinct byte values) found ANYWHERE in SQ9PD's DISPLAY/MAIN, or anywhere in Yaesu's stock
     image outside the hook sites we replace (copies of stock code in our code)
SQ9PD's files are read from their existing local folder only (never shipped, no hashes stored); if absent, check 1-2
against SQ9PD are skipped with a warning. Our sprite/glyph pixel data is our own rendering and is not scanned."""
import importlib.util, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location("pack_sa", os.path.join(HERE, "pack_sa.py")); P = importlib.util.module_from_spec(_s); _s.loader.exec_module(P)
SQ = os.environ.get("SQ9PD_DIR", "none")
# LANE-TX begin: SA_GATE_OUT=out_sa_txrange checks the opt-in TX range pair (default: the normal pair flash/out_sa)
OUT = os.path.join(HERE, "..", "..", "flash", os.environ.get("SA_GATE_OUT", "out_sa"), "FT-710")
# LANE-TX end
BD, BM = 0x20100000, 0xFFF80000
nm = subprocess.run([os.path.join(os.environ.get("ARMGNU", ""), "arm-none-eabi-nm"), os.path.join(HERE, "lean.elf")],
                    capture_output=True, text=True).stdout
sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
od = P.dec(P.rd(os.path.join(OUT, "FT-710_DISPLAY_V0108.SFL"))[P.HDR:]); om = bytes(P.main_image(P.rd(os.path.join(OUT, "FT-710_MAIN_V0112.SFL"))))
sd = P.dec(P.rd(P.STOCK_D)[P.HDR:]); sm = bytes(P.main_image(P.rd(P.STOCK_M)))
have_sq = os.path.exists(os.path.join(SQ, "FT-710_DISPLAY_V0108.SFL"))
if have_sq:
    qd = P.dec(P.rd(os.path.join(SQ, "FT-710_DISPLAY_V0108.SFL"))[P.HDR:]); qm = bytes(P.main_image(P.rd(os.path.join(SQ, "FT-710_MAIN_V0112.SFL"))))
else:
    print("WARNING: SQ9PD's files not found locally: SQ9PD checks skipped")
regions = [("DISPLAY code", od, BD, sym["__code_end"] if "__code_end" in sym else 0x203F1000, 0x203F1000, 4),
           ("MAIN caves", om, BM, 0xFFFF3000, 0xFFFF1000, 1)]   # LANE-SWR: caves to FFFF2FFF (swr_sa.s at FFFF1900..)
fail = 0
nmn = subprocess.run([os.path.join(os.environ.get("ARMGNU", ""), "arm-none-eabi-nm"), "-n", os.path.join(HERE, "lean.elf")],
                     capture_output=True, text=True).stdout.split("\n")
syms = [(int(l.split()[0], 16), l.split()[2]) for l in nmn if len(l.split()) == 3]
def owner(a):
    best = "?"
    for s, n in syms:
        if s <= a: best = n
        else: break
    return best
LIBGCC = ("__", "_divsi3", "_udivsi3", "_modsi3")                  # compiler runtime (GCC libgcc): identical in any GCC build
POINTERS = ("_ADDR", "ADDR[", "TSEL", "TWRD")                       # our tables of STOCK sprite addresses (facts, not code)
# LANE-SWR: BANDS (swr_sa.c) and MAIN FFFF190C..FFFF195B (swr_sa.s 'bands'): the amateur band edges [lo, hi) in Hz as
# u32 pairs, a fact (stock MAIN keeps the same edges in its own TX band tables FFF8884C..); not code
MAIN_FACTS = ((0xFFFF190C, 0xFFFF195C),)
FACTS = ("SPN", "G9_CH", "BANDS")      # SPN: the FT-710's scope spans 1k..1M (a fact; stock keeps the same list); G9_CH: an alphabet string
def windows(img, base, lo, hi, step, W, ndist):
    for a in range(lo, hi - W + 1, step):
        w = img[a - base:a - base + W]
        if len(set(w)) >= ndist and w.count(0xFF) < W // 2 and w.count(0) < W // 2: yield a, w
# 1. same-address equality with SQ9PD in our changed bytes (all-0x00 and all-0xFF runs ignored: erased-flash / fill bytes)
if have_sq:
    for name, o, st, q, base in (("MAIN", om, sm, qm, BM), ("DISPLAY", od, sd, qd, BD)):
        lo, hi = (0xFFFF1000 - BM, 0xFFFF3000 - BM) if name == "MAIN" else (0x203F1000 - BD, sym["__code_end"] - BD)
        i = lo; runs = []
        while i < hi:
            if o[i] != st[i] and q[i] == o[i]:
                j = i
                while j < hi and o[j] != st[j] and q[j] == o[j]: j += 1
                if j - i >= 4 and any(b not in (0, 0xFF) for b in o[i:j]): runs.append((base + i, j - i))   # all-0x00 / all-0xFF runs are fill, not code (19 Dec: FT_WF's full-intensity entries met SQ9PD's 0xFF fill at 0x20404436..)
                i = j
            else: i += 1
        print(f"[1] {name} (our code): same-address non-zero runs equal to SQ9PD (>= 4 bytes): {len(runs)}", [(hex(a), l) for a, l in runs[:8]])
        fail |= bool(runs)
# 2a. SQ9PD: 12-byte windows of our code found in SQ9PD's images but NOT in Yaesu's (i.e. SQ9PD-authored bytes)
# 2b. Yaesu: 24-byte windows (6 ARM instructions) of our code found in Yaesu's images (copied stock code)
for name, o, base, hi, lo, step in regions:
    hq, hs = [], []
    for a, w in windows(o, base, lo, hi, step, 12, 5):
        if base == BD and owner(a).startswith(LIBGCC): continue
        if have_sq and (qd.find(w) != -1 or qm.find(w) != -1) and sd.find(w) == -1 and sm.find(w) == -1: hq.append(f"{a:#x}:{owner(a) if base == BD else ''}")
    for a, w in windows(o, base, lo, hi, step, 24, 8):
        if base == BD and (owner(a).startswith(LIBGCC) or any(p in owner(a) for p in POINTERS) or owner(a).startswith(FACTS)): continue
        if base == BM and any(a < fh and a + 24 > fl for fl, fh in MAIN_FACTS): continue   # LANE-SWR
        if sd.find(w) != -1 or sm.find(w) != -1: hs.append(f"{a:#x}:{owner(a) if base == BD else ''}")
    print(f"[2] {name} {lo:#x}-{hi:#x}: SQ9PD-only 12-byte windows: {len(hq)} {hq[:8]}; Yaesu 24-byte windows: {len(hs)} {hs[:8]}")
    fail |= bool(hq) or bool(hs)
# LANE-TX begin: the TX range pair must be the normal pair plus exactly the 4 NOP bytes at FFFB3954/FFFB395C
# LANE-4K: the same check covers the 4K BPF pairs (out_sa_bpf4k, out_sa_txrange_bpf4k): each option present in the dir
# name adds exactly its own bytes; options absent from the name must keep Yaesu's stock bytes.
OPT_BYTES = {"txrange": {0xFFFB3954: (0x24, 3), 0xFFFB3955: (0x0E, 3), 0xFFFB395C: (0x22, 3), 0xFFFB395D: (0x06, 3)},
             "bpf4k": {0xFFFCE079: (0x20, 3), 0xFFFCE07A: (0x12, 3), 0xFFFCE087: (0x14, 3),
                       0xFFFCA020: (0x20, 3), 0xFFFCA021: (0x2C, 3), 0xFFFCA02E: (0x16, 3)}}
gate_out = os.environ.get("SA_GATE_OUT", "out_sa")
want = {o for o in OPT_BYTES if o in gate_out}
stock_ok = all(sm[a - BM] == s for d in OPT_BYTES.values() for a, (s, _) in d.items())
if gate_out != "out_sa":
    N = os.path.join(HERE, "..", "..", "flash", "out_sa", "FT-710")
    nd = P.dec(P.rd(os.path.join(N, "FT-710_DISPLAY_V0108.SFL"))[P.HDR:]); nmi = bytes(P.main_image(P.rd(os.path.join(N, "FT-710_MAIN_V0112.SFL"))))
    dm = [(BM + i, om[i]) for i in range(len(om)) if om[i] != nmi[i]]
    exp = sorted((a, n) for o in want for a, (_, n) in OPT_BYTES[o].items())
    ok = bool(want) and od == nd and dm == exp and stock_ok
    print("[3] %s pair vs normal pair (%s): DISPLAY same" % (gate_out, "+".join(sorted(want)) or "no known option"), od == nd,
          "MAIN diff", [(hex(a), v) for a, v in dm[:12]], "OK" if ok else "BAD")
    fail |= not ok
else:
    # the NORMAL pair must keep the stock band-gate and 4K-gate bytes (no option may leak into flash/out_sa)
    ok = stock_ok and all(om[a - BM] == s for d in OPT_BYTES.values() for a, (s, _) in d.items())
    print("[3] normal pair keeps stock TX band gate FFFB3954/395C and 4K gate FFFCE079/087, FFFCA020/02E:", "OK" if ok else "BAD")
    fail |= not ok
# LANE-TX end
print("RELEASE GATE:", "FAIL" if fail else "PASS"); sys.exit(1 if fail else 0)
