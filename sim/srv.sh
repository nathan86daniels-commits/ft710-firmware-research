#!/usr/bin/env bash
# The snapshot server (in WSL): bash srv.sh   (fast.sh starts it when needed; stop: python3 simc.py --quit)
cd /root/ft-710-simulator && . /nix/var/nix/profiles/default/etc/profile.d/nix-daemon.sh
exec nix develop -c python3 "${FT710_REPO:?set FT710_REPO to this repo as WSL sees it}/sim/simsrv.py"
