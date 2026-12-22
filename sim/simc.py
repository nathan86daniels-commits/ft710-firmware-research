#!/usr/bin/env python3
"""Client for simsrv.py (runs in WSL, plain python3): simc.py SCRIPT [--cold|--boot] [--bss START END] [--status|--quit]
Sends one check to the snapshot server and prints its output as it runs. Exit code = the script's."""
import json, socket, sys

SOCK = "/root/simsrv.sock"
import os
D = os.environ.get("SIMC_DIR", "/root/lean/")   # standalone build: SIMC_DIR=/root/sa/ (fast_sa.sh)
a = sys.argv[1:]
req = {"main": D + "FT-710_MAIN_V0112.SFL", "disp": D + "FT-710_DISPLAY_V0108.SFL"}
if "--status" in a: req["cmd"] = "status"
elif "--quit" in a: req["cmd"] = "quit"
else:
    req["script"] = a[0]
    req["mode"] = "cold" if "--cold" in a else "boot" if "--boot" in a else "auto"
    if "--bss" in a:
        i = a.index("--bss"); req["bss"] = [int(a[i + 1], 16), int(a[i + 2], 16)]
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
try:
    s.connect(SOCK)
except OSError:
    print("simsrv is not running (sim/srv.sh)"); sys.exit(3)
s.sendall((json.dumps(req) + "\n").encode())
code, buf = 1, b""
while True:
    d = s.recv(65536)
    if not d:
        break
    buf += d
    while b"\n" in buf:
        line, buf = buf.split(b"\n", 1)
        t = line.decode("utf-8", "replace")
        if t.startswith("__EXIT__"):
            code = int(t.split()[1])
        else:
            print(t, flush=True)
if buf:
    print(buf.decode("utf-8", "replace"))
sys.exit(code)
