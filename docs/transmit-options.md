# Transmit options

Two small MAIN changes, kept separate from the normal build and **off by default**. They are documented because owners ask, and because the details matter
for safety.

> **You are responsible for what you transmit.** Being able to transmit on a frequency does not make it legal. These are for people who hold a licence or
> authorisation covering that use, such as MARS or CAP. Test into a dummy load first.

## 1. The transmit band check

`FFFB37FE` answers one question: may the radio transmit on this frequency? It reads the region word (`0x475E`/`0x475F`), chooses one of seven tables of
lower and upper limits, and scans it in one shared loop. The upper limit is exclusive: 14.350 MHz itself is refused.

| Address | Yaesu | Changed | Yaesu's instruction |
|---|---|---|---|
| `FFFB3954` | `24 0E` | `03 03` | skip if the lower limit is above the frequency |
| `FFFB395C` | `22 06` | `03 03` | skip if the frequency is at or above the upper limit |

`03` is a one-byte NOP on the RX. With both gone, the first table entry always matches.

**Not affected** (read from code): the transmit-inhibit flags (`0x465C`, `0x9AF5`, `0x20B46`, `0x20B47`), RF power, ALC, and the SWR, voltage and
current protections.

**Know this first:**

- On US-region radios, 60 metres becomes continuous, because the check for the five channels is skipped. That is not legal for US amateurs.
- The transmitter and its filters are built for HF and 6 metres. Nothing useful comes out on 70 or 144 MHz.
- We have not measured harmonics or spurious output outside the amateur bands.

Checked: in the simulator, the check then allows every frequency we tried. An earlier build with this change has also been run on a radio, with no measurements made.

## 2. The 4 kHz SSB transmit filter

The menu setting TX BPF SEL for SSB (`EX010113`) has a 50–4000 Hz choice, stored as value 6 at `0x9A36`. Yaesu offers it only when the region word is
`315B`, `50E2` or `1CB9` **and** byte `0x4760` is not zero. Two routines test this:

| Routine | Job | Changed bytes |
|---|---|---|
| `FFFCE013` | stepping through the menu | `FFFCE079`: `20 12` → `03 03`; `FFFCE087`: `14` → `03` |
| `FFFC9FD9` | showing the stored value, and resetting it if not allowed | `FFFCA020`: `20 2C` → `03 03`; `FFFCA02E`: `16` → `03` |

In the simulator, Yaesu's firmware already accepts value 6 over CAT in any region. The menu is what refuses it, and puts it back to 100–2900 Hz when the
setting is next shown.

**Not proven:** we have only tested this in the simulator, which has no real DSP. Whether the transmitted signal really is 4 kHz wide on a radio from
another region is still an open question. If you measure it, please open an issue.

A 4 kHz signal is wider than some licences and band plans allow (US 60 metres, for example), and needs more room at band edges.

## Building them

```
SA_TXRANGE=1 SA_BPF4K=1 bash src/display/build_sa.sh
```

The normal pair in `flash/out_sa` is unchanged. Each option, and the combination, gets its own folder. `release_gate.py` checks that each differs from the
normal build by exactly the bytes listed above, and that none of them has leaked into the normal build.
