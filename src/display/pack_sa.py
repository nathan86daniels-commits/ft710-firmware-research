"""Standalone build packer (17 Dec): Yaesu's OFFICIAL SFLs are the templates (header kept, tag line resealed).
  python pack_sa.py --disp DISP.bin --main MAIN.bin --out DIR      -> DIR/FT-710/FT-710_{DISPLAY_V0108,MAIN_V0112}.SFL
  python pack_sa.py --selftest                                     -> stock images round-trip through this packer
DISPLAY payload = one encoded stream of the raw image (0x20100000). MAIN payload = the stock S-record text with changed
bytes edited in place and new 16-byte S3 rows inserted in address order, encoded as one stream from key phase 0 (the radio's
way; same method as flash/build.py build_main_continuous). Every output is decoded again and compared with the input image."""
import hashlib, importlib.util, os, sys
FW = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "firmware", "")
STOCK_D, STOCK_M = os.path.join(FW, "FT-710_DISPLAY_V0108.SFL"), os.path.join(FW, "FT-710_MAIN_V0112.SFL")
MD5 = {STOCK_D: "20cb250c0e100c580732ad1e86f8b0fd", STOCK_M: "497c498f3acfa8357cd4f2615a3d26e2"}   # Yaesu V01-08 / V01-12
PACKER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "decode_sfl.py")
_s = importlib.util.spec_from_file_location("decode_sfl", PACKER); _ds = importlib.util.module_from_spec(_s); _s.loader.exec_module(_ds)
HDR, B = 0x240, 0xFFF80000
rd = lambda p: open(p, "rb").read()
dec = lambda payload: bytes(_ds.decode_bytes(payload, 0))
enc = lambda text: bytes(_ds.encode_bytes(text, 0))
def seal(h0, payload):
    h = bytearray(h0[:HDR]); kind = h[8 * 64:9 * 64].decode("latin1").split()[0]
    line = f"{kind:<16}{HDR + len(payload):<16}{_ds.compute_sfl_crc(payload):08X}".ljust(62) + "\r\n"
    h[8 * 64:9 * 64] = line.encode("latin1"); return bytes(h) + payload
def srec(l):
    t = l[:2].decode("latin1"); al = {"S1": 2, "S2": 3, "S3": 4}.get(t)
    if not al: return None
    n = int(l[2:4], 16); return [t, int(l[4:4 + 2 * al], 16), bytearray(bytes.fromhex(l[4 + 2 * al:2 + 2 * n].decode())), al]
def fmt(t, a, d, al):
    body = a.to_bytes(al, "big") + bytes(d); n = len(body) + 1
    return f"{t}{n:02X}{body.hex().upper()}{(~(n + sum(body))) & 0xFF:02X}".encode()
def main_image(sfl_bytes):
    img = bytearray(b"\xff" * 0x80000)
    for l in dec(sfl_bytes[HDR:]).split(b"\r\n"):
        r = srec(l)
        if r and r[1] >= B: img[r[1] - B:r[1] - B + len(r[2])] = r[2]
    return img
def check_stock():
    for p, m in MD5.items(): assert hashlib.md5(rd(p)).hexdigest() == m, f"{p} is not Yaesu's official file"
def pack_display(img):
    st = rd(STOCK_D); out = seal(st, enc(img)); assert dec(out[HDR:]) == img; return out
def pack_main(img):
    st = rd(STOCK_M); text = dec(st[HDR:]); lines = text.split(b"\r\n"); recs = [srec(l) for l in lines]
    cov = {}
    for li, r in enumerate(recs):
        if r and r[1] >= B:
            for k in range(len(r[2])): cov[r[1] - B + k] = (li, k)
    base = main_image(st); diff = [i for i in range(0x80000) if base[i] != img[i]]; ch = set()
    for i in diff:
        if i in cov: li, k = cov[i]; recs[li][2][k] = img[i]; ch.add(li)
    for li in ch: lines[li] = fmt(*recs[li])
    for r0 in sorted({i & ~0xF for i in diff if i not in cov}):
        assert all(r0 + k not in cov for k in range(16)), "new row overlaps a stock record"
        pos = next(li for li, r in enumerate(recs) if r and r[1] > B + r0)
        row = ["S3", B + r0, bytearray(img[r0:r0 + 16]), 4]; lines.insert(pos, fmt(*row)); recs.insert(pos, row)
    out = seal(st, enc(b"\r\n".join(lines))); assert main_image(out) == bytearray(img), "MAIN re-decode != image"; return out
if __name__ == "__main__":
    check_stock()
    if "--selftest" in sys.argv:
        st_d, st_m = rd(STOCK_D), rd(STOCK_M)
        print("DISPLAY: stock re-sealed from its own decode == stock file:", seal(st_d, enc(dec(st_d[HDR:]))) == st_d)
        print("MAIN:    stock re-sealed from its own decode == stock file:", seal(st_m, enc(dec(st_m[HDR:]))) == st_m)
        di, mi = dec(st_d[HDR:]), main_image(st_m)
        print("DISPLAY image", len(di), "bytes, == fw/display_stock.bin:", di == rd(os.path.join(FW, "display_stock.bin")))
        print("pack_display(stock image) == stock file:", pack_display(di) == st_d)
        print("pack_main(stock image)    == stock file:", pack_main(mi) == st_m)
        sys.exit(0)
    a = lambda n: sys.argv[sys.argv.index(n) + 1]
    out = os.path.join(a("--out"), "FT-710"); os.makedirs(out, exist_ok=True)
    d = pack_display(rd(a("--disp")))
    m = pack_main(main_image(rd(STOCK_M)) if a("--main") == "stock" else bytearray(rd(a("--main"))))   # --main stock: Yaesu's MAIN unchanged
    open(os.path.join(out, "FT-710_DISPLAY_V0108.SFL"), "wb").write(d); open(os.path.join(out, "FT-710_MAIN_V0112.SFL"), "wb").write(m)
    for n, b in (("DISPLAY", d), ("MAIN", m)): print(n, len(b), hashlib.md5(b).hexdigest())
    print("PACK OK")
