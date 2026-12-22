"""OPT-IN extended TX range pair (18 Dec 2026, LANE-TX).  OFF BY DEFAULT: build_sa.sh only runs this with SA_TXRANGE=1.

    python txrange_sa.py            (after build_sa.sh) -> flash/out_sa_txrange/FT-710/*.SFL  (+ sa_main_txrange.bin)

!!! WARNING !!!  The pair this makes lets the radio transmit on ANY frequency the hardware can tune.  It is meant ONLY for
operators licensed to transmit outside the amateur bands (MARS / CAP and similar authorisations).  Transmitting outside
your licence is illegal.  On USA-region radios 60 m becomes CONTINUOUS (the channel check is skipped).  The hardware covers
HF + 6 m only.  Verify into a dummy load first.  See docs/transmit-options.md.

What it changes (clean room, from Yaesu's stock MAIN V01-12 disassembly only): the stock TX band gate at FFFB37FE scans the
region's [lo, hi) Hz table; its only membership test is two branches in the shared scan loop:
    FFFB3954  24 0E  BGTU.B FFFB3962   (lo > freq  -> no match)
    FFFB395C  22 06  BGEU.B FFFB3962   (freq >= hi -> no match)
Both become 03 03 (two RX NOPs, same length), so the first record always matches.  Untouched: the 0x20BBE bypass, the
TX-inhibit flags 0x465C / 0x9AF5 / 0x20B46 / 0x20B47, the 0x20B8C / 0x20B9E reset path, power, ALC, SWR/VDD/IDD protection
(none of these live in the gate's compare).  The DISPLAY image and every other MAIN byte stay identical to the normal pair."""
import hashlib, importlib.util, os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location("pack_sa", os.path.join(HERE, "pack_sa.py")); P = importlib.util.module_from_spec(_s); _s.loader.exec_module(P)
B = 0xFFF80000
SITES = {0xFFFB3954: (bytes.fromhex("240E"), b"\x03\x03"), 0xFFFB395C: (bytes.fromhex("2206"), b"\x03\x03")}
OUT = os.path.join(HERE, "..", "..", "flash", os.environ.get("SA_TXRANGE_OUT", "out_sa_txrange"))

def apply(img):
    """Patch a MAIN image in place; refuses unless both sites hold Yaesu's stock bytes."""
    for a, (old, new) in SITES.items():
        assert bytes(img[a - B:a - B + 2]) == old, f"{a:#x}: expected stock {old.hex()}, found {bytes(img[a - B:a - B + 2]).hex()}"
        img[a - B:a - B + 2] = new
    return img

if __name__ == "__main__":
    P.check_stock()
    stock = P.main_image(P.rd(P.STOCK_M))
    for a, (old, _) in SITES.items(): assert bytes(stock[a - B:a - B + 2]) == old, "stock MAIN differs at the TX range sites"
    normal = bytearray(P.rd(os.path.join(HERE, "sa_main.bin")))
    img = apply(bytearray(normal))
    d = [B + i for i in range(len(img)) if img[i] != normal[i]]
    assert d == [0xFFFB3954, 0xFFFB3955, 0xFFFB395C, 0xFFFB395D], d
    mb = os.path.join(HERE, "sa_main_txrange.bin"); open(mb, "wb").write(img)
    print("TX RANGE (opt-in, licensed MARS/CAP-type use only): MAIN 4 bytes NOPed at FFFB3954/FFFB395C")
    subprocess.run([sys.executable, os.path.join(HERE, "pack_sa.py"), "--disp", os.path.join(HERE, "sa_display.bin"),
                    "--main", mb, "--out", OUT], check=True)
    for n in ("FT-710_DISPLAY_V0108.SFL", "FT-710_MAIN_V0112.SFL"):
        print(n, hashlib.md5(P.rd(os.path.join(OUT, "FT-710", n))).hexdigest())
