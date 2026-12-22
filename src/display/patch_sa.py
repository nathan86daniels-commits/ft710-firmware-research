"""STANDALONE (17 Dec): lean.bin (linked at 0x2042C000) appended to Yaesu's STOCK DISPLAY V01-08 image, zero-padded
through .bss, plus the start.S hooks. Every patched word is checked against the stock instruction it replaces.
No SQ9PD code or data is used. Output: sa_display.bin (this folder)."""
import os
import hashlib, struct, subprocess
FW = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "firmware", "")
B, CODE, NEEDLE_END, BSS0, LIMIT = 0x20100000, 0x203F1000, 0x2041EF74, 0x2042C000, 0x20440000
nm = subprocess.run([os.path.join(os.environ.get("ARMGNU", ""), "arm-none-eabi-nm"), "lean.elf"], capture_output=True, text=True).stdout
sym = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines() if len(l.split()) == 3}
img = bytearray(open(FW + "display_stock.bin", "rb").read())
assert len(img) == 3324944 and len(img) <= BSS0 - B
# the needle frames we take over: 181 x 280x80, pointer table from RAM 0x2080865C (sim), extent 0x203F0F10-0x2041EF74
assert struct.unpack_from("<HH", img, 0x203F11F4 - B) == (280, 80), "first needle frame header not where expected"
code = open("lean.bin", "rb").read()
assert CODE + len(code) == sym["__code_end"] <= NEEDLE_END, f"code too big for the needle area: {sym['__code_end']:#x}"
img[CODE - B:CODE - B + len(code)] = code
end = sym["__bss_end"]; assert BSS0 <= sym["__bss_start"] and end <= LIMIT, f"bss: {end:#x}"
img += bytes(end - B - len(img))                       # zeroed through .bss (past the stock file end)
def word(a): return struct.unpack_from("<I", img, a - B)[0]
def br(at, target, link): struct.pack_into("<I", img, at - B, (0xEB000000 if link else 0xEA000000) | (((target - (at + 8)) >> 2) & 0xFFFFFF))
# (address, stock word, our target, bl?)  -- stock words from display_stock.bin (capstone, 17 Dec)
HOOKS = ((0x201358D4, 0xE1A06003, "spr2_hook", 0),        # sprite, after its entry push: 'mov r6, r3'
         (0x20135658, 0xE92D40F8, "fill_hook", 0),        # fill entry 'push {r3-r7, lr}'
         (0x201355BC, 0xE92D41F0, "clear_hook", 0),       # clear entry 'push {r4-r8, lr}'
         (0x20135534, 0xE92D47F0, "blit_hook", 0),        # blit entry 'push {r4-sl, lr}'
         (0x20135DD4, 0xE92D5FFF, "text_hook", 0),
         (0x20123574, 0xEB00C701, "copy_hook", 1), (0x20123EA4, 0xEB00C4B5, "copy_hook", 1),
         (0x20120DE0, 0xEA00EC98, "hit_hook", 0),   # 19 Dec: no raw_hook at 0x2010370C any more (stock reading untouched, as b44j)
         (0x20155180, 0xE3520003, "mcpy_hook", 0),
         (0x2012EC44, 0xE5DD0008, "shot_hook", 0), (0x2015DB80, 0xE92D4FF0, "spec_hook", 0),
         (0x2015BAB0, 0xEBFFE5B2, "lean_memcpy3d", 1),
         (0x2015809C, 0xEBFFFDD5, "lean_line", 1),            # 19 Dec: every new scope line (spec.c)
         (0x20157E88, 0x0A00000B, "wf_main_hook", 0),     # waterfall whole row: 'beq 0x20157EBC' -> our colours
         (0x20157F1C, 0xDA00000B, "wf_sub_hook", 0))      # waterfall passband ranges: 'ble 0x20157F50'
HOOKS += ((0x2015D73C, 0xEBFF5B0E, "lean_lv3d", 1),)        # 19 Dec: 3DSS's newest line: the stock level routine with AUTO LEVEL's offset (spec.c)
# LANE-CW begin: the audio-frame callback's 'bl 0x201331C8' (frame + 600 = the 16 kHz receive-audio block) -> cw_af_hook
HOOKS += ((0x20133284, 0xEBFFFFCF, "cw_af_hook", 1),)
# LANE-CW end
for at, want, hook, link in HOOKS:
    assert word(at) == want, f"{at:#x}: {word(at):#x}, expected stock {want:#x}"
    br(at, sym[hook], link)
# the scope marker routine 0x20123EC4: red (0xF800) and green (0x07E0) VFO marker lines through fill 0x20135AD8 -> NOP
for a, w in ((0x201242E8, 0xEB0045FA), (0x201243DC, 0xEB0045BD), (0x2012429C, 0xEB00460D), (0x20124390, 0xEB0045D0)):
    assert word(a) == w, hex(word(a)); struct.pack_into("<I", img, a - B, 0xE320F000)
# 19 Dec: FUNC > COLOR's panel (stock sprites, docs/display.md): frame 0x2016E600, body column 0x2016E610,
# title box 0x2016E520: their grey pixel values through the same map as panel.c dark_grey. Data only, same length.
def dark_grey(v):
    r, g, b = (v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31
    if abs(r - g) > 28 or abs(g - b) > 28: return v
    L = (r + g + b) // 3
    if L > 215 or L <= 40: return v
    L = 22 + (L - 110) * 28 // 145 if L > 110 else L * 45 // 100
    return (((L >> 3) << 11) | ((L >> 2) << 5) | ((L + 2) >> 3)) or 0x0020
for hdr, size, n_, rf in ((0x2016E600, (678, 296), 584, "<II"), (0x2016E610, (1, 296), 2, "<II"), (0x2016E520, (81, 22), 1, "<HH")):
    w, h, n, rp, pp = struct.unpack_from("<HHIII", img, hdr - B); assert ((w, h), n) == (size, n_), hex(hdr)
    k = struct.calcsize(rf); assert pp == rp + n * k, hex(hdr)
    px = sum(struct.unpack_from(rf, img, rp - B + i * k)[1] for i in range(n)); assert 0 < px <= w * h
    for i in range(px): o = pp - B + 2 * i; struct.pack_into("<H", img, o, dark_grey(struct.unpack_from("<H", img, o)[0]))
open("sa_display.bin", "wb").write(img)
print(f"standalone image {len(img):#x}; code {CODE:#x}-{sym['__code_end']:#x} ({len(code)} bytes, {NEEDLE_END - sym['__code_end']} left in the needle area); bss -> {end:#x} ({LIMIT - end} left) -> sa_display.bin")
