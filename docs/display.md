# DISPLAY firmware (V01-08)

ARM Cortex-A9, image base `0x20100000`, 800 × 480 screen in RGB565. It runs a µITRON operating system with a 10 ms tick; N0RC's repository documents its tasks and
kernel calls.

## Memory

| Range | Use |
|---|---|
| `0x20100000`–`0x2042BC0F` | Firmware image |
| `0x203F0F10`–`0x2041EF74` | Analogue meter needle: 181 sprites of 280 × 80 |
| `0x2043FFFF` | Last byte the start-up copy carries. Stacks follow |
| `0x20800000`–`0x2091Dxxx` | Firmware variables |
| `0x605C00A0` | Band scope line, straight from DMA |
| `0x60502000`, `0x60503450` | Audio scope frames, two buffers |

`0x60xxxxxx` and `0x20xxxxxx` are uncached and cached views of the same memory. Read DMA data through the uncached one.

### Useful variables

| Address | Meaning |
|---|---|
| `0x20800483` | Non-zero while the FUNC menu is open |
| `0x20800408` | Operating system tick counter |
| `0x208085B8` | Which main-layer buffer is being drawn (1 or 2) |
| `0x208085BC` | Which pop-up buffer is being drawn (3 or 4) |
| `0x2080188C` | FUNC menu key positions: 35 entries of x, y, width, height, id. Touch uses the same table, so moving an entry moves the key's touch area too |
| `0x208F0B2A` | A copy of the [status block](status-block.md), starting at its frame type byte |

## Screen layers

`0x201326FC(n)` returns a layer's memory:

| n | Address | Holds |
|---|---|---|
| 0 | `0x600BB800` | Top graphics layer: ATT row, soft keys |
| 1, 2 | `0x605048A0`, `0x60177000` | Main screen, two buffers |
| 3, 4 | `0x60000000`, `0x60232800` | Pop-ups, two buffers. Colour 0 is see-through |

Both pairs swap every frame in `0x20133A8C`. Draw to the buffer the firmware is using, on every frame, or your work will flicker.

## Drawing routines

Arguments are in `r0`–`r3`, with the rest on the stack after the semicolon. Note that **y comes before x**.

| Address | Routine |
|---|---|
| `0x20135658` | `fill(layer, colour, y, x; w, h)` |
| `0x20135AD8` | `vline(layer, y, x, h; w, colour)`, calls `fill` |
| `0x2013573C` | `frame(layer, colour, y, x; w, h, thickness)` |
| `0x201355BC` | `clear(layer, y, x, w; h)` |
| `0x20135534` | `blit(layer, y, x, source; w, h)` |
| `0x201358D0` | `sprite(layer, y, x, header)` |
| `0x201359BC` | `sprite2(layer, y, x, header)`, for large sprites |
| `0x20135DD4` | Text, one glyph sprite per character. Character map at `0x2080173C` |

## Sprites

```
header:  u16 width, u16 height, u32 run_count, u32 *runs, u32 *pixels
runs:    { u16 start, u16 count }    start = y * width + x
pixels:  RGB565, one per pixel covered by a run, in order
```

Pixels not covered by a run are transparent. Large sprites use `u32` pairs for runs. A sprite can be recoloured in place by rewriting its pixels; to redraw it
with a different shape, write new runs and pixels and point its header at them. `src/display/glyphs/` does this for more than 1,400 letters and words.

Before recolouring, check that nothing else points at the same pixels.

## Touch

The panel is read **once per press**, when the finger lands. Holding a finger down gives no movement events at all; the firmware just polls the pen line (port P1.3 at
`0xFCFE3204`, bit 3, low while touched).

| Address | Job |
|---|---|
| `0x20103464` | Touch task. **256-byte stack** |
| `0x20102138` | Turns pen state into an event |
| `0x201214B0` | Handles events, once per screen frame |
| `0x20120DE0` | Looks up which key is at a position |
| `0x20120E9C` | Sends the key to MAIN |

Events: 1 release, 2 press, 3 held, 4 lifted and touched again within one frame, 5 quick tap, 6 release followed by another tap.

**The trap:** the lookup runs for events 2, 4, 5 and 6, so a finger that loses contact for a moment causes a second lookup. If your code acts inside the lookup, one press acts twice.
Act only when the call came from a press (return address `0x20121594`) or a quick tap (`0x201216B0`), and ignore anything within about 120 ms of the last touch. Do the same
for long presses: time them from the pen line, not from the events.

## Soft keys and the FUNC menu

- The bottom row is drawn on layer 0, with its background at y 420 and 104 × 22 word sprites at y 439.
- Pressing a soft key only sends a [key code](link.md) to MAIN. A replacement row can send the same codes.
- FUNC menu keys use sprite `0x2016D710`, in rows at y 116, 194, 262, 340 and 418.

## Scope

- Band scope lines arrive by DMA and are handled by the interrupt routine at `0x201330D4`.
- The 2D scope is painted by `0x2015DB80`, the VFO marker by `0x20123EC4`.
- `0x2013437C(source, buffer)` turns received levels into heights.
- 3DSS has separate painters around `0x2015B9CC`–`0x2015BD74`.

### Waterfall

Each row is 800 pixels of RGB565, `0x640` bytes. Yaesu's waterfall is `0x33F40` bytes, or 133 rows. The row painter has two places where the colour is chosen:

| Address | Yaesu | Covers |
|---|---|---|
| `0x20157E88` | `beq 0x20157EBC` | The whole row |
| `0x20157F1C` | `ble 0x20157F50` | The part inside the receive filter, which has its own colours |

Hook both. Levels run from 0 to 255 after the LEVEL setting has been added and clamped (`0x201341CC`).

## Pop-ups

`0x2012C1B4` chooses a pop-up's painter from the type byte at `[object + 0x98]`. Type 11 is the FUNC > COLOR panel at `0x2012B708`.

Most pop-up backgrounds are plain fills with the grey value `0x4A69` or `0x3186` written straight into the code, in 40 or more places. It is easier to hook `fill` and swap the
colour than to patch each one. The COLOR panel is the exception: its grey comes from sprite `0x2016E610`, a single column repeated 662 times.

## Per-frame work

The main meter is drawn by the call at `0x20134C30`, once per frame, which makes it a handy clock for your own drawing. We replace that sprite call and do all our drawing there.
It stops on screens that have no meter, so don't use it to measure time.
