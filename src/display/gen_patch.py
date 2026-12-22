"""Web patcher data generator (LANE-WEB, 18 Dec 2026). Run at the END of build_sa.sh, after the release gate.

    python gen_patch.py            -> ../../web/patch_data.js (only for the release dir flash/out_sa)

Writes the patch list the static page web/index.html applies to the user's OWN copies of Yaesu's official SFL files.
The list holds OUR bytes only: maximal runs where the release image differs from the stock image (design: docs/,
web patcher + skeptic's corrected design). Refuses (exit 1, nothing written) when:
  - release_gate.py does not PASS
  - a hunk byte equals stock at its address (a)
  - MAIN: a change outside the documented hook sites / the stock-erased gap, or at/above FFFFFF80 (vectors, OFS, ID code) (d)
  - DISPLAY: image larger than the 0x340000 start-up copy, or the tail past stock not all zero (e)
  - the release SFLs in flash/out_sa do not re-pack from src/display/sa_*.bin byte for byte (f, partial: no sim stamp yet)
  - a 32-byte window of hunk bytes (>= 8 distinct values) also found in Yaesu's stock images, unless it is a
    constant-stride u16 run table (generated sprite run lists) (c)
  - node ../../web/test.js does not reproduce the release from the stock files (g)
Optional TX range: if flash/out_sa_txrange/FT-710 exists (TX lane), its MAIN is diffed against the base MAIN and published
as optional.tx_range (default off). Its DISPLAY must equal the base DISPLAY and it may only touch FFFB3954/FFFB395C.
Absent -> no optional list; the page hides the checkbox.
Optional 4K BPF (LANE-4K, 21 Dec): flash/out_sa_bpf4k -> optional.bpf4k (may only touch FFFCE079/087, FFFCA020/02E), and
flash/out_sa_txrange_bpf4k -> combos["bpf4k+tx_range"] (both sets of sites, its own md5s: the page needs one md5 per choice)."""
import base64, hashlib, importlib.util, json, os, subprocess, sys, zlib
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); PROJ = os.path.normpath(os.path.join(HERE, "..", ".."))
_s = importlib.util.spec_from_file_location("pack_sa", os.path.join(HERE, "pack_sa.py")); P = importlib.util.module_from_spec(_s); _s.loader.exec_module(P)
REL = os.path.join(PROJ, "flash", "out_sa", "FT-710"); TXR = os.path.join(PROJ, "flash", "out_sa_txrange", "FT-710")
BPF = os.path.join(PROJ, "flash", "out_sa_bpf4k", "FT-710"); TXBPF = os.path.join(PROJ, "flash", "out_sa_txrange_bpf4k", "FT-710")
WEB = os.path.join(PROJ, "web"); OUTJS = os.path.join(WEB, "patch_data.js")
ND, NM = "FT-710_DISPLAY_V0108.SFL", "FT-710_MAIN_V0112.SFL"
BD, BM = 0x20100000, 0xFFF80000
DISP_LIMIT = 0x340000                                   # stock start-up copy length (the project notes 18 Dec "space solved")
MAIN_GAP = (0xFFFEE2B7, 0xFFFFFF00)                     # not covered by any stock S-record (all FF in stock); our caves
MAIN_PROTECT = 0xFFFFFF80                               # MDE / OFS / ID code / vectors: never touched
MAIN_HOOKS = {0xFFF953AA: 5, 0xFFF96BB6: 6, 0xFFF94BC3: 4, 0xFFF9C6AB: 5}            # stock-covered bytes we may replace (patch_main_sa.py hooks)
# merge note: lanes that add MAIN hooks in stock-covered code add (address: length) here
TX_SITES = {0xFFFB3954: 2, 0xFFFB395C: 2}               # TX-range option only (docs/ TX gate); never in the base
TX_WARNING = ("Extended TX range removes the radio's transmit band-edge check (MAIN FFFB3954/FFFB395C). For licensed use "
              "outside the amateur bands ONLY (e.g. MARS/CAP with a valid authorisation). Transmitting outside the frequencies "
              "you are licensed for is illegal. On USA radios 60 m becomes continuous (not channelized), which is NOT legal on "
              "amateur 60 m. The hardware is designed for 1.8-54 MHz only; power, ALC and SWR protection are unchanged. "
              "This combination has had less testing than the base build.")
BPF_SITES = {0xFFFCE079: 2, 0xFFFCE087: 1, 0xFFFCA020: 2, 0xFFFCA02E: 1}   # 4K BPF option only (BPF-4K.md); never in the base
BPF_WARNING = ("4 kHz SSB TX filter adds the 50-4000 Hz choice to TX BPF SEL (SSB) on every region, by removing the radio's region "
               "check for it (MAIN FFFCE079/FFFCE087/FFFCA020/FFFCA02E). Stock firmware keeps this choice for some US-region radios. "
               "With it selected your SSB signal is about 4 kHz wide: use it only where your licence and band plan allow that width "
               "(e.g. not on US 60 m channels, 2.8 kHz maximum), and stay further from band edges. AM and DATA filters are unchanged; "
               "power, ALC and SWR protection are unchanged. This option has had less testing than the base build.")

def die(msg):
    if os.path.exists(OUTJS): os.remove(OUTJS)              # never leave a patch list that no longer matches flash/out_sa
    print("WEB PATCH: REFUSED -", msg, "(web/patch_data.js removed)"); sys.exit(1)
md5 = lambda b: hashlib.md5(b).hexdigest()

def varint(n):
    o = bytearray()
    while True:
        b = n & 0x7F; n >>= 7
        if n: o.append(b | 0x80)
        else: o.append(b); return bytes(o)

def hunks(ref, new):
    """maximal runs where new != ref (ref padded with zeros past its end) -> [(offset, bytes)]"""
    r = np.zeros(len(new), np.uint8); r[:min(len(ref), len(new))] = np.frombuffer(ref, np.uint8)[:len(new)]
    d = np.frombuffer(new, np.uint8) != r
    e = np.diff(np.concatenate(([0], d.astype(np.int8), [0])))
    st, en = np.flatnonzero(e == 1), np.flatnonzero(e == -1)
    return [(int(a), bytes(new[a:b])) for a, b in zip(st, en)]

def stream(H):
    o = bytearray(); prev = 0
    for off, dta in H: o += varint(off - prev) + varint(len(dta)) + dta; prev = off + len(dta)
    return bytes(o)

def deflate_raw(b): c = zlib.compressobj(9, zlib.DEFLATED, -15); return c.compress(b) + c.flush()
def inflate_raw(b): return zlib.decompress(b, -15)

def apply_stream(img, st):
    p = at = 0
    def vi():
        nonlocal p; v = s = 0
        while True:
            b = st[p]; p += 1; v |= (b & 127) << s; s += 7
            if not b & 128: return v
    while p < len(st):
        at += vi(); n = vi(); img[at:at + n] = st[p:p + n]; p += n; at += n

# ---- copied-content scan (shared with tools/export_repo.py) ----
W = 32; _P = np.uint64(0x9E3779B97F4A7C15)
def _whash(a):
    n = len(a) - W + 1; h = np.zeros(n, np.uint64)
    with np.errstate(over="ignore"):
        for k in range(W): h = h * _P + a[k:k + n].astype(np.uint64)
    return h

def _runtable(w):
    """generated sprite run table: u16 (offset, count) pairs; at some byte phase each column's step sequence repeats with
    period <= 2 (e.g. count 2,2,2..; offset +8,+4,+8,+4..), optional 0xFFFF terminator. These are arithmetic outputs of
    the glyph geometry (skeptic: 'constant-stride progression'), not content."""
    for ph in range(4):
        v = np.frombuffer(w[ph:ph + ((len(w) - ph) // 4) * 4], "<u2").astype(np.int64).tolist()
        while v and v[-1] == 0xFFFF: v.pop()
        if len(v) % 2: v.pop()
        if len(v) < 6: continue
        good = True
        for j in (0, 1):
            d = np.diff(v[j::2]).tolist()
            if any(x <= 0 for x in d) and len(set(d)) != 1: good = False      # offsets rise; a constant column is fine
            if any(d[i] != d[i + 2] for i in range(len(d) - 2)): good = False
        if good: return True
    return False

_stock_cache = {}
def stock_hashes(images):
    key = tuple(md5(i) for i in images)
    if key not in _stock_cache:
        _stock_cache[key] = np.unique(np.concatenate([_whash(np.frombuffer(i, np.uint8)) for i in images]))
    return _stock_cache[key]

def window_scan(new, mask, stock_images, base):
    """windows of 32 bytes lying fully inside hunk bytes (mask) of `new` that also occur in any stock image.
    -> (bad, allowed): lists of (address, hex) ; low-entropy windows (< 8 distinct values) are ignored"""
    a = np.frombuffer(bytes(new), np.uint8); m = np.asarray(mask, bool)
    cs = np.concatenate(([0], np.cumsum(m)))
    n = len(a) - W + 1
    if n <= 0: return [], []
    ok = (cs[W:W + n] - cs[:n]) == W
    idx = np.flatnonzero(ok)
    if not len(idx): return [], []
    hit = idx[np.isin(_whash(a)[idx], stock_hashes(stock_images))]
    bad, allowed = [], []
    for i in hit.tolist():
        w = bytes(a[i:i + W])
        if len(set(w)) < 8 or not any(w in s for s in stock_images): continue
        (allowed if _runtable(w) else bad).append((base + i, w.hex()))
    return bad, allowed

def target(kind, stock_img, new_img, stock_sfl, out_sfl):
    H = hunks(stock_img, new_img)
    ref = stock_img + bytes(max(0, len(new_img) - len(stock_img)))
    for o, dta in H:                                                        # (a)
        if any(ref[o + k] == b for k, b in enumerate(dta)): die(f"{kind}: hunk byte equals stock at +{o:#x}")
    st = stream(H); z = deflate_raw(st)
    return dict(kind=kind, in_md5=md5(stock_sfl), in_len=len(stock_sfl),
                stock_img_len=len(stock_img), stock_img_md5=md5(stock_img),
                new_img_len=len(new_img), new_img_md5=md5(new_img), out_md5=md5(out_sfl), out_len=len(out_sfl),
                hunk_count=len(H), patch_bytes=sum(len(d) for _, d in H), hunks_b64=base64.b64encode(z).decode()), H

def main_gate(H, ref_img, allowed_sites, what):
    """(d) every changed MAIN byte is in the erased gap (below the protected area) or inside an allowed site"""
    for o, dta in H:
        for k in range(len(dta)):
            a = BM + o + k
            if a >= MAIN_PROTECT: die(f"{what}: change at {a:08X} (vectors/OFS/ID code area)")
            if MAIN_GAP[0] <= a < MAIN_GAP[1]: continue
            if any(s <= a < s + n for s, n in allowed_sites.items()): continue
            die(f"{what}: change at {a:08X} outside the hook sites and the stock-erased gap")

def main():
    if os.environ.get("SA_OUT", "out_sa") != "out_sa": print("WEB PATCH: skipped (SA_OUT is not the release dir out_sa)"); return
    g = subprocess.run([sys.executable, os.path.join(HERE, "release_gate.py")], capture_output=True, text=True, cwd=HERE)
    if g.returncode != 0 or "RELEASE GATE: PASS" not in g.stdout: die("the release gate did not pass")
    P.check_stock()
    SD, SM = P.rd(P.STOCK_D), P.rd(P.STOCK_M)
    OD, OM = P.rd(os.path.join(REL, ND)), P.rd(os.path.join(REL, NM))
    std, stm = P.dec(SD[P.HDR:]), bytes(P.main_image(SM))
    nd, nm_ = P.dec(OD[P.HDR:]), bytes(P.main_image(OM))
    # (f) the release files are what we publish; they must also equal a fresh pack of this build's images
    if P.rd(os.path.join(HERE, "sa_display.bin")) != nd or P.pack_display(nd) != OD: die("flash/out_sa DISPLAY is not this build")
    if os.environ.get("SA_MAIN", "sa_main.bin") == "stock": pass
    elif P.rd(os.path.join(HERE, "sa_main.bin")) != nm_: die("flash/out_sa MAIN is not this build")
    if P.pack_main(bytearray(nm_)) != OM: die("MAIN re-pack differs from flash/out_sa")
    # (e)
    if len(nd) > DISP_LIMIT: die(f"DISPLAY image {len(nd):#x} > start-up copy {DISP_LIMIT:#x}")
    if len(nd) < len(std): die("DISPLAY image shorter than stock")
    D, HD = target("DISPLAY", std, nd, SD, OD); M, HM = target("MAIN", stm, nm_, SM, OM)
    hd_end = max((o + len(x) for o, x in HD), default=0)
    if any(nd[max(hd_end, len(std)):]): die("DISPLAY tail past stock is not zero")
    main_gate(HM, stm, MAIN_HOOKS, "MAIN base")
    # (c) copied-content scan of the hunk bytes against both stock images
    report = []
    for kind, new, H, base in (("DISPLAY", nd, HD, BD), ("MAIN", nm_, HM, BM)):
        mask = np.zeros(len(new), bool)
        for o, x in H: mask[o:o + len(x)] = True
        bad, ok = window_scan(new, mask, (std, stm), base)
        report.append(f"{kind}: {len(ok)} stock-equal windows allowed (run tables), {len(bad)} refused")
        if bad: die(f"{kind}: hunk bytes copy stock content, e.g. " + ", ".join(f"{a:08X}" for a, _ in bad[:8]))
    man = dict(format="ft710-sfl-patch/1",
               build=dict(display_md5=D["out_md5"], main_md5=M["out_md5"], tag=D["out_md5"][:8] + "-" + M["out_md5"][:8]),
               base=dict(DISPLAY="V01-08", MAIN="V01-12"), targets=dict(DISPLAY=D, MAIN=M), optional={})
    # optional patch sets: each is a pair = the release DISPLAY + the release MAIN with only its own sites changed
    def opt_main(d, sites, what):
        TD, TM = P.rd(os.path.join(d, ND)), P.rd(os.path.join(d, NM))
        if TD != OD: die(f"{what}: DISPLAY differs from the release DISPLAY")
        tm = bytes(P.main_image(TM))
        if P.pack_main(bytearray(tm)) != TM: die(f"{what}: MAIN does not re-pack exactly")
        HT = hunks(nm_, tm)
        if not HT: die(f"{what}: MAIN equals the base MAIN")
        main_gate(HT, nm_, sites, what)
        for s, n in sites.items():                          # the base must carry nothing of the option
            if nm_[s - BM:s - BM + n] != stm[s - BM:s - BM + n]: die(f"base MAIN already changes the {what} site {s:08X}")
        for o, x in HT:
            if any(stm[o + k] == b for k, b in enumerate(x)): die(f"{what} hunk byte equals stock")
        z = deflate_raw(stream(HT))
        report.append(f"{what}: {len(HT)} hunks, " + ", ".join(f"{BM + o:08X}={x.hex()}" for o, x in HT))
        return dict(MAIN=dict(hunks_b64=base64.b64encode(z).decode(), hunk_count=len(HT), patch_bytes=sum(len(x) for _, x in HT),
                              new_img_md5=md5(tm), out_md5=md5(TM), out_len=len(TM)))
    # optional TX range (other lane): present -> optional list; absent -> nothing (page hides the checkbox)
    if os.path.isdir(TXR):
        man["optional"]["tx_range"] = dict(label="Extended TX range (licensed use only)", default=False, warning=TX_WARNING,
                                           targets=opt_main(TXR, TX_SITES, "TX range"))
    else:
        report.append("TX range: flash/out_sa_txrange absent -> no optional list")
    # LANE-4K: optional 4K BPF, and the TX range + 4K combination (its own md5s)
    if os.path.isdir(BPF):
        man["optional"]["bpf4k"] = dict(label="4 kHz SSB TX filter (50-4000 Hz)", default=False, warning=BPF_WARNING,
                                        targets=opt_main(BPF, BPF_SITES, "4K BPF"))
        if "tx_range" in man["optional"]:
            if not os.path.isdir(TXBPF): die("out_sa_bpf4k and out_sa_txrange exist but out_sa_txrange_bpf4k does not")
            man["combos"] = {"bpf4k+tx_range": dict(targets=opt_main(TXBPF, {**TX_SITES, **BPF_SITES}, "TX range + 4K BPF"))}
    else:
        report.append("4K BPF: flash/out_sa_bpf4k absent -> no 4K option")
    js = ("// GENERATED by src/display/gen_patch.py - do not edit. Our bytes only (diff against Yaesu's stock images).\n"
          "window.FT710_PATCH = " + json.dumps(man, separators=(",", ":")) + ";\n")
    tmp = OUTJS + ".tmp"; open(tmp, "w", newline="\n").write(js)
    # (g) the JS must rebuild the release from the stock files
    t = subprocess.run(["node", os.path.join(WEB, "test.js"), "--data", tmp], capture_output=True, text=True, cwd=WEB)
    if t.returncode != 0:
        os.remove(tmp); print(t.stdout[-3000:], t.stderr[-2000:]); die("node web/test.js failed")
    os.replace(tmp, OUTJS)
    for r in report: print("  " + r)
    print(f"WEB PATCH: OK web/patch_data.js {len(js)} bytes; DISPLAY {D['hunk_count']} hunks {D['patch_bytes']} B, "
          f"MAIN {M['hunk_count']} hunks {M['patch_bytes']} B; node test PASS")

if __name__ == "__main__":
    main()
