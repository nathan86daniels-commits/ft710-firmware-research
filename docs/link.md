# The MAIN–DISPLAY link

## DISPLAY to MAIN

Short frames, ending in a checksum that is the sum of the earlier bytes.

| Frame | Meaning |
|---|---|
| `E0 01 hh ll 00 sum` | Key `hhll` pressed |
| `E0 00 hh ll 00 sum` | Key released |
| `E0 41 xh xl 00 sum` | Scope touched at x |
| `E0 40 00 00 00 sum` | Scope released |
| `E1 …` | Dial and knobs |

One frame is sent at a time, and DISPLAY waits for MAIN's `06` acknowledgement. After about 10 ms without one it sends the frame again; **after three failures it restarts the
radio.** If your MAIN code takes over a frame, set `0x1B3CC` to 1 as Yaesu's handler does, or the acknowledgement is never sent.

`0x201150F8(buffer, length)` sends a frame from DISPLAY. Call it from a task, never from an interrupt or the idle loop.

### Key codes

| Code | Key | Code | Key | Code | Key |
|---|---|---|---|---|---|
| `0300` | POWER | `0307` | ZIN | `030E` | QMB |
| `0301` | TUNE | `0308` | M▸V | `030F` | FUNC |
| `0302` | MOX | `0309` | V/M | `0310` | STEP/MCH |
| `0303` | NB | `030A` | A/B | `0311` | FINE/FAST |
| `0304` | DNR | `030B` | BAND | `0312` | DSP |
| `0305` | SPLIT | `030C` | MODE | `0340` | Mic PTT |
| `0306` | CLAR | `030D` | NAR | | |

Front-panel codes are from N0RC's work; we confirmed the ones we use.

| Code | Soft key | Code | FUNC menu item |
|---|---|---|---|
| `0000` | CENTER / CURSOR / FIX | `00D0` | LEVEL |
| `0003` | 3DSS | `00D7` | MIC GAIN |
| `0004` | MULTI | `00D8` | MIC EQ |
| `0005` | EXPAND | `00D9` | PROC LEVEL |
| `0006` | SPAN | `00DA` | AMC LEVEL |
| `0007` | SPEED | `00DE` | RF POWER |

Sending a FUNC menu code selects that item for the FUNC knob without opening the menu.

## MAIN to DISPLAY

MAIN sends a [status block](status-block.md) when something in it changes, plus text for menus.

## Adding your own messages

Both ends are yours, so you can use codes the firmware doesn't. Ours work as follows.

**DISPLAY to MAIN: any CAT command.** The text is sent three characters at a time:

| Frame | Meaning |
|---|---|
| `E0 70 c c c` | Start |
| `E0 7n c c c` | More, n = 1 to 14 in turn. A repeated n is a resend and is ignored |
| `E0 7F len 00 00` | Finish. Only accepted if the length matches |

MAIN's frame handler is called at `FFF953AA`. Our hook there collects the text and puts it in MAIN's own CAT queue, so every existing CAT command becomes available to the screen.

**Confirming it arrived.** An idle link does not prove delivery. MAIN counts each command it accepts and sends the low two bits of that count in every status block; DISPLAY sends again if they
don't change. Only send commands that are safe to repeat.

**MAIN to DISPLAY: a mailbox.** Two spare bytes of the status block carry an index and a value. MAIN steps through a list of settings and publishes each one **only when it changes**. An earlier version changed
those bytes constantly, which made MAIN send 10–30 blocks a second and overloaded the link.

Code: `cmd_sa.s` and `mailbox_sa.s` in `src/display/main/`, and `panel.c` on the DISPLAY side.
