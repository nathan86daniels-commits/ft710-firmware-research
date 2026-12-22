#!/usr/bin/env bash
# Assemble RX lines with Ghidra: run_asm.sh ADDRESS "line1~line2~..."   (used by src/display/main/asm.py and asm_chunks.py)
# GHIDRA_HOME = your Ghidra folder; GHIDRA_PROJECT = folder of a project "ft710" holding MAIN's image as firmware.bin (RX, base FFF80000).
set -e; HERE="$(cd "$(dirname "$0")" && pwd)"
"${GHIDRA_HOME:?set GHIDRA_HOME}/support/analyzeHeadless" "${GHIDRA_PROJECT:?set GHIDRA_PROJECT}" ft710 -process firmware.bin -noanalysis \
  -scriptPath "$HERE" -postScript AsmLines.java "$@" 2>&1
