# Flashing and recovery

## The risk, plainly

The recovery screen is **part of the DISPLAY firmware itself**. If your DISPLAY image crashes very early, before it reads the front-panel keys,
that screen never appears. We know of no way back from that without opening the radio and using a debug connection.

From N0RC's analysis of the boot process, and our own reading:

- The start-up loader checks a "valid" flag, not the contents of the image. A broken image with a good flag still gets started.
- An update writes the other of two storage banks and then clears the old flag. The radio does not fall back to the old image by itself.
- The recovery keys are read by the DISPLAY's first task (`0x201170C8`). A crash after that point is recoverable; a crash before it is not.

So: **do nothing at start-up.** Our code does no real work until the firmware has finished booting, and yours should do the same.

## Before you flash

1. Run **MENU SAVE** and **MEM LIST SAVE** and copy those files to a computer.
2. Keep Yaesu's original files for MAIN and DISPLAY.
3. Prepare a second SD card, formatted FAT32, with Yaesu's originals in a folder called `FT-710`. That is your recovery card.
4. Boot your exact files in the [simulator](simulator.md), including one run where the simulated radio installs them through its own update menu.
5. Check that the files on the card match the ones you tested. An old build left on the card has caught us out.

## Flashing

1. Copy the `FT-710` folder to the top level of the SD card.
2. On the radio: **FUNC → EXTENSION SETTING → SD CARD → FIRMWARE UPDATE**.
3. Tick **both MAIN and DISPLAY**. Leave DSP and SDR alone. A mismatched pair can give a black screen.
4. Leave the power on and the card in until it finishes. If the radio turns itself off, switch it back on.

Yaesu's update instructions may ask for a reset using a key combination. **We avoid DSP RESET + FINE/FAST + POWER**, because after it was used once
the stored region setting had changed. This is a single observation. Check your radio's own instructions and note your settings first.

## Going back

Do the same with Yaesu's original files, again with both ticked.

If the radio no longer reaches its menu:

1. Put the recovery card in.
2. Hold **DNR + A/B + QMB** and press **POWER**. Keep holding until the update screen appears.
3. Update DISPLAY, and MAIN too if it is offered. If only DISPLAY is ticked, restore it first, then update MAIN from the normal menu.

This route is known from another owner's report of recovering a radio after a failed modification, and it matches the code. It is not in Yaesu's manual.

## Testing on a radio

- Make one or two changes at a time and keep the last good build on hand.
- Disconnect any CAT software first. We spent several builds chasing a "touch bug" that was a program on the PC changing the setting back.
- Anything that transmits goes into a dummy load first, at the lowest power.
