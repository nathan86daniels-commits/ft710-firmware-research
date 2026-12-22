# Status block

MAIN describes the radio's state to DISPLAY in a block of 151 bytes, sent as frame type `0x20`. DISPLAY keeps several copies; one starts at `0x208F0B2A`. That copy, and MAIN's buffer at `0x16A0`, begin with
the frame type, so **byte n below is at `0x208F0B2A + n + 1` and at MAIN `0x16A0 + n + 1`**.

## What we know

| Byte | Meaning |
|---|---|
| 2 (`0x02`) | Flags. 0x80 is VFO-B active |
| 4 (`0x04`) | Flags. 0x01 is split |
| 7 (`0x07`) | Flags. 0x20 is transmit |
| 16 (`0x10`) | Scope span index |
| 28–29 (`0x1C`) | Receive filter width in Hz, high byte first |
| 30–31 (`0x1E`) | IF shift in Hz, signed, high byte first |
| 44 (`0x2C`) | VFO-A mode, in the order given in [main.md](main.md#settings-in-memory) |
| 48 (`0x30`) onwards | VFO-A frequency, two decimal digits a byte |
| 69 (`0x45`) | VFO-B mode |
| 73 (`0x49`) onwards | VFO-B frequency |
| 94 | S-meter, or the selected meter in transmit |
| 95 | Indicators: `0x04` LOCK, `0x08` NB, `0x10` DNR |
| 96–101 | Spare as far as we can tell. We use them: ALC, COMP, SWR, power, mailbox value, mailbox index |

## Every byte we watched

Values seen across about 70 states (keys, 15 modes, 11 bands, transmit, settings changed over CAT) in the simulator, and up to two places in DISPLAY that read the byte.

Two cautions. These runs used SQ9PD's modified pair, because that was our base at the time; bytes 86–112 were checked again on Yaesu's own pair and matched. And a blank meaning is a gap in our knowledge: "always 0" only covers the states we tried.

| Byte | Values seen (hex) | Read at | Meaning |
|---|---|---|---|
| 0 | 00 | `0x2012CABC`, `0x2012CAC0` |  |
| 1 | 00 | `0x2012CACC`, `0x2012CAD0` |  |
| 2 | 00 10 20 40 90 | `0x20129FD0`, `0x20129FE4` | Flags. 0x80 is VFO-B active |
| 3 | 00 | `0x2012EB10` |  |
| 4 | 00 01 | `0x20123418`, `0x20123F04` | Flags. 0x01 is split |
| 5 | 00 c0 | `0x2012D560`, `0x2012E478` |  |
| 6 | 00 80 | `0x2012EFCC`, `0x2013166C` |  |
| 7 | 00 01 02 04 08 28 48 81 | `0x2012F58C` | Flags. 0x20 is transmit |
| 8 | 00 88 e8 | `0x2012351C`, `0x20123E2C` |  |
| 9 | 00 80 81 | `0x20123420`, `0x201234E0` |  |
| 10 | 00 | `0x20134D48`, `0x20134D50` |  |
| 11 | 00 04 05 08 24 | `0x2012228C`, `0x2012D9C0` |  |
| 12 | 00 01 02 03 04 11 21 81 | `0x201231CC`, `0x201231DC` |  |
| 13 | 00 02 10 14 40 | `0x20122148`, `0x20122214` |  |
| 14 | 00 | `0x20121F90`, `0x201221B4` |  |
| 15 | 00 40 | `0x2012E454`, `0x2012E4F0` |  |
| 16 | 00 05 06 07 08 09 | `0x201240D8`, `0x2012CC68` | Scope span index |
| 17 | 00 24 | `0x20124554`, `0x2012C6CC` |  |
| 18 | 00 01 0b 0c 23 3e | `0x2012327C`, `0x201232C4` |  |
| 19 | 00 28 80 b8 f4 | `0x20123280`, `0x201232C8` |  |
| 20 | 00 | `0x2012E338` |  |
| 21 | 00 38 | `0x2012E338` |  |
| 22 | 00 | `0x2012E338` |  |
| 23 | 00 | `0x2012E338` |  |
| 24 | 00 80 | `0x20122BE4`, `0x20123120` |  |
| 25 | 00 96 | `0x20123124`, `0x2015E41C` |  |
| 26 | 00 | `0x20135470`, `0x2015E43C` |  |
| 27 | 00 96 | `0x20135474`, `0x2015E440` |  |
| 28 | 00 01 05 07 0b 0c 17 23 3e | `0x20123098`, `0x2015E484` | Receive filter width, high byte (Hz) |
| 29 | 00 28 70 80 9e b8 dc f4 | `0x201230B0`, `0x2015E488` | Receive filter width, low byte |
| 30 | 00 | `0x20135470`, `0x2015E4A4` | IF shift, high byte (signed, Hz) |
| 31 | 00 | `0x20135474`, `0x2015E4A8` | IF shift, low byte |
| 32 | 00 | `0x20123164`, `0x2015E4C4` |  |
| 33 | 00 46 | `0x20122810`, `0x20123094` |  |
| 34 | 00 40 41 50 c1 d1 | `0x201230A4`, `0x201231AC` |  |
| 35 | 00 | `0x2012C4BC`, `0x2015E4E8` |  |
| 36 | 00 | `0x2015E504` |  |
| 37 | 00 84 | `0x2015E518` |  |
| 38 | 00 05 | `0x2015E52C` |  |
| 39 | 00 07 | `0x2015E540` |  |
| 40 | 00 09 | `0x2015E554` |  |
| 41 | 00 0a | `0x2015E568` |  |
| 42 | 00 ff | `0x2015E57C` |  |
| 43 | 00 | `0x2012C5B8`, `0x2012C5C0` |  |
| 44 | 00 01 02 03 04 05 06 07 08 09 0a 0b ... | `0x201230DC`, `0x2012E1C8` | VFO-A mode |
| 45 | 00 01 02 09 | `0x2012E1D0`, `0x2012E1E4` | VFO-A flags |
| 46 | 00 | `0x2012E1D4`, `0x2012E1EC` |  |
| 47 | 00 f4 | `0x2012A6D4`, `0x2012A6E8` |  |
| 48 | 00 | `0x201636CC` | VFO-A frequency, BCD |
| 49 | 00 01 03 06 07 10 14 18 21 24 28 50 | `0x201636D4` | VFO-A frequency, BCD |
| 50 | 00 10 12 20 50 70 90 94 99 | `0x201636DC` | VFO-A frequency, BCD |
| 51 | 00 07 86 93 | `0x201636E4` | VFO-A frequency, BCD |
| 52 | 00 | `0x201636EC` | VFO-A frequency, BCD |
| 53 | 00 20 |  |  |
| 54 | 00 20 |  |  |
| 55 | 00 20 |  |  |
| 56 | 00 20 |  |  |
| 57 | 00 20 |  |  |
| 58 | 00 20 |  |  |
| 59 | 00 20 |  |  |
| 60 | 00 20 |  |  |
| 61 | 00 20 |  |  |
| 62 | 00 20 |  |  |
| 63 | 00 20 |  |  |
| 64 | 00 20 |  |  |
| 65 | 00 01 02 | `0x20129D18`, `0x20129D1C` |  |
| 66 | 00 | `0x20135470`, `0x2015E630` |  |
| 67 | 00 | `0x20135474`, `0x2015E634` |  |
| 68 | 00 |  | Always 0, no reader found |
| 69 | 00 | `0x20129F9C`, `0x20129FA4` | VFO-B mode |
| 70 | 00 01 0a | `0x2012A014`, `0x2012A018` | VFO-B flags |
| 71 | 00 | `0x2012A020`, `0x2012A028` |  |
| 72 | 00 f5 f7 f9 | `0x20129D38`, `0x20129D48` |  |
| 73 | 00 | `0x201636CC` | VFO-B frequency, BCD |
| 74 | 00 07 | `0x201636D4` | VFO-B frequency, BCD |
| 75 | 00 | `0x201636DC` | VFO-B frequency, BCD |
| 76 | 00 | `0x201636E4` | VFO-B frequency, BCD |
| 77 | 00 | `0x201636EC` | VFO-B frequency, BCD |
| 78 | 00 20 |  |  |
| 79 | 00 20 |  |  |
| 80 | 00 20 |  |  |
| 81 | 00 20 |  |  |
| 82 | 00 20 |  |  |
| 83 | 00 20 |  |  |
| 84 | 00 20 |  |  |
| 85 | 00 20 |  |  |
| 86 | 00 20 |  |  |
| 87 | 00 20 |  |  |
| 88 | 00 20 |  |  |
| 89 | 00 20 |  |  |
| 90 | 00 02 |  |  |
| 91 | 00 |  | Always 0, no reader found |
| 92 | 00 |  | Always 0, no reader found |
| 93 | 00 |  | Always 0, no reader found |
| 94 | 00 05 21 73 | `0x20134B8C` | S-meter / main needle |
| 95 | 00 01 04 08 10 | `0x20122008`, `0x20122068` | Indicators: 0x04 LOCK, 0x08 NB, 0x10 DNR |
| 96 | 00 |  | Spare. We use it for ALC |
| 97 | 00 |  | Spare. We use it for COMP |
| 98 | 00 |  | Spare. We use it for SWR |
| 99 | 00 |  | Spare. We use it for power |
| 100 | 00 |  | Spare. Our mailbox value |
| 101 | 00 |  | Spare. Our mailbox index |
| 102 | 00 | `0x20130CF4`, `0x20130CF8` |  |
| 103 | 00 80 | `0x201227FC`, `0x20122E98` |  |
| 104 | 00 | `0x20122808`, `0x20122FD0` |  |
| 105 | 00 14 | `0x20130E14`, `0x20130E18` |  |
| 106 | 00 | `0x20130E24`, `0x20130E28` |  |
| 107 | 00 | `0x20130E78`, `0x20130E7C` |  |
| 108 | 00 | `0x20130EC8`, `0x20130ECC` |  |
| 109 | 00 | `0x20130F64`, `0x20130F68` |  |
| 110 | 00 | `0x20130F98`, `0x20130F9C` |  |
| 111 | 00 | `0x2013165C` |  |
| 112 | 00 3a | `0x2012CB00`, `0x2012CB04` |  |
| 113 | 00 |  |  |
| 114 | 00 05 | `0x20135470` |  |
| 115 | 00 dc | `0x20135474` |  |
| 116 | 00 01 02 | `0x20135498` |  |
| 117 | 00 14 1c 38 43 6a 6c 7c 9a b2 d8 fd | `0x2013549C` |  |
| 118 | 00 2f 56 59 6b 75 7c 8d ac ca cd cf ... | `0x201354A8` |  |
| 119 | 00 04 1c 20 40 48 60 80 c0 e0 | `0x201354AC` |  |
| 120 | 00 01 02 | `0x20135498` |  |
| 121 | 00 14 1c 38 43 6a 6c 7c 9a b2 d8 fd | `0x2013549C` |  |
| 122 | 00 2f 56 59 6b 75 7c 8d ac ca cd cf ... | `0x201354A8` |  |
| 123 | 00 04 1c 20 40 48 60 80 c0 e0 | `0x201354AC` |  |
| 124 | 00 01 02 | `0x2012CDC4`, `0x20135498` |  |
| 125 | 00 14 1c 38 43 6a 6c 7c 9a b2 d8 fd | `0x2012CDC0`, `0x2013549C` |  |
| 126 | 00 2f 56 59 6b 75 7c 8d ac ca cd cf ... | `0x2012CDCC`, `0x201354A8` |  |
| 127 | 00 04 1c 20 40 48 60 80 c0 e0 | `0x2012CDD8`, `0x201354AC` |  |
| 128 | 00 01 02 |  |  |
| 129 | 00 12 1c 30 3b 67 69 6c 7b 99 a3 d1 ... |  |  |
| 130 | 00 07 0b 49 56 9d a7 a8 bb c2 d4 db ... |  |  |
| 131 | 00 20 40 60 80 a0 e0 f0 |  |  |
| 132 | 00 |  | Always 0, no reader found |
| 133 | 00 |  | Always 0, no reader found |
| 134 | 00 |  | Always 0, no reader found |
| 135 | 00 |  | Always 0, no reader found |
| 136 | 00 |  | Always 0, no reader found |
| 137 | 00 |  | Always 0, no reader found |
| 138 | 00 |  | Always 0, no reader found |
| 139 | 00 |  | Always 0, no reader found |
| 140 | 00 |  | Always 0, no reader found |
| 141 | 00 |  | Always 0, no reader found |
| 142 | 00 |  | Always 0, no reader found |
| 143 | 00 |  | Always 0, no reader found |
| 144 | 00 |  | Always 0, no reader found |
| 145 | 00 |  | Always 0, no reader found |
| 146 | 00 |  | Always 0, no reader found |
| 147 | 00 |  | Always 0, no reader found |
| 148 | 00 |  | Always 0, no reader found |
| 149 | 00 |  | Always 0, no reader found |
| 150 | 00 |  | Always 0, no reader found |
