# FT-710 firmware research

How the Yaesu FT-710's firmware works, how to change it safely, and the full source of one working modification: a redesigned
display with bar meters, an SWR scan, a CW decoder, automatic scope level and programmable soft keys.

Everything here applies to **DISPLAY V01-08** and **MAIN V01-12**. Addresses move between versions, so don't reuse them on another one.

![The redesigned main display](web/main-display.png)

> **Unofficial, and at your own risk.** Yaesu did not make this, does not support it and has not approved it. A bad DISPLAY image
> can stop the radio starting, and some failures may not be recoverable from the SD card.
> Read [Flashing and recovery](docs/flashing-and-recovery.md) before you put anything on a radio.

**No firmware is included.** You supply Yaesu's own update files. This repository holds our code, a list of our changed bytes, and
notes about what we found.

## I just want the modified firmware

Use the ready-made page: **<https://ft710customfirmware.pages.dev>**. It runs in your browser, checks Yaesu's original files, applies
the changes and gives you a ZIP for the SD card. The same page is in [`web/`](web/).

## I want to understand or change the firmware

| Read | For |
|---|---|
| [How to modify the firmware](docs/how-to-modify.md) | **Start here.** From Yaesu's files to a tested change, step by step |
| [Flashing and recovery](docs/flashing-and-recovery.md) | Backups, the update routine, and what can't be recovered |
| [Hardware](docs/hardware.md) | The processors and how they are connected |
| [SFL file format](docs/sfl-format.md) | Unpacking and repacking update files, with test values |
| [DISPLAY firmware](docs/display.md) | Memory, drawing routines, sprites, touch, scope, waterfall, pop-ups |
| [MAIN firmware](docs/main.md) | CAT, settings in memory, timers, transmit control, SWR |
| [MAIN–DISPLAY link](docs/link.md) | Key and touch messages, the status block, sending your own commands |
| [Status block](docs/status-block.md) | What each byte MAIN sends to the screen means, as far as we know |
| [Receive audio and CW decoding](docs/audio-and-cw.md) | Where 16 kHz audio reaches the DISPLAY, and how the decoder works |
| [Transmit options](docs/transmit-options.md) | The band check and the 4 kHz filter check. Both options are off by default |
| [Testing in a simulator](docs/simulator.md) | What the simulator can and cannot prove |
| [Dead ends and hard lessons](docs/dead-ends.md) | Things that cost us time, so they needn't cost you any |

## How sure are we?

- **Read from code**: we followed it in the disassembly of Yaesu's firmware.
- **Simulator**: we saw it happen in a simulator running the real firmware. Good evidence for logic, none for RF, touch feel or timing.
- **Radio**: it has run on real FT-710s. That means a few radios belonging to a few testers, not a wide range of them.

Anything not marked is read from code. Corrections are welcome: please open an issue with the firmware version and how you checked.

## Build it

You need Bash (Git Bash is fine on Windows), Python 3 with `numpy` and `Pillow`, and the `arm-none-eabi` GCC toolchain. We used GCC 14.3;
another version should work but will give different bytes. The full build also needs Node.js 18 or newer.

1. Put Yaesu's `FT-710_DISPLAY_V0108.SFL` and `FT-710_MAIN_V0112.SFL` in `firmware/`.
2. Check and unpack them:
   ```
   python tools/prepare_stock.py
   ```
3. Build. Set `ARMGNU` to the toolchain's `bin` folder, or leave it out if the tools are on your path.
   ```
   ARMGNU=/path/to/bin SA_QUICK=1 bash src/display/build_sa.sh
   ```

The pair appears in `flash/out_sa/FT-710/`. With GCC 14.3 it is byte-for-byte the published release:

| File | MD5 |
|---|---|
| `FT-710_DISPLAY_V0108.SFL` | `441a577877c087fac14337c4939bce1e` |
| `FT-710_MAIN_V0112.SFL` | `7a1342dd6deb836346b6ca172cba2180` |

Leave out `SA_QUICK=1` for the full build, which also runs the release checks and remakes the web page's data. Do that before you share
anything. The RX code for MAIN is stored already assembled (`src/display/main/*.hex`), so you only need an RX assembler if you change it.

## What's where

| Folder | Contents |
|---|---|
| `src/display/` | The modification. C and ARM assembly for DISPLAY, plus the build, patch, packing and checking scripts |
| `src/display/main/` | RX assembly for MAIN |
| `src/display/glyphs/` | Redraws the firmware's lettering |
| `src/gen/` | Generators for fonts and lookup tables |
| `web/` | The browser patcher and its patch list |
| `sim/` | Scripts that test the build in NO5IG's simulator |
| `tools/` | SFL packer, RX assembler wrapper, CW decoder tuning, and a check for things that must not be published |
| `docs/` | The research |

Source comments are working notes. "Lean" and "standalone" are names of our own builds, "the owner" is the person whose radio was used during
development, and labels such as `b41` or `19 Dec` mark when something changed.

## Credits and where this came from

- **SQ9PD**, whose [FT-710 mod](https://sq9pd.pl) was the inspiration. We studied what that mod does and where it connects to Yaesu's firmware,
  and used that as a guide to where to look. We then wrote our own version. An automatic check looks for SQ9PD's bytes in our code, and the
  release passes it. SQ9PD is not involved with this project or responsible for it.
- **Graham NO5IG**, for the [FT-710 simulator](https://github.com/RiskAndReward1337/ft-710-simulator). Almost all of our testing relied on it.
- **Reid N0RC**, for the [FT-710 firmware analysis](https://github.com/Reid-n0rc/FT-710_Firmware), which documents the operating system, tasks,
  link layer and boot process in far more depth than we do.
- **Nikolay Kha**, for [ft710-internals](https://github.com/Nikolay-Kha/ft710-internals). `tools/decode_sfl.py` comes from there, unchanged.
- **Koen ON9PK**, whose browser emulator of the display got our early design work going.
- The **Michroma** and **Barlow Semi Condensed** typefaces (SIL Open Font License).

## Licence

Our code and notes are under the [MIT licence](LICENSE). See [NOTICE](NOTICE.md) for the parts that are not ours. Yaesu's firmware belongs to
Yaesu and is not covered by it. Yaesu and FT-710 are Yaesu's trademarks, used here only to say which radio this is about.
