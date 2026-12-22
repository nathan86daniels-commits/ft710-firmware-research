"""LANE-SWR: asm.py for sources too long for one Windows command line (cmd.exe limit 8191 chars).
Same two-pass idea (Ghidra AsmLines, labels resolved here), but the line list is sent in chunks; each chunk is assembled
at the address the previous chunk ended at, with every label as an absolute address. Repeats until the labels settle.
usage: asm_chunks.py file.s ORG out.hex"""
import os
import sys, re, subprocess
src, org, out = sys.argv[1], int(sys.argv[2], 16), sys.argv[3]
lines = []
for l in open(src):
    l = l.split(';')[0].rstrip()
    if not l.strip(): continue
    m = re.match(r'(\w+):\s*(.*)', l.strip())
    lab, ins = (m.group(1), m.group(2)) if m else (None, l.strip())
    lines.append((lab, ins))
labels = {lab: org + 3 * i for i, (lab, _) in enumerate(lines) if lab}
LIM = 3500
def one(at, inss):
    r = subprocess.run(['bash', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools', 'run_asm.sh'), hex(at), '~'.join(inss)], capture_output=True, text=True)
    asm = [re.search(r'ASM (\w+): (\w+)', x) for x in r.stdout.splitlines() if 'ASM ' in x]
    if len(asm) != len(inss):
        err = [x for x in r.stdout.splitlines() if 'rror' in x or 'ASM ' in x]
        print('\n'.join(err[-15:]) or r.stdout[-3000:]); print('failed at chunk line', len(asm), 'addr', hex(int(asm[-1].group(1), 16)) if asm else hex(at), inss[len(asm)] if len(asm) < len(inss) else '', {k: hex(v) for k, v in CUR.items()}); sys.exit('assembly failed')
    return [(int(a.group(1), 16), a.group(2)) for a in asm]
CUR = {}
def run(addr_of, first=False):
    CUR.clear(); CUR.update(addr_of)
    sub = lambda ins: re.sub(r'\b([a-z]\w*)\b', lambda m: hex(addr_of[m.group(1)]) if m.group(1) in addr_of else m.group(1), ins)
    text = [sub(ins) for _, ins in lines]
    if first:   # sizes only: every short branch gets a near target (the size is fixed by its .B suffix)
        text = ['RAW 0000' if re.match(r'^B\w+\.B ', t) else t for t in text]   # Bcc.B / BRA.B are 2 bytes
    res, i, at = [], 0, org
    while i < len(text):
        j, n = i, 0
        while j < len(text) and n + len(text[j]) + 1 < LIM: n += len(text[j]) + 1; j += 1
        r = one(at, text[i:j]); res += r
        at = r[-1][0] + len(r[-1][1]) // 2; i = j
    return res
for p in range(6):
    res = run(labels, p == 0)
    new = {lab: res[i][0] for i, (lab, _) in enumerate(lines) if lab}
    print('pass', p, 'bytes', sum(len(b) for _, b in res) // 2, flush=True)
    if new == labels and p: break
    labels = new
else: sys.exit('labels did not settle')
open(out, 'w').write(''.join(b for _, b in res))
print('labels', {k: hex(v) for k, v in labels.items()}, 'bytes', len(''.join(b for _, b in res)) // 2)
