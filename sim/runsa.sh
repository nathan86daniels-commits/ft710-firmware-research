#!/usr/bin/env bash
# 19 Dec: cold run of a standalone sim script with the current symbols staged: runsa.sh script.py stage [out_dir]
S="$(cd "$(dirname "$0")" && pwd)"; ST=$2
arm-none-eabi-nm "$S/../../src/display/lean.elf" > "$S/syms_$ST.txt"
MSYS2_ARG_CONV_EXCL='*' wsl.exe -d Ubuntu -u root -- bash -c "mkdir -p /root/$ST; cp '${FT710_REPO:?set FT710_REPO to this repo as WSL sees it}/sim/syms_$ST.txt' /root/$ST/syms.txt"
SA_OUT=${3:-out_sa} SA_STAGE=$ST bash "$S/fast_sa.sh" "$1" --cold
