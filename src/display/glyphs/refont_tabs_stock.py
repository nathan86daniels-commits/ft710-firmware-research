"""STANDALONE (18 Dec): the DSP knob's SHIFT / WIDTH / NOTCH / CONTOUR / APF tabs in their SELECTED (grey bar) and ON
(red bar) states. On Yaesu's stock image each is ONE run of 1320 pixels (a solid 88x15 rectangle with the letters painted
in), so only the pixel VALUES are rewritten, in place (same run, same size): the sprite's own bar colour, with the letter
shapes of our already-redrawn grey tab of the same word (refont_words.py) in near-black ink. ON bars take the tab box red
(panel.c TRED). Usage: python refont_tabs_stock.py image.bin   (in place, after refont_words.py)"""
import struct, sys
sys.path.insert(0, ".")
from sprite import decode, B
P = sys.argv[1]; img = bytearray(open(P, "rb").read())
GREY = {"APF": 0x201A3038, "CONTOUR": 0x201A5130, "NOTCH": 0x201A74F8, "SHIFT": 0x201AA95C, "WIDTH": 0x201AB9E8}
TABS = {0x201A2250: "APF", 0x201A2CB4: "APF", 0x201A3E20: "CONTOUR", 0x201A4884: "CONTOUR", 0x201A6440: "NOTCH",
        0x201A6EA4: "NOTCH", 0x201A85B0: "SHIFT", 0x201A952C: "WIDTH", 0x201AC44C: "WIDTH", 0x201AB3C0: "SHIFT"}
W, H = 88, 15
def rgb(c): return ((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31
def pack(r, g, b): return (int(round(r * 31 / 255)) << 11) | (int(round(g * 63 / 255)) << 5) | int(round(b * 31 / 255))
def alpha(word, margin=4):
    """letter coverage of our grey tab of the word, squeezed into x margin..W-1-margin (the tab divider covers the last
    columns); same method as the lean build's refont_tabs.py"""
    w, h, px, *_ = decode(img, GREY[word]); assert (w, h) == (W, H)
    lum = {p: sum(rgb(v)) / 3 for p, v in px.items()}; top = max(lum.values())
    src = [[min(1.0, lum.get(y * W + x, 0) / top) for x in range(W)] for y in range(H)]
    xs = [p % W for p, v in lum.items() if v > top * 0.2]; x0, x1 = min(xs), max(xs) + 1
    n0, n1 = max(x0, margin), min(x1, W - margin); k = (x1 - x0) / (n1 - n0)
    out = {}
    for y in range(H):
        for x in range(n0, n1):
            sx = x0 + (x - n0 + 0.5) * k - 0.5; i = int(sx); f = sx - i
            a = src[y][max(0, min(W - 1, i))] * (1 - f) + src[y][max(0, min(W - 1, i + 1))] * f
            if a > 0.02: out[y * W + x] = min(1.0, a)
    return out
def blend(bg, a, ink=(8, 8, 8)):                 # not pure black: 0x0000 is see-through on the pop-up layer
    r, g, b = rgb(bg)
    return pack(r + (ink[0] - r) * a, g + (ink[1] - g) * a, b + (ink[2] - b) * a)
done = 0
for a, word in TABS.items():
    w, h, n, pr, pp = struct.unpack_from("<HHIII", img, a - B)
    s0, cnt = struct.unpack_from("<HH", img, pr - B)
    assert (w, h, n, s0, cnt) == (W, H, 1, 0, W * H) and pp == pr + 4, f"{a:#x}: not stock's one-run 88x15 tab"
    vals = [struct.unpack_from("<H", img, pp - B + 2 * i)[0] for i in range(W * H)]
    bright = [v for v in vals if sum(rgb(v)) / 3 > 60]     # the bar colour: commonest NON-dark value (CONTOUR has more ink than bar)
    bg = max(set(bright), key=bright.count)
    if rgb(bg)[0] > 200 and rgb(bg)[2] < 80: bg = pack(0xFF, 0x40, 0x00)   # ON bar (stock orange 0xFC00) = the tab box fill (panel.c TRED)
    al = alpha(word)
    for i in range(W * H): struct.pack_into("<H", img, pp - B + 2 * i, blend(bg, al.get(i, 0.0)))
    done += 1
open(P, "wb").write(img)
print("DSP tabs redrawn:", done, "of", len(TABS))
