"""Check your own copies of Yaesu's firmware files and unpack the DISPLAY image the build needs.
    python tools/prepare_stock.py      (first put the two .SFL files in firmware/)"""
import hashlib, importlib.util, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); FW = os.path.join(HERE, "..", "firmware")
WANT = {"FT-710_DISPLAY_V0108.SFL": "20cb250c0e100c580732ad1e86f8b0fd", "FT-710_MAIN_V0112.SFL": "497c498f3acfa8357cd4f2615a3d26e2"}
for name, md5 in WANT.items():
    p = os.path.join(FW, name)
    if not os.path.exists(p): sys.exit(f"missing: firmware/{name} (download it from Yaesu)")
    got = hashlib.md5(open(p, "rb").read()).hexdigest()
    if got != md5: sys.exit(f"firmware/{name} is not the expected version: md5 {got}, expected {md5}")
s = importlib.util.spec_from_file_location("decode_sfl", os.path.join(HERE, "decode_sfl.py")); d = importlib.util.module_from_spec(s); s.loader.exec_module(d)
img = bytes(d.decode_bytes(open(os.path.join(FW, "FT-710_DISPLAY_V0108.SFL"), "rb").read()[0x240:], 0))
assert hashlib.md5(img).hexdigest() == "bf1c604acc5e8ced83e2d02f64e16c86", "decoded image differs"
open(os.path.join(FW, "display_stock.bin"), "wb").write(img); print("OK: firmware/display_stock.bin,", len(img), "bytes, loads at 0x20100000")
