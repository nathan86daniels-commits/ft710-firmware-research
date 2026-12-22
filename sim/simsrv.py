#!/usr/bin/env python3
"""Snapshot server for the FT-710 simulator (16 Dec): boot the radio ONCE, then run every check in a fork() of the booted
process, so a check starts at "power on + 18 s" in a few milliseconds instead of ~80 s, and several checks run at once
(one CPU core each).

    started by sim/srv.sh (in WSL, under nix develop, cwd /root/ft-710-simulator); clients: sim/simc.py

A check script is run unchanged: inside the fork `Radio(...)` hands back the booted radio, and its first r.run() calls
use up the 18 s the boot already ran (so the usual `r.run(18)` costs nothing). A script whose Radio(...) asks for anything
else (sd=, hold=, other disp_ips, ...) gets a real cold Radio, as before.

Booted radios are kept per firmware pair (MAIN md5 + DISPLAY md5). A request for a DISPLAY build that has not been booted
yet is served WARM when a radio with the same MAIN is already booted: the bytes that differ between the two DISPLAY images
are written into the running radio's RAM (the firmware runs from RAM at 0x20100000), our lean .bss is zeroed (its layout
can move between builds), and the CPU's translated-code cache is flushed. mode "cold" in a request skips all of this.
WARM is for iterating; the safety gate before a flash is still one cold check (simc.py --cold).
"""
import hashlib, json, os, socket, sys, tempfile, time, traceback

ROOT = "/root/ft-710-simulator"
SOCK = "/root/simsrv.sock"
BOOT_S = 18.0
LOAD = 0x20100000
OURS = (0x2042C000, 0x20440000)            # our part of the DISPLAY image (fwbuild/lean/patch.py AT .. LIMIT)
KEEP = 3                                  # booted radios kept (each ~0.5 GB, copy-on-write when forked)
os.chdir(ROOT)
for p in ("system", "tools", "sim"):
    sys.path.insert(0, os.path.join(ROOT, p))
import sfl                                 # noqa: E402
import cosim                               # noqa: E402
from unicorn.arm_const import UC_ARM_REG_PC   # noqa: E402,F401

booted = {}                                # (main md5, disp md5) -> dict(r, disp, t)
md5 = lambda b: hashlib.md5(b).hexdigest()


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, file=sys.stderr, flush=True)


def load_pair(main_sfl, disp_sfl):
    main_raw, disp_raw = open(main_sfl, "rb").read(), open(disp_sfl, "rb").read()
    return md5(main_raw), md5(disp_raw), sfl.decode(main_raw[sfl.HDR:]), sfl.decode(disp_raw[sfl.HDR:])


def boot(main_img, disp_img):
    f = tempfile.NamedTemporaryFile(suffix=".srec", delete=False); f.write(main_img); f.close()
    t0 = time.time()
    r = cosim.Radio(main_image=f.name, display_image=disp_img, disp_ips=300 * 10**6)
    r.run(BOOT_S)
    log("booted in %.1f s" % (time.time() - t0))
    return r


def swap_display(r, old, new, bss):
    """Write the new DISPLAY image into the booted radio: only the bytes that differ."""
    uc = r.disp.uc
    n = max(len(old), len(new)); old = old.ljust(n, b"\0"); new = new.ljust(n, b"\0")
    runs, C = [], 4096
    for c in range(0, n, C):                       # only the bytes that differ: a byte the firmware changed at run time
        if old[c:c + C] == new[c:c + C]:           # (its .data) next to one of ours is left as the running radio has it
            continue
        i, e = c, min(n, c + C)
        while i < e:
            if old[i] != new[i]:
                j = i
                while j < e and old[j] != new[j]:
                    j += 1
                if runs and runs[-1][1] == i:
                    runs[-1] = (runs[-1][0], j)
                else:
                    runs.append((i, j))
                i = j
            else:
                i += 1
    for a, b in runs:
        uc.mem_write(LOAD + a, new[a:b])
    # our whole area (code, tables, .bss, glyph pool) from the new image: the old build's variables lived where the new
    # build may keep constants that happen to equal the old image's bytes (b35: SC_FILL entries kept b34's .bss values)
    a, b = OURS[0] - LOAD, min(OURS[1] - LOAD, len(new))
    uc.mem_write(OURS[0], new[a:b])
    if bss:
        a, b = bss
        uc.mem_write(a, b"\0" * (b - a))
    uc.ctl_flush_tb()
    return sum(b - a for a, b in runs), len(runs)


def child(conn, req, ent, swap):
    """Runs in the fork: stdout/stderr go to the client."""
    os.dup2(conn.fileno(), 1); os.dup2(conn.fileno(), 2)
    sys.stdout = os.fdopen(1, "w", buffering=1); sys.stderr = sys.stdout
    code = 0
    try:
        r = ent["r"] if ent else None
        if swap:
            nb, nr = swap_display(r, *swap)
            # what the firmware draws only at start-up or on a change (the ATT row values) was drawn by the old build:
            # open and close FUNC so it repaints the main screen with the new code (+2.4 s radio time)
            r.tap_key("FUNC"); r.run(1.2); r.tap_key("FUNC"); r.run(1.2)
            print("[simsrv] WARM: %d bytes in %d places swapped into a radio booted with another DISPLAY build, FUNC open/close to repaint" % (nb, nr))
        elif r is not None:
            print("[simsrv] booted radio reused (same build)")
        credit = [BOOT_S if r is not None else 0.0]
        real_radio = cosim.Radio

        def radio(*a, **k):
            extra = {x: v for x, v in k.items() if x not in ("main_image", "display_image")}
            if r is None or a or extra not in ({}, {"disp_ips": 300 * 10**6}):
                credit[0] = 0.0
                print("[simsrv] this script needs its own radio: COLD boot")
                return real_radio(*a, **k)
            run0 = r.run

            def run(s):
                use = min(credit[0], s); credit[0] -= use
                return run0(s - use) if s - use > 0 else False
            r.run = run
            return r
        cosim.Radio = radio
        src = open(req["script"]).read()
        g = {"__name__": "__main__", "__file__": req["script"]}
        t0 = time.time()
        exec(compile(src, req["script"], "exec"), g)
        print("[simsrv] check ran in %.1f s" % (time.time() - t0))
    except SystemExit as e:
        code = e.code if isinstance(e.code, int) else 0
    except BaseException:
        traceback.print_exc(); code = 1
    print("__EXIT__ %d" % code)
    sys.stdout.flush()
    os._exit(0)


def serve():
    if os.path.exists(SOCK):
        os.unlink(SOCK)
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); s.bind(SOCK); s.listen(16)
    log("listening on", SOCK)
    while True:
        try:
            while os.waitpid(-1, os.WNOHANG)[0] > 0:
                pass
        except ChildProcessError:
            pass
        conn, _ = s.accept()
        try:
            req = json.loads(conn.makefile("r").readline())
            if req.get("cmd") == "status":
                conn.sendall((json.dumps({k[0][:8] + "/" + k[1][:8]: round(time.time() - v["t"]) for k, v in booted.items()}) + "\n__EXIT__ 0\n").encode())
                conn.close(); continue
            if req.get("cmd") == "quit":
                conn.sendall(b"bye\n__EXIT__ 0\n"); conn.close(); break
            ent, swap = None, None
            if req.get("mode") != "cold":
                mm, dm, mimg, dimg = load_pair(req["main"], req["disp"])
                ent = booted.get((mm, dm))
                if ent is None:
                    same_main = [v for k, v in booted.items() if k[0] == mm]
                    if same_main and req.get("mode") != "boot":
                        ent = max(same_main, key=lambda v: v["t"])
                        swap = (ent["disp"], dimg, tuple(req["bss"]) if req.get("bss") else None)
                        log("warm swap: DISPLAY", dm[:8], "into a radio booted with", md5(ent["disp"])[:8])
                    else:
                        conn.sendall(b"[simsrv] first check of this MAIN build: booting (~1 min), kept for the next checks\n")
                        ent = booted[(mm, dm)] = {"r": boot(mimg, dimg), "disp": dimg, "t": time.time()}
                        while len(booted) > KEEP:
                            del booted[min(booted, key=lambda k: booted[k]["t"])]
                ent["t"] = time.time()
            pid = os.fork()
            if pid == 0:
                s.close(); child(conn, req, ent, swap)
            conn.close()
        except Exception:
            try:
                conn.sendall(("[simsrv] " + traceback.format_exc() + "__EXIT__ 1\n").encode()); conn.close()
            except Exception:
                pass


if __name__ == "__main__":
    serve()
