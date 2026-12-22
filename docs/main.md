# MAIN firmware (V01-12)

Renesas RX651, 512 KB image at `0xFFF80000`. These notes cover what we needed, not the whole program.

## Settings in memory

Found by changing each setting over CAT in the simulator and comparing memory.

| Address | Setting |
|---|---|
| `0x20F54` / `0x20F58` | VFO-A / VFO-B frequency, Hz, 32-bit |
| `0x20F50` | Transmit frequency. Differs from VFO-A in split |
| `0x9D09`, low four bits | VFO-A mode (`0x9D63` for VFO-B): 0 LSB, 1 USB, 2 CW-L, 3 CW-U, 4 AM, 5 AM-N, 6 FM, 7 FM-N, 8 DATA-L, 9 DATA-U, 12 RTTY-L, 13 RTTY-U |
| `0x9BF8` / `0x9BF9` / `0x9BFA` / `0x9BFB` | RF power: HF / 6 m / 4 m / AM |
| `0x9BEC` | MIC GAIN |
| `0x9BF0` | MIC EQ on or off |
| `0x9BF1`, `0x1204E` | PROC LEVEL, PROC on or off |
| `0x9BF2` | AMC LEVEL |
| `0x9C35` | Scope mode: 0 CENTER, 1 CURSOR, 2 FIX |
| `0x9A36` | SSB transmit filter choice |
| `0x9AC3` | Transmit time-out in minutes, 0 = off |
| `0x475E`–`0x475F` | Region |

Scope LEVEL is kept **per band and per VFO**. Call `FFF9C6AB` to get the address of the one in use; the value is 60 + 2 × dB. Reading a fixed address shows the wrong value on other bands.

## CAT

- Command names: 104 two-letter codes at `FFF805EC`. The jump table is at `FFF8F014`, relative to `FFFA3B8A`.
- Handlers: FA `FFFA99BD`, TX `FFFAF7B8`, PC `FFFAD241`, MD `FFFAB7D1`.

**Running a CAT command from your own code.** Add it to the queue, with interrupts off:

```
w    = byte at 0x11FEC
slot = 0x1E14C + w * 0x6A
slot[0] = 3               (port; replies do not go to the USB port)
slot[2] = length          (16-bit)
slot[4] = "FA014074000;"
0x11FEC = (w + 1) % 60
```

There is no check for a full queue, so pace yourself.

## Time

- `0x20AEC` counts at 10 kHz and wraps at 10,000, which is once a second.
- `FFFB237A(id, ms)` starts a software timer and `FFFB23F3(id)` tests it. Timer `0x36` appears unused, though a computed id could still reach it.
- The status block is built roughly 900–1,700 times a second in the simulator, and the rate varies. It is a good place to run your code, but not a clock.

## EEPROM

Read with `FFFB14A4(address, destination, length)` and write with `FFFB14ED(address, source, length)`. The firmware uses `0x0000`–`0x5836` (simulator). We keep key settings at `0x7F00` and auto level at
`0x7F20`, each with a marker and a checksum, and write only if that spot is blank or already ours.

## Transmit

Read this before writing anything that keys the transmitter.

| Address | Meaning |
|---|---|
| `0x20B24`–`0x20B2E` | Transmit requests, one byte per source. `0x20B28` is CAT, `0x20B25` the mic PTT |
| `0x1204D` | Which source is active. 5 is CAT |
| `0x20B6B` | Transmit active |
| `0x20B18` | Transmit sequence step. 8 is idle |
| `0x8C022` bit 4 | The actual transmit line |
| `FFFB37FE` | [Band check](transmit-options.md) |

Points that will catch you out:

- **`0x20B6B` = 0 does not mean the transmitter is off.** Check that the transmit line is low *and* the sequence is at 8.
- **Clearing the CAT request may not stop transmission.** If the mic PTT is also held, it takes over at once.
- **MAIN accepts a frequency change while transmitting.** Always confirm the transmitter is off before you retune.
- **A refused transmit request stays pending** until you cancel it, so it can take effect later when the frequency changes.
- **The time-out timer is off by default** (in the simulator). Nothing will end a carrier your code forgets about.
- CAT transmit gives a carrier in AM and FM, but not in CW (simulator).

## SWR

`FFFB7545` runs every 5 ms, only while transmitting. It reads reflected (`0x20B04`) and forward (`0x20B06`) and computes `SWR = (1 + r) / (1 − r)`, where r is reflected ÷ forward.

| Address | Value |
|---|---|
| `0x20FC4` | SWR as a float |
| `0x12047` | Meter position |
| `0x12046` | Meter position averaged over 16 readings, about 80 ms to settle |
| `0x20B6D` | High-SWR flag, after about 50 ms at 5:1 or worse |

All of them keep their last value after transmission ends.

## How our SWR scan works

`swr_sa.src` is a small state machine called each time the status block is built. It saves the current settings, selects AM at 5 or 10 W, then for each frequency: tunes, keys, waits, averages forward and reflected
readings, unkeys and confirms the transmitter is off. Then it restores everything.

It refuses to start outside its own list of amateur bands, in split, while already transmitting or while the tuner is tuning, and it stops on any key, touch, PTT or dial movement. Even so, treat it as a transmitter: use a
dummy load or a suitable antenna, set the internal tuner to THRU, listen first, and switch any linear amplifier out of line, because the scan keys many times.

## Scope window that follows the dial

In FIX mode, `FFFB4EBE(2)` reads the window's start frequency and `FFFB4E18(2, hz)` sets it. `roll_sa.s` calls these from the main loop (hook at `FFF94BC3`) to keep the VFO in view. Doing the same from DISPLAY with a CAT
command made the picture jump.

## Meter bytes

The [status block](status-block.md) has spare bytes at 96–99. Our first MAIN change, 60 bytes long at `FFFF1000`, copies ALC, COMP, SWR and power there so all the meters can be shown at once.
