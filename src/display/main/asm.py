"""Two-pass RX assembly through Ghidra AsmLines (labels resolved in Python). usage: asm.py file.s ORG out.hex"""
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
labels = {lab: org + 3 * i for i, (lab, _) in enumerate(lines) if lab}   # first guess ~3 bytes/line, so short branches stay in range
def run(addr_of):
    text = '~'.join(re.sub(r'\b([a-z]\w*)\b', lambda m: hex(addr_of[m.group(1)]) if m.group(1) in addr_of else m.group(1), ins) for _, ins in lines)
    r = subprocess.run(['bash', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools', 'run_asm.sh'), hex(org), text], capture_output=True, text=True)
    out_l = [x for x in r.stdout.splitlines() if 'ASM ' in x or 'ALLBYTES' in x or 'rror' in x]
    asm = [re.search(r'ASM (\w+): (\w+)', x) for x in out_l if 'ASM ' in x]
    if len(asm) != len(lines): print('\n'.join(out_l[-20:]) or r.stdout[-3000:]); sys.exit('assembly failed')
    return [(int(a.group(1), 16), a.group(2)) for a in asm], out_l
for p in range(3):
    res, log = run(labels)
    new = {lab: res[i][0] for i, (lab, _) in enumerate(lines) if lab}
    if new == labels and p: break
    labels = new
print('\n'.join(x.split('AsmLines.java> ')[-1] for x in log if 'ASM ' in x))
open(out, 'w').write(''.join(b for _, b in res))
print('labels', {k: hex(v) for k, v in labels.items()}, 'bytes', len(''.join(b for _, b in res)) // 2)
