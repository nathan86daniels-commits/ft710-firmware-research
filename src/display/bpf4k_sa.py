"""OPT-IN 4 kHz SSB TX filter (50-4000 Hz TX BPF) for every region (21 Dec 2026, LANE-4K).  OFF BY DEFAULT: build_sa.sh only
runs this with SA_BPF4K=1.

    python bpf4k_sa.py   (after build_sa.sh) -> flash/out_sa_bpf4k            (normal MAIN + 4K)
                                             -> flash/out_sa_txrange_bpf4k    (TX range MAIN + 4K, if sa_main_txrange.bin exists)

Stock MAIN V01-12 offers the SSB TX BPF value 6 (shown as "50-4000Hz", CAT EX010113 value 6) only when the region word
W = (0x475E << 8) | 0x475F is 0x315B, 0x50E2 or 0x1CB9 AND the byte 0x4760 (464F+111) is not 0.  Two places test it, each
with the same two branches (clean room, from Yaesu's stock disassembly only):

  FFFCE013  menu step for EX010113 (0x9A36): after a step to >= 5 it sets 6 if [SP+5] = allowed, else 4
      FFFCE079  20 12  BEQ.B FFFCE08B   (W not in the set -> not allowed)
      FFFCE087  14     BEQ.S FFFCE08B   (0x4760 == 0      -> not allowed)
  FFFC9FD9  value -> label for EX010113: a stored 6 is shown as 50-4000, or reset to 1 (100-2900) when not allowed
      FFFCA020  20 2C  BEQ.B FFFCA04C   (W not in the set -> reset to 1)
      FFFCA02E  16     BEQ.S FFFCA034   (0x4760 == 0      -> reset to 1)

Each branch becomes RX one-byte NOPs (03), same length, so both routines take their "allowed" path.  Nothing else changes:
the value still only reaches the DSP through the same paths as on a US radio (FFF97191 / FFF9E153 pass 0x9A36 on unchanged),
AM / DATA TX BPF keep their 0-4 menus, the region word and 0x4760 are neither read differently nor written.  The DISPLAY image
and every other MAIN byte stay identical to the pair it is applied to."""
import hashlib, importlib.util, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location("pack_sa", os.path.join(HERE, "pack_sa.py")); P = importlib.util.module_from_spec(_s); _s.loader.exec_module(P)
B = 0xFFF80000
SITES = {0xFFFCE079: (bytes.fromhex("2012"), b"\x03\x03"), 0xFFFCE087: (bytes.fromhex("14"), b"\x03"),
         0xFFFCA020: (bytes.fromhex("202C"), b"\x03\x03"), 0xFFFCA02E: (bytes.fromhex("16"), b"\x03")}
CHANGED = sorted(a + k for a, (o, _) in SITES.items() for k in range(len(o)))
FLASH = os.path.join(HERE, "..", "..", "flash")

def apply(img):
    """Patch a MAIN image in place; refuses unless every site holds Yaesu's stock bytes."""
    for a, (old, new) in SITES.items():
        got = bytes(img[a - B:a - B + len(old)])
        assert got == old, f"{a:#x}: expected stock {old.hex()}, found {got.hex()}"
        img[a - B:a - B + len(old)] = new
    return img

def make(src_bin, out_bin, out_dir):
    normal = bytearray(P.rd(os.path.join(HERE, src_bin)))
    img = apply(bytearray(normal))
    d = [B + i for i in range(len(img)) if img[i] != normal[i]]
    assert d == CHANGED, [hex(x) for x in d]
    mb = os.path.join(HERE, out_bin); open(mb, "wb").write(img)
    out = os.path.join(FLASH, out_dir)
    subprocess.run([sys.executable, os.path.join(HERE, "pack_sa.py"), "--disp", os.path.join(HERE, "sa_display.bin"),
                    "--main", mb, "--out", out], check=True, stdout=subprocess.DEVNULL)
    print(f"4K BPF (opt-in): {src_bin} + 6 bytes at FFFCE079/087, FFFCA020/02E -> flash/{out_dir}")
    for n in ("FT-710_DISPLAY_V0108.SFL", "FT-710_MAIN_V0112.SFL"):
        print("  ", n, hashlib.md5(P.rd(os.path.join(out, "FT-710", n))).hexdigest())

if __name__ == "__main__":
    P.check_stock()
    stock = P.main_image(P.rd(P.STOCK_M))
    for a, (old, _) in SITES.items(): assert bytes(stock[a - B:a - B + len(old)]) == old, "stock MAIN differs at the 4K sites"
    make("sa_main.bin", "sa_main_bpf4k.bin", os.environ.get("SA_BPF4K_OUT", "out_sa_bpf4k"))
    if os.path.exists(os.path.join(HERE, "sa_main_txrange.bin")):
        make("sa_main_txrange.bin", "sa_main_txrange_bpf4k.bin", "out_sa_txrange_bpf4k")
