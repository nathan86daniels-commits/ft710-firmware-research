"""Re-font the firmware's own glyph sets to Michroma, in our colours (13 Dec). Offline: reads an image, labels every glyph
(sequence alignment + shape match), redraws it in its own cell and slot (same header, runs + pixels rewritten in place),
writes the image. Usage: python refont_all.py in.bin out.bin [sheet_prefix]"""
import json, os, re, struct, sys, collections
import numpy as np
sys.path.insert(0, '.')
from sprite import *
from PIL import Image, ImageDraw, ImageFont
src, dst = sys.argv[1], sys.argv[2]; sheets = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] != '-' else None
pool = int(sys.argv[4], 0) if len(sys.argv) > 4 else 0; pool_end = int(sys.argv[5], 0) if len(sys.argv) > 5 else 0   # overflow area for glyphs that do not fit their slot
img = bytearray(open(src, 'rb').read())
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "fonts", "Michroma-Regular.ttf")
# ---- templates: the hand-labelled 12x18 set
tab = open('../refont_tab.c').read()
addrs = [int(x, 16) for x in re.findall(r"0x([0-9A-F]{8})", tab.split("SK_CH")[0])]
labels = [eval(t) for t in re.findall(r"'(?:\\.|[^'\\])'", re.search(r"SK_CH\[\d+\] = \{(.*?)\};", tab, re.S).group(1))]
def info(a):
    w, h, px, n, pr, pp, k = decode(img, a)
    m = np.zeros((h, w)); cols = collections.Counter()
    for idx, c in px.items():
        x, y = idx % w, idx // w
        if y < h: r, g, b = rgb(c); m[y, x] = max(r, g, b) / 255.0; cols[c] += 1
    return dict(a=a, w=w, h=h, m=m, cols=cols, n=n, pr=pr, pp=pp, room=a - min(pr, pp))
def norm(m): return np.asarray(Image.fromarray((m * 255).astype(np.uint8)).resize((16, 24), Image.BILINEAR), dtype=float) / 255.0
T = {}
for a, ch in zip(addrs, labels): T.setdefault(ch, norm(info(a)['m']))
def sim(v, ch):
    t = T.get(ch)
    if t is None: return 0.35
    return 1.0 - np.abs(v - t).sum() / (v.sum() + t.sum() + 1e-9)
X = "\x01"                                             # a glyph we do not redraw (CR, LF, pound, return, back-quote)
SEQS = [
 "0123456789a&*@b\\" + X + "c:,d$.\"e=!fgh^-ijklABCDEFGHIJKLMNOPQRSTUVWXYZ<({[mnop%|+q?r)>}]s;#'/tu_vwxyz",
 "0123456789&*@a" + X + "\\b" + X + ":,c$.\"d=!efg^-hijkABCDEFGHIJKLMNOPQRSTUVWXYZ<({[" + X + "lmno%|+p?q>)}]r;#'/st_uvwxyz" + X,
 "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz&*@" + X + "\\" + X + ":,$.\"=!^-(<{[" + X + "#%|+?)>}];'/_" + X + X,
 "%+-.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZdkmpswz",      # the small red value set (FUNC values)
]
def align(G, S):                                       # global alignment, free end gaps on the sequence
    n, m = len(G), len(S); NEG = -1e9
    D = np.full((n + 1, m + 1), NEG); P = np.zeros((n + 1, m + 1), dtype=np.int8)
    D[0, :] = 0
    for i in range(1, n + 1):
        D[i, 0] = D[i - 1, 0] - 0.45; P[i, 0] = 1
        for j in range(1, m + 1):
            a = D[i - 1, j - 1] + sim(G[i - 1], S[j - 1]) - 0.3; b = D[i - 1, j] - 0.45; c = D[i, j - 1] - 0.08
            D[i, j], P[i, j] = max((a, 0), (b, 1), (c, 2))
    j = int(np.argmax(D[n])); score = D[n, j]; out = [None] * n; i = n
    while i > 0:
        p = P[i, j]
        if p == 0: out[i - 1] = S[j - 1]; i -= 1; j -= 1
        elif p == 1: i -= 1
        else: j -= 1
    return score, out
sets = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'glyph_sets.json')))
USE = [0, 1, 2, 3, 4, 5, 6, 7, 9, 12]
PAL = lambda c: (0xFFFF if min(rgb(c)) > 150 else                                                    # white
                 0xFA00 if rgb(c)[0] > 180 and rgb(c)[2] < 110 else                                    # red / yellow / orange -> our red FF3A28
                 0x349F if rgb(c)[2] > 150 and rgb(c)[0] < 120 else                                    # blue -> 3A8EE6
                 0x9CF4 if max(rgb(c)) > 90 else c)                                                    # grey
groups = []
for si in USE:
    cur = []
    for a in sets[si]:
        g = info(a); g['ink'] = max(g['cols'], key=lambda c: (sum(rgb(c)), g['cols'][c])) if g['cols'] else 0
        key = (g['w'], g['h'], PAL(g['ink']))
        if cur and cur[0]['key'] != key: groups.append(cur); cur = []
        g['key'] = key; g['v'] = norm(g['m']); cur.append(g)
    if cur: groups.append(cur)
done = skipped = toobig = 0; report = []
def render(ch, w, h, size, sq, base, bold):
    SS = 4; f = ImageFont.truetype(FONT, size * SS)
    W0 = int(f.getlength(ch)) + 8 * SS
    im = Image.new("L", (W0, (h + 8) * SS), 0)
    ImageDraw.Draw(im).text((4 * SS, (base + 4) * SS), ch, font=f, fill=255, anchor="ls", stroke_width=bold, stroke_fill=255)
    bb = im.getbbox()
    if not bb: return np.zeros((h, w))
    im = im.resize((max(1, int(round(W0 * sq / SS))), h + 8), Image.LANCZOS)
    a = np.asarray(im, dtype=float) / 255.0; a = a[4:4 + h]
    cols = np.nonzero(a.max(0) > 0.05)[0]
    if len(cols) == 0: return np.zeros((h, w))
    a = a[:, cols[0]:cols[-1] + 1]; gw = a.shape[1]
    if gw > w: a = np.asarray(Image.fromarray((a * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS), dtype=float) / 255.0; gw = w
    out = np.zeros((h, w)); x0 = (w - gw) // 2; out[:, x0:x0 + gw] = a
    return out
METR = {}                                              # b30: (w, h, ink) -> (size, sq, base, bold) of the last full font: a
for G in groups:                                       # font's tail (t u _ v w x y z opens the NEXT run) is drawn with it
    w, h = G[0]['w'], G[0]['h']
    if len(G) < 5 or (len(G) < 20 and G[0]['key'] not in METR): skipped += len(G); continue
    best = max((align([g['v'] for g in G], S) for S in SEQS), key=lambda t: t[0])
    lab = best[1]
    # metrics from the original caps: top and bottom rows of the group's H / E / 0
    if len(G) < 20:
        size, sq, base, bold = METR[G[0]['key']]
    else:
        rows = [np.nonzero(g['m'].max(1) > 0.4)[0] for g, c in zip(G, lab) if c in ("H", "E", "0", "8") and g['m'].sum() > 0]
        if not rows: skipped += len(G); continue
        top = int(np.median([r[0] for r in rows])); bot = int(np.median([r[-1] for r in rows])); cap = bot - top + 1
        f1 = ImageFont.truetype(FONT, 100); capr = (f1.getbbox("H")[3] - f1.getbbox("H")[1]) / 100.0; mw = f1.getlength("M") / 100.0
        if w >= 30: skipped += len(G); continue                # the big italic VFO digits: not ours to redraw (the panel draws the VFOs)
        size = cap * 0.90 / capr                               # 90 % of the original cap height
        sq = max(0.66, min(1.0, (w - 1) / (0.80 * size)))      # a typical letter (0.8 em) fills the cell; M / W squeeze on their own
        base = bot + 1 - int(round((cap - size * capr) / 2))
        bold = 1 if size < 20 else 2
        METR[G[0]['key']] = (size, sq, base, bold)
    ok = 0
    for g, ch in zip(G, lab):
        if ch is None or ch == X or g['m'].sum() == 0: skipped += 1; continue
        if ch == "|": ch = "|"
        ink = PAL(g['ink']); bgc = min(g['cols'], key=lambda c: sum(rgb(c))) if len(g['cols']) > 2 else 0
        if sum(rgb(bgc)) > 200: bgc = 0
        ir, ig, ib = rgb(ink); br, bg_, bb_ = rgb(bgc)
        ref = int((render(ch, w, h, size, sq, base, bold) >= 0.25).sum())      # what a proper drawing has
        for thr, bd in ((0.16, bold), (0.25, bold), (0.35, bold), (0.5, bold), (0.3, 0), (0.45, 0)):   # a little thinner if the slot is small
            cov = render(ch, w, h, size, sq, base, bd)
            runs = []; pix = []; flat = cov.flatten(); i = 0; N = len(flat)
            while i < N:
                if flat[i] >= thr:
                    j = i
                    while j < N and flat[j] >= thr and j // w == i // w: j += 1
                    runs.append((i, j - i))
                    for k in range(i, j):
                        t = min(1.0, flat[k] * 1.15); r_, g_, b_ = (int(br + (ir - br) * t), int(bg_ + (ig - bg_) * t), int(bb_ + (ib - bb_) * t))
                        v = ((r_ >> 3) << 11) | ((g_ >> 2) << 5) | (b_ >> 3); pix.append(v if v else 0x0020)
                    i = j
                else: i += 1
            if 4 * len(runs) + 2 * len(pix) <= g['room'] and len(pix) >= 0.6 * ref: break
        else:                                              # never thinned to bits: the proper drawing, in the overflow area
            cov = render(ch, w, h, size, sq, base, bold); thr = 0.25; runs = []; pix = []; flat = cov.flatten(); i = 0; N = len(flat)
            while i < N:
                if flat[i] >= thr:
                    j = i
                    while j < N and flat[j] >= thr and j // w == i // w: j += 1
                    runs.append((i, j - i))
                    for k in range(i, j):
                        t = min(1.0, flat[k] * 1.15); r_, g_, b_ = (int(br + (ir - br) * t), int(bg_ + (ig - bg_) * t), int(bb_ + (ib - bb_) * t))
                        v = ((r_ >> 3) << 11) | ((g_ >> 2) << 5) | (b_ >> 3); pix.append(v if v else 0x0020)
                    i = j
                else: i += 1
            g = dict(g); g['room'] = -1
        need = 4 * len(runs) + 2 * len(pix)
        if need <= g['room']: base_a = min(g['pr'], g['pp'])
        elif pool and pool + need <= pool_end:
            base_a = pool; pool += (need + 3) & ~3
            if len(img) < pool - B: img.extend(bytes(pool - B - len(img)))
            pooled = globals().get('pooled', 0) + 1; globals()['pooled'] = pooled
        else: toobig += 1; continue
        off = base_a - B
        for k, (s_, c_) in enumerate(runs): struct.pack_into("<HH", img, off + 4 * k, s_, c_)
        pa = base_a + 4 * len(runs)
        for k, v in enumerate(pix): struct.pack_into("<H", img, pa - B + 2 * k, v)
        struct.pack_into("<HHIII", img, g['a'] - B, w, h, len(runs), base_a, pa)
        done += 1; ok += 1
    report.append((hex(G[0]['a']), len(G), (w, h), hex(G[0]['key'][2]), round(best[0], 1), ok, round(size, 1), round(sq, 2)))
for r in report: print(r)
print("re-drawn", done, "left as they were", skipped, "did not fit", toobig, "in the overflow area", globals().get("pooled", 0), "pool end", hex(pool))
open(dst, 'wb').write(img)
if sheets:
    for si in USE:
        tiles = []
        for a in sets[si]:
            w, h, px, n, pr, pp, k = decode(img, a)
            t = Image.new('RGB', (w + 2, h + 2), (60, 0, 60))
            for idx, c in px.items():
                x, y = idx % w, idx // w
                if y < h: t.putpixel((1 + x, 1 + y), rgb(c))
            tiles.append(t)
        cw = max(t.width for t in tiles) + 1; chh = max(t.height for t in tiles) + 1; cols = max(1, 1200 // (cw * 2)); rows = (len(tiles) + cols - 1) // cols
        sh = Image.new('RGB', (cols * cw, rows * chh), (20, 20, 20))
        for i, t in enumerate(tiles): sh.paste(t, ((i % cols) * cw, (i // cols) * chh))
        sh.resize((sh.width * 2, sh.height * 2), Image.NEAREST).save(f"{sheets}{si:02d}.png")
