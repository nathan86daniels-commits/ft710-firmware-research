#!/usr/bin/env bash
# STANDALONE build (17 Dec): our lean panel on Yaesu's stock DISPLAY; no SQ9PD code. Phase 1: stock MAIN.
# Output: sa_display.bin here, packed pair in flash/${SA_OUT:-out_sa}/FT-710 (stock SFLs as templates, pack_sa.py).
set -e -o pipefail; cd "$(dirname "$0")"; G="${ARMGNU:+$ARMGNU/}"
# LANE-SWR: MAIN SWR SCAN state machine (main/swr_sa.src -> swr_sa.s -> swr_sa.hex at FFFF1900): regenerate the .s;
# the .hex is assembled by hand (Ghidra, slow): cd main && python asm_chunks.py swr_sa.s FFFF1900 swr_sa.hex
(cd main && python gen_swr_sa.py >/dev/null)
(cd main && python patch_main_sa.py)
CF="-mcpu=cortex-a9 -marm -Os -ffreestanding -nostdlib -fno-builtin -fno-common -ffunction-sections -fdata-sections -Wall -Wno-misleading-indentation -DSTANDALONE"
# LANE-SWR: + swr_sa (compile list and link line)
for f in panel gfx touch fonts_lean dial_face refont refont_tab func_tab ft710_pal scope scope_tab_lean spec swr_sa; do "${G}arm-none-eabi-gcc" $CF -c $f.c -o $f.o; done
"${G}arm-none-eabi-gcc" -mcpu=cortex-a9 -marm -c start.S -o start.o
# LANE-CW begin: CW DECODE (cw_sa.c: audio-frame hook cw_af_hook at 0x20133284, decoder, text window)
"${G}arm-none-eabi-gcc" $CF -c cw_sa.c -o cw_sa.o; LANE_CW_O="cw_sa.o"; LANE_CW_U=",-u,cw_af_hook"
# LANE-CW end
"${G}arm-none-eabi-gcc" -mcpu=cortex-a9 -marm -nostdlib -T link.ld start.o panel.o gfx.o touch.o fonts_lean.o dial_face.o refont.o refont_tab.o func_tab.o ft710_pal.o scope.o scope_tab_lean.o spec.o swr_sa.o $LANE_CW_O -lgcc -o lean.elf -Wl,--no-warn-rwx-segments,--gc-sections,-u,lean_memcpy3d,-u,lean_line,-u,lean_lv3d,-u,wf_main_hook,-u,wf_sub_hook$LANE_CW_U
"${G}arm-none-eabi-objcopy" -O binary lean.elf lean.bin
python patch_sa.py
# phase 3 (18 Dec): our lettering on the stock image: the firmware's glyph sets and whole words (same header addresses as
# the lean build), plus stock's own 104x22 soft-key words (y 439 on GR0; SQ9PD replaced these)
END=$("${G}arm-none-eabi-nm" lean.elf | grep " __code_end$" | cut -d' ' -f1)
(cd glyphs && python refont_all.py ../sa_display.bin ../sa_display.bin - 0x$END 0x2041EF74 | tail -1)
(cd glyphs && python refont_words.py ../sa_display.bin ../sa_display.bin - | tail -1)
(cd glyphs && SA_WORDS=sk_words SA_CAP_SCALE=0.62 python refont_words.py ../sa_display.bin ../sa_display.bin - | tail -1)
# the DSP knob tabs (selected grey / ON red): stock's one-run 88x15 sprites, pixel values rewritten in our lettering
(cd glyphs && python refont_tabs_stock.py ../sa_display.bin | tail -1)
python pack_sa.py --disp sa_display.bin --main ${SA_MAIN:-sa_main.bin} --out "../../flash/${SA_OUT:-out_sa}"
# 19 Dec: SA_QUICK=1 = a test build for the owner's radio: stop here (no release gate, TX-range pair or web patch data).
# Anything that is shared or published needs the full build (no SA_QUICK).
if [ "${SA_QUICK:-0}" = 1 ]; then echo "QUICK BUILD (not gated: never publish)"; exit 0; fi
# 18 Dec: clean-room release gate (SQ9PD / Yaesu byte copies in OUR code); reported, not fatal for local test builds
python release_gate.py | tail -1 || true
# LANE-TX begin: OPT-IN extended TX range pair (licensed MARS/CAP-type use only; off unless SA_TXRANGE=1).
# Same DISPLAY + this MAIN with 4 bytes NOPed (txrange_sa.py, docs/transmit-options.md) -> flash/out_sa_txrange
if [ "${SA_TXRANGE:-0}" = 1 ]; then
  python txrange_sa.py | tail -3
  SA_GATE_OUT=out_sa_txrange python release_gate.py | tail -2 || true
fi
# LANE-TX end
# LANE-4K begin: OPT-IN 50-4000 Hz SSB TX BPF for every region (off unless SA_BPF4K=1). Same DISPLAY + MAIN with 6 bytes
# NOPed (bpf4k_sa.py, docs/transmit-options.md) -> flash/out_sa_bpf4k, and with SA_TXRANGE=1 also out_sa_txrange_bpf4k
if [ "${SA_BPF4K:-0}" = 1 ]; then
  [ "${SA_TXRANGE:-0}" = 1 ] || rm -f sa_main_txrange.bin   # no stale TX range MAIN may feed the combined pair
  python bpf4k_sa.py
  SA_GATE_OUT=out_sa_bpf4k python release_gate.py | tail -2 || true
  if [ "${SA_TXRANGE:-0}" = 1 ]; then SA_GATE_OUT=out_sa_txrange_bpf4k python release_gate.py | tail -2 || true; fi
fi
# LANE-4K end
# LANE-WEB begin: web patcher data (web/patch_data.js) for the release dir only; refuses unless the gate passes
python gen_patch.py | tail -4   # a refusal prints "WEB PATCH: REFUSED - ..." and removes web/patch_data.js
# LANE-WEB end
