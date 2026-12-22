# Testing in a simulator

We tested in [Graham NO5IG's FT-710 simulator](https://github.com/RiskAndReward1337/ft-710-simulator). It runs the real MAIN and DISPLAY firmware on emulated processors, so a modified pair boots much as it would in the radio. It needs Linux
(WSL works on Windows) and Nix. Follow its own instructions to install it.

It is slow, at roughly a fifth of real speed by its author's account, so short focused tests pay off.

## What it can and can't show

| Good evidence | No evidence |
|---|---|
| It boots, and doesn't restart | How touch behaves: the simulated panel is perfect |
| Screen layout, colours and menus | How the scope looks with real band noise |
| The right key codes and CAT commands are sent | Real transmit power, SWR or spurious output |
| Memory and EEPROM contents | Real timing between the processors |
| The radio's own updater accepts your files | Anything done by the DSP or FPGA |

Several touch builds in a row passed every simulator test and failed on the radio. Treat a pass there as permission to try the radio, not as proof.

## Tests worth running before any flash

1. Start from power-on, several times, and let it run for a minute.
2. Open and close every menu you touched, more than once.
3. Transmit and return to receive.
4. Install your files through the simulated radio's own update menu, starting from Yaesu's firmware.
5. Start it holding DNR + A/B + QMB and check the recovery screen appears.

## Our scripts

The scripts in `sim/` are the ones behind the findings here. They are working tools rather than a polished test suite, and they assume:

- WSL with a distribution called `Ubuntu`, and the simulator in `/root/ft-710-simulator`
- `FT710_REPO` set to this repository's path as WSL sees it

```
FT710_REPO=/path/in/wsl/to/this/repo bash sim/runsa.sh touchfix.py tfix
```

| Script | Checks |
|---|---|
| `touchfix.py` | One action per press, even when contact is lost for a moment |
| `dmodechk.py` | The scope mode moves one step per tap |
| `skpages.py`, `skval.py`, `setupA.py`, `setupB.py` | Soft-key pages, values, setup, and saving over a power cycle |
| `cw2.py` | CW decoding from made-up audio |
| `lvlcw.py`, `glide.py`, `miceq.py` | Auto level, the scope following the dial, the MIC EQ key |
| `bpf4k.py` | The 4 kHz filter option |
| `geolog_tpl.py` | Logs every drawing call. Good for finding out who draws what |

These were run on our own setup before the files were rearranged for this repository. The firmware build has been re-tested from here; these scripts have not.

**Use a fresh process for a different MAIN.** The simulated RX processor keeps some state for the whole process. Loading a different MAIN into one that had already booted another made MAIN stop answering keys, which looked exactly like a firmware fault.
