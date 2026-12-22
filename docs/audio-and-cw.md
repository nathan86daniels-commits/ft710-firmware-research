# Receive audio and CW decoding

## Where the audio is

DISPLAY receives 16 kHz receive audio from the DSP all the time, inside its audio-scope frames. Nothing has to be switched on. That makes audio features possible without touching the DSP firmware.

Each frame is 4,600 bytes and arrives in one of two buffers, `0x60502000` or `0x60503450`:

| Bytes | Contents |
|---|---|
| 0–199 | Audio spectrum: 200 steps of 20 Hz |
| 200–599 | Oscilloscope trace: 400 points, 128 is the centre |
| 600–601 | Number of samples, 16-bit |
| 602–603 | Status: the DSP's playback buffer level |
| 604 onwards | That many signed 16-bit mono samples, at most 1,998 |

The rate comes from Yaesu's own SD card recorder, which writes the same samples to a WAV file marked 16 kHz.

## Tapping it

The end-of-frame interrupt is `0x201331DC`. At `0x20133284` it calls a tiny routine with `r0` pointing at byte 600. We replace that call (`EBFFFFCF`), copy the samples and then make the original call.

- **Copy inside the interrupt.** The buffer is reused for the next frame, so a saved pointer is not safe.
- **Do nothing else there.** The next transfer has not been set up yet at that point. Decode later, from the drawing code.
- **Use the sample count as your clock.** It varies, and it can be zero.
- **Leave `0x208000B0`–`0x208000B2` alone.** They control recording and playback, and playback sends audio towards the transmitter.

## The CW decoder

Source: `src/display/cw_sa.c`. The decoder on its own, with the settings it was tuned to, is in `tools/cwlab/`.

1. Reduce 16 kHz to 4 kHz.
2. Find the tone with 33 filters from 300 to 1100 Hz. Audio waits half a second, so the pitch is known before the first letter is read.
3. Shift the tone to zero and measure its strength every millisecond.
4. Run twelve decoders side by side, from 8 to 50 WPM, each with a filter to suit its speed.
5. Each one finds the most likely run of dots, dashes and gaps **over a whole stretch**, rather than deciding mark by mark.
6. Show the text from the one that fits best, about a second after it was sent.

Our first version used a threshold and timed each mark. It was good on clean signals and poor on difficult ones. The change that helped most was step 5.

### Results

Characters wrong, on 118 labelled clips at 700 Hz that were kept out of tuning. Signals at least 10 dB above noise, by condition:

| | Clean | Interference | Fading | Static |
|---|---|---|---|---|
| First version | 4% | 32% | 24% | 57% |
| Current version | 1% | 4% | 13% | 7% |

Over all clips from 0 dB up, the current version gets 25% of characters wrong, against 52% for the first. Weak signals are still hard, and the first letter of a transmission is the most likely to be wrong.

A lesson from testing: our first test clips had a 1050 Hz tone, right at the edge of the filters, which made every result look worse than it was. Check your test signals before you tune anything.
