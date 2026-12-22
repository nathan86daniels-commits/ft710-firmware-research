#!/usr/bin/env bash
# Standalone build (stock-based): like fast.sh, but stages flash/${SA_OUT:-out_sa} into /root/sa (never /root/lean)
# Like go.sh, but through the snapshot server (simsrv.py): no 80 s boot, several checks can run at once.
# Starts the server if it is not running (its first check of a MAIN build boots once, ~1 min).
set -e
S="$(cd "$(dirname "$0")" && pwd)"; L="$S/../../src/display"
W="${SA_W:-${FT710_REPO:?set FT710_REPO to this repo as WSL sees it}}"
NM=arm-none-eabi-nm
BSS=""
if [ -f "$L/lean.elf" ]; then
  a=$($NM "$L/lean.elf" | awk '/ __bss_start$/{print $1}'); b=$($NM "$L/lean.elf" | awk '/ __bss_end$/{print $1}')
  [ -n "$a" ] && BSS="--bss $a $b"
fi
wslr() { MSYS2_ARG_CONV_EXCL='*' wsl.exe -d Ubuntu -u root -- "$@" 2>&1 | tr -d '\000' | grep -v SQLite; }
MSYS2_ARG_CONV_EXCL='*' wsl.exe -d Ubuntu -u root -- bash -c "python3 '$W/sim/simc.py' --status" >/dev/null 2>&1 || {
  # a hidden Windows-side wsl.exe holds the server: WSL stops Ubuntu (and everything in it) a few seconds after the
  # last wsl.exe ends, so a server started from a short wsl.exe call would not live to the next check
  echo "starting simsrv..."
  powershell.exe -NoProfile -Command "Start-Process wsl.exe -WindowStyle Hidden -ArgumentList '-d','Ubuntu','-u','root','--','bash','-c','\"bash ''$W/sim/srv.sh'' >/root/simsrv.log 2>&1\"'"
  for i in $(seq 1 30); do sleep 1; wslr bash -c "test -S /root/simsrv.sock && grep -q listening /root/simsrv.log" >/dev/null && break; done
  wslr tail -1 /root/simsrv.log; }
# 18 Dec: --cold runs in a NEW process (not a fork of simsrv): the RX core (librx) keeps global state per process, and a
# cold MAIN created in a fork of a server that holds a booted radio with a DIFFERENT MAIN (e.g. the lean build's) inherits
# its state: stock MAIN then never ACKs DISPLAY key frames and the DISPLAY restarts the radio (sim/stall.py,
# nokeytest.py). A fresh process boots exactly like the real thing.
if [ "${2:-}" = "--cold" ]; then
  wslr bash -c "mkdir -p /root/${SA_STAGE:-sa} /root/cold; cp '$W/flash/${SA_OUT:-out_sa}/FT-710/'*.SFL /root/${SA_STAGE:-sa}/; tr -d '\r' < '$W/sim/$1' > /root/ft-710-simulator/work/$1; cd /root/ft-710-simulator && . /nix/var/nix/profiles/default/etc/profile.d/nix-daemon.sh && time nix develop -c python3 work/$1 2>&1 | grep -v SQLite; cp /root/cold/swr_*.png '$W/sim/' 2>/dev/null; true"
  exit 0
fi
wslr bash -c "mkdir -p /root/${SA_STAGE:-sa} /root/cold; cp '$W/flash/${SA_OUT:-out_sa}/FT-710/'*.SFL /root/${SA_STAGE:-sa}/; tr -d '\r' < '$W/sim/$1' > /root/ft-710-simulator/work/$1; cd /root/ft-710-simulator && time SIMC_DIR=/root/${SA_STAGE:-sa}/ python3 '$W/sim/simc.py' work/$1 ${2:-} $BSS; cp /root/cold/swr_*.png '$W/sim/' 2>/dev/null; true"
