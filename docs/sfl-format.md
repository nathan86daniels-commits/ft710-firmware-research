# SFL file format

An `.SFL` file is a readable header followed by an encoded payload. Our packer rebuilds both of Yaesu's files byte-for-byte from their decoded
contents, and the radio accepts files made this way.

## Header

`0x240` bytes: nine lines of 64 bytes, each ending in CRLF. Lines 0–7 are Yaesu's banner. Line 8, at offset `0x200`, is the tag line:

| Field | Width | Value |
|---|---|---|
| Kind | 16, padded with spaces | `PC` for DISPLAY, `MC` for MAIN |
| Total file length, in decimal | 16, padded with spaces | header plus payload |
| Checksum | 8 upper-case hex digits | see below |
| Padding | up to 62 characters, then CRLF | |

## Payload encoding

Each byte has a value from a 43-byte repeating table added to it, modulo 256. Subtract to decode. The table position starts at 0 at the
beginning of the payload and simply wraps:

```
30 39 27 18 17 22 25 23 36 37 41 28 13 11 6 4 3 1 2 5 7 12 14 15 24 29 32 34 42 43 8 9 10 16 19 20 21 26 31 33 40 35 38
```

## Checksum

CRC-32 (the usual zlib one) over the encoded payload followed by the four bytes `A6 EC 9E 13`.

## What's inside

**DISPLAY** decodes to the raw image, loaded at `0x20100000`. V01-08 is 3,324,944 bytes.

**MAIN** decodes to Motorola S-records as text, with CRLF line ends. V01-12 has 28,229 records, in address order, upper-case hex, nearly all S3 lines
with 16 data bytes. Eight records sit below `0xFFF80000` and are not part of the main image: leave them alone.

To change MAIN:

- Edit bytes inside existing records and recompute that line's checksum: `~(count + address bytes + data bytes) & 0xFF`.
- Put new code in new 16-byte S3 rows, inserted in address order.
- `0xFFFEE2B7`–`0xFFFFFF00` is not covered by any record in V01-12, so it is free. Never write at `0xFFFFFF80` or above: the option settings,
  ID code and vectors live there.

## Test values

| Check | DISPLAY V01-08 | MAIN V01-12 |
|---|---|---|
| File MD5 | `20cb250c0e100c580732ad1e86f8b0fd` | `497c498f3acfa8357cd4f2615a3d26e2` |
| Checksum in the tag line | `1166734A` | `B092FD93` |
| MD5 of the decoded payload | `bf1c604acc5e8ced83e2d02f64e16c86` | `980b4e352ae1dde4225e560ec3333b3c` |
| MD5 of the 512 KB image, gaps filled with `FF` | – | `dc970e19c011f212355c104a09fa8f3c` |

`python src/display/pack_sa.py --selftest` runs the round trip on your files. `web/ft710patch.js` is a second, independent version in JavaScript.

## Compatibility note

The checksum only shows that a file arrived intact. It says nothing about whether the code inside works, and according to N0RC's analysis the radio
does not check the image again when it starts. See [flashing and recovery](flashing-and-recovery.md).
