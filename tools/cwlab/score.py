import json, sys, re, collections
idx = {i["name"]: i for i in json.load(open(__import__("os").environ.get("IDX", "index.json")))}
norm = lambda s: " ".join(re.sub(r"[^A-Z0-9/?=.,+*: -]", "*", s.upper()).split())
def edit(a, b):
    p = list(range(len(b) + 1))
    for i, x in enumerate(a, 1):
        c = [i]
        for j, y in enumerate(b, 1): c.append(min(p[j] + 1, c[j - 1] + 1, p[j - 1] + (x != y)))
        p = c
    return p[-1]
def load(f): return {l.split("\t")[0].split("/")[-1].replace(".s16", ""): l.rstrip("\n").split("\t", 1)[1] for l in open(f, encoding="utf-8", errors="replace") if "\t" in l}
def cer(i, h, sp): r, h = norm(i["text"]), norm(h); r, h = (r, h) if sp else (r.replace(" ", ""), h.replace(" ", "")); return min(1.0, edit(r, h) / max(1, len(r)))
if __name__ == "__main__":
    runs = {a.split("/")[-1].replace(".txt", ""): load(a) for a in sys.argv[1:]}; keys = [k for k in idx if all(k in r for r in runs.values())]; t = [k for k in keys if idx[k]["cond"] != "noise"]
    print("characters wrong (word gaps ignored), %d clips" % len(t)); print("%-22s" % "" + "".join("%12s" % r for r in runs))
    def line(n, ks):
        if ks: print("%-22s" % n + "".join("%11.0f%%" % (100 * sum(cer(idx[k], r[k], False) for k in ks) / len(ks)) for r in runs.values()))
    for s in sorted({idx[k]["snr"] for k in t}): line("SNR %+d dB" % s, [k for k in t if idx[k]["snr"] == s])
    for c in sorted({idx[k]["cond"] for k in t}): line(c + " (10 dB up)", [k for k in t if idx[k]["cond"] == c and idx[k]["snr"] >= 10])
    for a, b in ((8, 18), (18, 26), (26, 34), (34, 50)): line("%d-%d wpm (10 dB up)" % (a, b - 1), [k for k in t if a <= idx[k]["wpm"] < b and idx[k]["snr"] >= 10])
    line("ALL 0 dB up", [k for k in t if idx[k]["snr"] >= 0]); line("ALL", t)
    print("%-22s" % "with word gaps" + "".join("%11.0f%%" % (100 * sum(cer(idx[k], r[k], True) for k in t if idx[k]["snr"] >= 0) / max(1, len([k for k in t if idx[k]["snr"] >= 0]))) for r in runs.values()))
    nz = [k for k in keys if idx[k]["cond"] == "noise"]; print("%-22s" % "letters from noise" + "".join("%12d" % sum(len(r[k].replace(" ", "")) for k in nz) for r in runs.values()))
