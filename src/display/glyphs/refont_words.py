"""Redraw every whole-word sprite in Michroma (13 Dec): text from words_text.py (by index in words.json), same header and
slot, our colours. '~' copies are dark text for the light pop-up buttons. Usage: python refont_words.py in.bin out.bin [sheet]"""
import json, struct, sys, collections
import numpy as np
sys.path.insert(0, '.')
from sprite import *
import os
if os.environ.get('SA_WORDS'):
    exec(open(os.environ['SA_WORDS'] + '_text.py').read())
else:
    from words_text import WORDS
from PIL import Image, ImageDraw, ImageFont
src, dst = sys.argv[1], sys.argv[2]; sheet = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] != '-' else None
img = bytearray(open(src, 'rb').read()); orig = bytes(img)
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "fonts", "Michroma-Regular.ttf")
f1 = ImageFont.truetype(FONT, 100); CAPR = (f1.getbbox("H")[3] - f1.getbbox("H")[1]) / 100.0
PAL = lambda c: (0xFFFF if min(rgb(c)) > 150 else 0xFA00 if rgb(c)[0] > 180 and rgb(c)[2] < 110 else
                 0x349F if rgb(c)[2] > 150 and rgb(c)[0] < 140 else 0x9CF4 if max(rgb(c)) > 90 else c)
W = json.load(open(os.environ['SA_WORDS'] + '_stock.json' if os.environ.get('SA_WORDS') else 'words.json')); done = skip = nofit = 0; tiles = []
RUNS = {}; PRUSE = collections.Counter(struct.unpack_from('<I', orig, o['a'] - B + 8)[0] for o in W)
print('shared run tables:', sum(1 for v in PRUSE.values() if v > 1))
for o, text in zip(W, WORDS):
    if not text: skip += 1; continue
    dark = text.endswith("~"); text = text.rstrip("~")
    a = o['a']
    # STANDALONE: stock image; skip headers that are not a plain stock sprite of this size (SQ9PD-only words)
    try:
        import struct as _st
        _w, _h, _n, _pr, _pp = _st.unpack_from("<HHIII", orig, a - B)
        if (_w, _h) != (o['w'], o['h']) or not (B <= _pr < B + len(orig) and B <= _pp < B + len(orig)) or _n == 0: raise ValueError
        w, h, px, n, pr, pp, k = decode(orig, a)
    except Exception:
        skip += 1; continue
    cols = collections.Counter(px.values())
    m = np.zeros((h, w))
    for idx, c in px.items():
        x, y = idx % w, idx // w
        if y < h: m[y, x] = 1
    lum = lambda c: sum(rgb(c))
    if dark:                                               # outline copy: the letters are the DARK part
        ink0 = min((c for c, nn in cols.items() if nn >= max(3, len(px) // 20)), key=lum); bg0 = max(cols, key=lum)
        ink = ink0; bgc = bg0
        inkmask = np.zeros((h, w))
        for idx, c in px.items():
            x, y = idx % w, idx // w
            if y < h and lum(c) < (lum(ink) + lum(bgc)) / 2: inkmask[y, x] = 1
        mm = inkmask if inkmask.sum() > 10 else m
    else:
        ink = PAL(max(cols, key=lambda c: (lum(c), cols[c]))); bgc = min(cols, key=lum) if len(cols) > 2 else 0
        if lum(bgc) > 200: bgc = 0
        thrl = lum(max(cols, key=lum)) * 0.45
        mm = np.zeros((h, w))
        for idx, c in px.items():
            x, y = idx % w, idx // w
            if y < h and lum(c) >= thrl: mm[y, x] = 1
    if dark: ink = 0xFFFF; bgc = 0x2104                  # b29: the pop-up buttons are dark now: white letters
    ys = np.nonzero(mm.max(1) > 0)[0]; xs = np.nonzero(mm.max(0) > 0)[0]
    if len(ys) == 0: skip += 1; continue
    top, bot = ys[0], ys[-1]; cap = bot - top + 1; cx = (xs[0] + xs[-1] + 1) / 2.0
    if any(ch in text for ch in "gjpqy") and not text.isupper(): cap = int(cap * 0.8)
    size = cap * 0.92 / CAPR * float(os.environ.get('SA_CAP_SCALE', '1'))   # STANDALONE: smaller stock soft-key words
    SS = 4
    for attempt in range(12):
        f = ImageFont.truetype(FONT, max(6, int(size * SS)))
        natw = f.getlength(text) / SS; sq = min(1.0, (w - 2) / natw)
        if sq >= 0.62: break
        size *= 0.93
    ok = False
    for bold in ((1 if size < 22 else 2), 0):
        im = Image.new("L", (int(natw * SS) + 8 * SS, (h + 8) * SS), 0)
        base = bot + 1 - int(round((cap - size * CAPR) / 2))
        ImageDraw.Draw(im).text((4 * SS, (base + 4) * SS), text, font=f, fill=255, anchor="ls", stroke_width=bold, stroke_fill=255)
        im = im.resize((max(1, int(round(im.width * sq / SS))), h + 8), Image.LANCZOS)
        arr = np.asarray(im, dtype=float) / 255.0; arr = arr[4:4 + h]
        c0 = np.nonzero(arr.max(0) > 0.05)[0]
        if len(c0) == 0: break
        arr = arr[:, c0[0]:c0[-1] + 1]; gw = arr.shape[1]
        if gw > w: arr = arr[:, :w]; gw = w
        x0 = int(round(cx - gw / 2.0)); x0 = max(0, min(w - gw, x0))
        cov = np.zeros((h, w)); cov[:, x0:x0 + gw] = arr
        ir, ig, ib = rgb(ink); br, bg_, bb_ = rgb(bgc); ok = False
        # never outside the sprite's own two tables: runs in the old run table (4 n bytes at pr), pixels in the old pixel
        # table (2 k bytes at pp). Colour copies can SHARE a run table: the first one to be rewritten fixes it for the rest.
        shared = RUNS.get(pr)
        for thr in ((None,) if shared else (0.16, 0.25, 0.35, 0.5, 0.65)):
            if shared: runs = shared
            else:
                runs = []; flat = cov.flatten(); i = 0; N = len(flat)
                while i < N:
                    if flat[i] >= thr:
                        j = i
                        while j < N and flat[j] >= thr and j // w == i // w: j += 1
                        runs.append((i, j - i)); i = j
                    else: i += 1
            npx = sum(c_ for _, c_ in runs)
            contig = (pp == pr + 4 * n) and not shared and PRUSE[pr] == 1     # [runs][pixels] back to back: one budget, re-laid out
            if (contig and 4 * len(runs) + 2 * npx <= 4 * n + 2 * k) or (len(runs) <= n and npx <= k): ok = True; break
        if ok: break
    if not ok: nofit += 1; continue
    flat = cov.flatten(); pix = []
    for s_, c_ in runs:
        for q in range(s_, s_ + c_):
            t = min(1.0, max(flat[q], 0.2) * 1.15); r_, g_, b_ = int(br + (ir - br) * t), int(bg_ + (ig - bg_) * t), int(bb_ + (ib - bb_) * t)
            v = ((r_ >> 3) << 11) | ((g_ >> 2) << 5) | (b_ >> 3); pix.append(v if (v or dark) else 0x0020)
    if not shared:
        if PRUSE[pr] > 1: RUNS[pr] = runs
        for q, (s_, c_) in enumerate(runs): struct.pack_into("<HH", img, pr - B + 4 * q, s_, c_)
    npp = pr + 4 * len(runs) if contig else pp
    for q, v in enumerate(pix): struct.pack_into("<H", img, npp - B + 2 * q, v)
    struct.pack_into("<I", img, a - B + 4, len(runs)); struct.pack_into("<I", img, a - B + 12, npp)
    done += 1
print("words redrawn", done, "left", skip, "did not fit", nofit)
open(dst, 'wb').write(img)
if sheet:
    per = 96; idxs = [i for i, t in enumerate(WORDS) if t]
    for k in range(0, len(idxs), per):
        sh = Image.new('RGB', (4 * 300, 24 * 34), (60, 60, 70))
        for q, i in enumerate(idxs[k:k + per]):
            ww, hh, px, *_ = decode(img, W[i]['a']); cx_, cy_ = (q // 24) * 300, (q % 24) * 34
            dk = WORDS[i].endswith("~")
            for yy in range(hh):
                for xx in range(min(ww, 290)): sh.putpixel((cx_ + 2 + xx, cy_ + 2 + yy), (200, 200, 205) if dk else (10, 10, 12))
            for idx, c in px.items():
                x, y = idx % ww, idx // ww
                if y < hh and x < 290: sh.putpixel((cx_ + 2 + x, cy_ + 2 + y), rgb(c))
        sh.save(f"{sheet}{k // per}.png")
