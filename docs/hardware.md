# Hardware

The FT-710 has several processors, each with its own firmware file.

| Unit | Device | Firmware file | What it does | Can you change it? |
|---|---|---|---|---|
| MAIN | Renesas RX651 | `FT-710_MAIN_*.SFL` | Runs the radio: CAT, settings, transmit control, meters | **Yes** |
| DISPLAY | Renesas RZ/A1H, ARM Cortex-A9 | `FT-710_DISPLAY_*.SFL` | Screen, touch, front-panel keys, scope drawing, SD card | **Yes** |
| DSP | NXP i.MX RT685: Cortex-M33 plus a HiFi4 audio core | `FT-710_IFDSP_*.bin` / `.SFL` | Demodulation, filters, noise reduction | Not attempted |
| SDR | Xilinx Artix-7 FPGA | `FT-710_SDR_*.bin` / `.SFL` | Receiver front end, band scope data | Not realistic, see [dead ends](dead-ends.md) |

The DSP and SDR rows come mainly from NO5IG's simulator documentation; we only worked on MAIN and DISPLAY.

## What travels where

| From | To | Carries |
|---|---|---|
| DISPLAY | MAIN | Key presses, touches, knobs and dial, as short serial frames |
| MAIN | DISPLAY | A status block with frequency, mode, meters and flags, plus menu text |
| SDR (RSPI2, `0xE800D804`) | DISPLAY | Band scope lines, 1700 bytes a frame |
| DSP (RSPI4, `0xE800E804`) | DISPLAY | Audio scope frames, 4600 bytes, including 16 kHz receive audio |

Two things follow from this:

- **The scope's speed is set by the data arriving, not by the drawing code.** DISPLAY draws each frame as it comes, and we found no divider to remove.
- **DISPLAY decides how things look; MAIN decides what the radio does.** A feature with both, such as a key showing its current value, normally
  needs changes on both sides.

## Address maps

| | DISPLAY | MAIN |
|---|---|---|
| Processor, for your disassembler | ARM v7, little-endian, 32-bit (ARM) code | Renesas RX, little-endian |
| Image base | `0x20100000` | `0xFFF80000` (512 KB) |
| Working memory | on-chip, `0x20000000`–`0x209FFFFF`; `0x60xxxxxx` is the same memory uncached | from `0x00000000` |

In Ghidra, load DISPLAY as `ARM:LE:32:v7` at `0x20100000`.
