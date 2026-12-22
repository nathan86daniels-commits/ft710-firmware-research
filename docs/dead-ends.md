# Dead ends and hard lessons

## Not worth chasing

- **Changing the FPGA.** It holds the receiver front end, but the file is a compiled Xilinx bitstream. There is no practical way back to an editable design.
- **Better noise reduction from MAIN.** MAIN only sends the DSP an on/off value and a strength: 8 × level + 24, written to DSP register 4023. The noise reduction itself runs on the DSP's audio core, so improving it means rewriting that firmware.
- **A faster scope from DISPLAY.** Lines arrive from the FPGA and are drawn as they come. There is no limiter to remove.
- **A sharper scope.** A line has about 850 points for an 800-pixel screen. There is almost nothing left to gain.

What you *can* improve from DISPLAY: averaging, automatic level, colours, how much waterfall history is kept, and how lines are drawn.

## What went wrong, and why

**We blamed touch for a program on the PC.** The scope kept jumping back to FIX. It was CAT software putting its own setting back about 25 ms after each tap. Disconnect everything before you debug.

**We patched symptoms without a cause.** Three touch fixes in a row made things worse, because each was "proven" in a simulator with a perfect panel. Reading Yaesu's code from the interrupt upwards found the real cause: see [touch](display.md#touch).

**A spare byte wasn't spare.** Byte 95 of the status block stayed 0 in our first tests, so we used it. It carries the NB, DNR and LOCK indicators, and on the radio those started flashing. Check who *reads* a byte, in many different states, before you use it.

**Memory that stayed zero wasn't free.** It was the SD card buffer. It would only have failed when someone used the card.

**A 256-byte stack.** Our code ran inside the touch task and overflowed it. The crash came later, somewhere else entirely.

**Status messages overloaded the link.** Two bytes that changed on every pass made MAIN send its whole status block 10–30 times a second. Publish on change only.

**One command was split over ten frames, and frames get lost.** Without a confirmation the radio sometimes ignored a key. See [the confirmation scheme](link.md#adding-your-own-messages).

**A stop button that didn't stop.** An early SWR scan could be left on the scan frequency in AM after STOP. The test that mattered was not "does it scan" but "does it stop, and put everything back, from every step".

**An old assembled file.** RX code is assembled by hand here, and once the source had changed but the `.hex` had not. If you edit a `.s` file, assemble it again.

**A whole evening in one build.** Seventeen changes at once meant nobody could tell which one broke. One or two changes per flash was faster.

## Still unknown

- Whether the 4 kHz transmit filter really passes 4 kHz on radios from every region
- Spurious output outside the amateur bands with the band check removed
- Behaviour on other firmware versions, and on more than the few testers' radios it has run on
- How far the waterfall history can grow before it meets memory that is in use
