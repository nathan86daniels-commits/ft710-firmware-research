"""Refuse to publish firmware or private details: python tools/scan_public.py   (checks every file git would commit)
Set PRIVATE_WORDS to a comma-separated list of extra words to refuse. With firmware/ filled in, text files and hex dumps are
also checked for copied firmware bytes."""
import os, re, subprocess, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."); os.chdir(ROOT)
files = subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], capture_output=True, text=True, check=True).stdout.split("\n")[:-1]
BAD = {".bin", ".sfl", ".elf", ".o", ".srec", ".zip", ".pyc", ".bmp", ".lst", ".gpr", ".rep"}
RX = re.compile(r"[A-Za-z]:[\\/]+Users[\\/]|/c/Users/|/mnt/c/|/home/\w|[\w.+-]+@[\w-]+\.(com|net|org|co)\b|ghp_\w+|BEGIN [A-Z ]*PRIVATE KEY|account_id", re.I)
extra = [w for w in os.environ.get("PRIVATE_WORDS", "").lower().split(",") if w]
stock = []
if os.path.exists("firmware/FT-710_MAIN_V0112.SFL"):
    sys.path.insert(0, "src/display"); import pack_sa as P
    stock = [P.dec(P.rd(P.STOCK_D)[P.HDR:]), bytes(P.main_image(P.rd(P.STOCK_M)))]
bad = []
for f in files:
    b = open(f, "rb").read()
    if os.path.splitext(f)[1].lower() in BAD: bad.append((f, "file type"))
    if f == "tools/scan_public.py" or f.endswith((".png", ".woff", ".ttf")): continue
    t = b.decode("utf-8", "replace")
    if f != "web/patch_data.js":                       # checked by src/display/gen_patch.py
        for m in RX.finditer(t):
            if not f.endswith("OFL.txt") and "FONT-LICENCES" not in f: bad.append((f, m.group(0)))
        for m in re.finditer(r"(?:[0-9A-Fa-f]{2}[ \n]?){24,}", t):
            h = bytes.fromhex(re.sub(r"\s", "", m.group(0))[: len(re.sub(r"\s", "", m.group(0))) // 2 * 2])
            if any(len(set(h[i:i + 24])) > 7 and h[i:i + 24] in s for s in stock for i in range(len(h) - 23)): bad.append((f, "firmware bytes: " + m.group(0)[:32]))
    for w in extra:
        if w in t.lower(): bad.append((f, "private word"))
for x in bad: print("REFUSED", *x)
print(len(files), "files checked,", "firmware compared" if stock else "firmware/ empty: byte comparison skipped"); sys.exit(bool(bad))
