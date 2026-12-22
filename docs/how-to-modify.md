# How to modify the firmware

The route from Yaesu's files to a tested change. Read [flashing and recovery](flashing-and-recovery.md) before step 7.

## 1. Unpack Yaesu's files

Put V01-08 DISPLAY and V01-12 MAIN in `firmware/` and run `python tools/prepare_stock.py`. It refuses any other version. You now have
`firmware/display_stock.bin`. For MAIN's image, from `src/display/`:

```
python -c "import pack_sa as P; open('../../firmware/main_stock.bin','wb').write(P.main_image(P.rd(P.STOCK_M)))"
```

## 2. Open them in Ghidra

| Image | Language | Base address |
|---|---|---|
| `display_stock.bin` | ARM v7, 32-bit, little-endian | `0x20100000` |
| `main_stock.bin` | Renesas RX | `0xFFF80000` |

Start from the addresses in [display.md](display.md) and [main.md](main.md) and follow the cross-references.

## 3. Find the right place

Three methods did most of the work for us:

- **Compare memory.** In the simulator, save the working memory, change one setting, save it again and compare. Repeat it back and forth
  (off, on, off, on) and keep only the bytes that follow. That is how we found the menu-open flag and the settings in `main.md`.
- **Watch a drawing routine.** Log every call to the sprite or fill routine with its position and caller. The caller's address leads to the code behind
  whatever you see on screen.
- **Follow the text or picture.** Find who refers to it, then who calls that.

## 4. Choose the smallest change that works

| Kind | Example | Risk |
|---|---|---|
| Change data | Recolour a sprite's pixels | Low |
| Change one instruction | NOP a call that draws a line | Low, if you know every caller |
| Hook a routine | Run your code first, then carry on | Medium |
| New behaviour | SWR scan | High, especially if it transmits |

## 5. Write it

### Where your code can live

**DISPLAY.** The start-up code copies a fixed `0x340000` bytes, up to `0x2043FFFF`, and the stacks start just above. There are two places:

- `0x203F0F10`–`0x2041EF74`, about 188 KB: the 181 pictures of the analogue meter's needle. You can use it **only if you also stop the firmware
  drawing that meter**, as we do.
- After the end of the file, `0x2042BC10`–`0x2043FFFF`, about 82 KB. We keep variables here.

"It is always zero" does not mean "it is free". Several areas that looked empty turned out to be SD card or scope buffers. Watch for reads and writes from
power-on before you claim any memory.

**MAIN.** Flash `0xFFFEE2B7`–`0xFFFFFF00` is unused. For variables we use `0x3F000`–`0x3F2FF`; the firmware showed no use of anything above `0x25E60`.

### Hooking an ARM routine

Replace one instruction with a branch to your code, do your work, run the instruction you replaced, and branch back to the one after it. Always check
the old instruction before overwriting it. `patch_sa.py` does this with a table:

```python
HOOKS = ((0x20135658, 0xE92D40F8, "fill_hook", 0), ...)   # address, Yaesu's instruction, our function, 1 = call / 0 = jump
```

`start.S` has the matching assembly, with one worked example per kind of hook.

### Hooking MAIN

The same idea in RX code: a four-byte `BRA.A` or `BSR.A` to free flash. See `patch_main_sa.py`. Instructions vary in length, so replace whole ones and pad
with `03`. To assemble your own you need GNU `rx-elf-as` (`asm_gnu.sh`) or Ghidra's assembler (`asm.py`).

### Rules that prevent crashes

1. **Do nothing until the firmware has booted.** This is what keeps the recovery screen reachable.
2. **Assume the stack is tiny.** The touch task has 256 bytes. Switch to a stack of your own for real work, and check with `-fstack-usage`.
3. **Know what context you are in.** In an interrupt, only copy data and leave. Do the work later, from the drawing code.
4. **Don't wait inside a hook.** Never block the link to MAIN: after three unanswered messages DISPLAY restarts the radio.
5. **No floating point in hooked code.** We build with GCC's soft-float default so the operating system's floating-point state is left alone.
6. **Keep every register** the replaced code relied on, including flags on the RX.
7. **Refuse what you don't recognise.** Check pointers before following them, and only write to EEPROM that is blank or already yours.

## 6. Build and check

`SA_QUICK=1 bash src/display/build_sa.sh` takes well under a minute. The full build then checks that:

- none of our code matches SQ9PD's or Yaesu's
- the optional transmit changes are not in the normal build
- the browser patcher makes exactly the same files

If you have your own copy of SQ9PD's mod, set `SQ9PD_DIR` to its `FT-710` folder to include that comparison. Without it, that part is skipped with a warning.

Then boot the result in the [simulator](simulator.md).

## 7. Put it on a radio

One or two changes at a time, both files ticked, with the recovery card ready. Look at the result on the radio itself: touch, brightness and the look of
real band noise can't be judged anywhere else.

## 8. Share it without sharing Yaesu's firmware

Publish your source, or a list of changed bytes, never an `.SFL`. `gen_patch.py` makes a list holding only bytes that differ from Yaesu's, and `web/` applies it to
the user's own files. Before you push, run:

```
python tools/scan_public.py
```

## A first change to try

Remove the red VFO marker line on the scope. It is drawn by two calls in the marker routine at `0x20123EC4`:

| Address | Yaesu | Change to |
|---|---|---|
| `0x201242E8` | `EB0045FA` | `E320F000` (NOP) |
| `0x201243DC` | `EB0045BD` | `E320F000` (NOP) |

File offset = address − `0x20100000`, and words are little-endian. Then pack the DISPLAY image with Yaesu's MAIN unchanged:

```
python src/display/pack_sa.py --disp my_display.bin --main stock --out my_build
```

Boot it in the simulator and compare the scope with the original.
