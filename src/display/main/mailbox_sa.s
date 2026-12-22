; LANE-SWR: mbox entry also calls swr_sa.s swr_tick (FFFF1900, keeps R1-R5) at every status-block build
; STANDALONE (18 Dec): cfg_tick (FFFF1700, BUTTON SETUP load/save) at every build; cfgpub (FFFF17E2) at 'ready'.
; STANDALONE (18 Dec): indexes 51-56 added (scan 0..56): settings for the soft-key values, read through the address table at
; FFFF1600 (patch_main_sa.py): 51 RF POWER 0x9BF8, 52 MIC GAIN 0x9BEC, 53 AMC 0x9BF2, 54 PROC LEVEL 0x9BF1, 55 PROC on
; 0x1204E, 56 scope LEVEL 0x9BCE (60 + 2 x dB). Found by CAT set + RAM diff in the simulator (stock MAIN V01-12).
; STANDALONE (18 Dec): the SQ9PD BUTTON SETUP write (MAIN RAM 0x25CCA = 0x25, SWR SCAN key) is removed: stock MAIN has no
; such setting and that RAM is not ours to write.
; ===== 12 Dec: index + commit bits moved from display byte 95 to 101 =====
; Byte 95 is NOT spare: SQ9PD's (and Yaesu's) MAIN puts the indicator flags there (NB 08, LOCK 04, DNR 10; his
; simulator, MAIN write watch) and the DISPLAY reads it (0x20122008..0x201220E0). Ours overwrote it on every build:
; on the real radio (staged flash 2) LOCK / FINE / NB / DNR flashed and those keys did nothing. Byte 101: MAIN's builder
; always writes 0 there and no DISPLAY GUI code reads it (read watch over all block copies). Data stays in byte 100.
; ===== 11 Dec, change-only mailbox (replaces the carousel; old file: mailbox_v1_carousel.s.bak) =====
; MAIN sends its 245-byte 0x20 status frame only when the block changes. The carousel changed it every few builds,
; so MAIN sent 10-30 status frames a second for ever (SQ9PD's MAIN: ~0 once booted); in Graham NO5IG's simulator
; SQ9PD's DISPLAY then NAKed and reset the radio at ~6.9 s. Now MAIN publishes a value only when it CHANGED:
;   indexes 0..50 scanned one per 64 block builds (~4 s a pass); shadow of the last published values at 0x3F0C0..F2;
;   after a publish it holds off 8 scan ticks (~0.6 s), so at most ~1.6 frames a second, and none when nothing changes;
;   a changed channel byte (1..48) re-sends that whole channel (review L7: the DISPLAY forgets the channel's other
;   bytes when one changes); power-on (magic 0x3F083 != A5) and every 64th pass (~4 min) re-send everything.
;   Published pair kept at 0x3F086 (index, 63 = none: the DISPLAY ignores it) / 0x3F087 (data), written into the
;   block on EVERY build with the command commit bits.
;   Quiet boot: after power-on the hold-off starts at 255 scan ticks (~20 s), so MAIN sends nothing unprompted while
;   both CPUs boot (cold boots 6/7 in his simulator: collisions at 3.9 s and 6.3 s); the DISPLAY's "MB;" (renderer up,
;   ~8 s) clears it and starts the pass; the 255 is only the fallback. The tuning pause only ever RAISES the hold-off.
;   Tuning pause: while the VFO frequency (block bytes 0x31-0x34 = 0x16D2, 8 BCD digits down to 1 Hz) changes, no
;   publish (hold-off restarts): the DISPLAY is then busy sending dial frames, and an unprompted 245-byte frame from
;   MAIN collides with them (his simulator, tuning during the power-on pass: NAKs, reset at 19.3 s; SQ9PD's own pair
;   resets there too when tuning across a station, so that scenario is at least partly the simulator).
; State: 0x3F080 build counter, 081 scan index, 082 hold-off, 083 magic, 084 pass counter, 085 force-all,
;   088 force-until (exclusive scan index; channel re-send), 08C last frequency (u32).
; Also fixes the carousel's RX-width bytes falling through into the TX BPF code (they carried the DATA TX BPF).
; --------------------------------------------------------------------------------------------------------------
; MAIN -> DISPLAY mailbox in two spare status-block bytes. Entered from the meter patch's end (its final RTS at
; FFFF1035 becomes BRA.A here). MAIN's frame buffer 0x16A0 starts with the frame type (0x20), so
; DISPLAY block byte n = 0x16A0 + n + 1. Reserved bytes (0 on stock) are display 95-100; the meters use 96-99, so:
;   display byte 95  (0x1700) = mailbox index (bits 0-5) | command-channel commit counter & 3 (bits 6-7, 0x3F002, cmd.s:
;                               in EVERY block, so the DISPLAY sees within one block that its command was accepted)
;   display byte 100 (0x1705) = mailbox data.
; SWR SCAN (11 Dec): keeps MAIN RAM 0x25CCA (SQ9PD BUTTON SETUP "PAGE 3-5", value = menu number - 1)
; at 37 = "38. SWR SCAN", writing ONLY when it differs: an unconditional write on every block build made MAIN resend
; its soft-key legend frames continuously, the DISPLAY NAKed status frames and reset the radio (Graham NO5IG's
; simulator, 11 Dec: 41 NAKs, reset at 5.75 s; with the conditional write 0 NAKs).
; page 4's SWR SCAN key presses page 3's last key (the DISPLAY reads the byte when it draws a page).
; TX BPF (11 Dec): slots 97 / 99 (e = 48 / 49) -> index 49 = SSB TX BPF (EX010113, MAIN 0x9A36, 0-6) | AM (EX010213,
; 0x9A4B, 0-4) << 3, index 50 = DATA (EX010413, 0x9A73, 0-4). Slots now 0..99. Moved to FFFF1300 (grew past FFFF11E0).
; Every 64th block build the slot advances (was 8th: in Graham NO5IG's simulator the status frames that brought,
; ~10/s of SQ9PD's 245-byte 0x20 frames, piled up in the DISPLAY ("more than 600 bytes pending: NAK", mainlink.md)
; until it reset the radio, 11 Dec; 64 = ~1.2/s there, SQ9PD's own MAIN sends ~1/s). Old note: (0..95, at 0x3F081; build counter at 0x3F080). Was every 2nd: MAIN sends a
; block only when it changes, so the mailbox alone made it send ~12 a second; now ~3 (review G). The commit bits are in
; every block anyway, so commands are confirmed as fast as before. A full pass of the 96 slots takes ~32 s:
;   even slot -> index 0 = channel-step settings: SSB/CW (0x9AFB, 0-3) | AM (0x9AFC, 0-5) << 2 | FM (0x9AFD, 0-5) << 5
;   odd slot s -> index e+1 (e = s>>1, 0..47): radio memory channel 94 + (e>>3), byte k = e&7:
;      0 in-use flag (0x60CB + idx)   1 mode (slot[0] & 15, MODE-window order)   2-5 frequency (slot+0x4A.., big-endian)
;      6-7 RX width in Hz (big-endian) of the channel's mode group: slot + 10 + group*10 + 6 (group table at FFFF11E0)
;   memory slot = 0x6150 + idx*0x5A, idx = channel - 1 (verified in FT710Desk with CAT MW/AM, 11 Dec).
; The slot is range-checked on EVERY call (the RAM at 0x3F000 is not cleared at power-on on the radio), and the index
; is masked to bits 0-5 before the commit bits go in.
; Reads RAM only (writes: its two state bytes and the two block bytes). Keeps every register but R14/R15
; (R1 = the builder's index, as the meter cave left it).
mbox:     BSR.A 0xffff1700
          BSR.A 0xffff1900
          PUSHM R2-R5
          RAW FB5280F00300
          MOVU.B 0x3[R5],R2
          CMP #0xa5,R2
          BEQ.B magok
          MOV.L #0xa5,R2
          MOV.B R2,0x3[R5]
          MOV.L #0x1,R2
          MOV.B R2,0x5[R5]
          MOV.L #0x0,R2
          MOV.B R2,0x1[R5]
          MOV.B R2,0x4[R5]
          MOV.L #0xff,R2
          MOV.B R2,0x2[R5]
          MOV.L #0x0,R2
          MOV.B R2,0x8[R5]
          MOV.L #0x3f,R2
          MOV.B R2,0x6[R5]
magok:    MOVU.B [R5],R2
          ADD #0x1,R2
          MOV.B R2,[R5]
          AND #0x3f,R2
          BEQ.B gated
          BRA.W out
gated:    RAW FB22D2160000
          MOV.L [R2],R3
          MOV.L 0xc[R5],R4
          CMP R3,R4
          BEQ.B still
          MOV.L R3,0xc[R5]
          MOVU.B 0x2[R5],R2
          CMP #0x8,R2
          BGEU.B keep
          MOV.L #0x8,R2
          MOV.B R2,0x2[R5]
keep:     BRA.W out
still:    MOVU.B 0x2[R5],R2
          CMP #0x0,R2
          BEQ.B ready
          SUB #0x1,R2
          MOV.B R2,0x2[R5]
          BRA.W out
ready:    BSR.A 0xffff1704
          BEQ.W out
          MOVU.B 0x1[R5],R3
          CMP #0x39,R3
          BLTU.B jok
          MOV.L #0x0,R3
jok:      MOV.L R3,R14
          CMP #0x0,R3
          BNE.W mem
          RAW FB22FB9A0000
          MOVU.B [R2],R3
          AND #0x3,R3
          MOVU.B 0x1[R2],R4
          AND #0x7,R4
          RAW 6C24
          OR R4,R3
          MOVU.B 0x2[R2],R4
          AND #0x7,R4
          RAW 6C54
          OR R4,R3
          MOV.L R3,R2
          BRA.W got
mem:      SUB #0x1,R3
          CMP #0x30,R3
          BLTU.B memok
          BRA.W bpf
memok:    MOV.L R3,R2
          RAW 6832
          ADD #0x5d,R2
          AND #0x7,R3
          CMP #0x0,R3
          BNE.W notflag
          RAW 7322CB6000
          MOVU.B [R2],R2
          BRA.W got
notflag:  MUL #0x5a,R2
          RAW 7322506100
          CMP #0x1,R3
          BNE.W notmode
          MOVU.B [R2],R2
          AND #0xf,R2
          BRA.W got
notmode:  CMP #0x6,R3
          BGEU.B width
          ADD R3,R2
          MOVU.B 0x48[R2],R2
          BRA.W got
width:    MOVU.B [R2],R5
          AND #0xf,R5
          RAW FBF2E011FFFF
          ADD R5,R15
          MOVU.B [R15],R5
          MUL #0xa,R5
          ADD R5,R2
          ADD R3,R2
          MOVU.B 0xa[R2],R2
          BRA.W got
bpf:      CMP #0x30,R3
          BNE.W bpfd
          RAW FB22369A0000
          MOVU.B [R2],R5
          AND #0x7,R5
          RAW FB224B9A0000
          MOVU.B [R2],R2
          AND #0x7,R2
          RAW 6C32
          OR R5,R2
          BRA.W got
bpfd:     CMP #0x31,R3
          BNE.W sett
          RAW FB22739A0000
          MOVU.B [R2],R2
          AND #0x7,R2
          BRA.W got
sett:     ADD #-0x32,R3
          MUL #0x4,R3
          RAW FB220016FFFF
          ADD R3,R2
          MOV.L [R2],R2
          MOVU.B [R2],R2
got:      RAW FBF2C0F00300
          ADD R14,R15
          MOVU.B [R15],R4
          RAW FB5280F00300
          MOVU.B 0x5[R5],R3
          CMP #0x0,R3
          BNE.B pub
          MOVU.B 0x8[R5],R3
          CMP R3,R14
          BLTU.B pub
          CMP R2,R4
          BEQ.B nopub
          CMP #0x0,R14
          BEQ.B pub
          CMP #0x31,R14
          BGEU.B pub
          MOV.L R14,R3
          SUB #0x1,R3
          AND #0xf8,R3
          MOV.L R3,R4
          ADD #0x9,R4
          MOV.B R4,0x8[R5]
          MOV.L R3,R14
          BRA.W nopub
pub:      MOV.B R2,[R15]
          MOV.B R14,0x6[R5]
          MOV.B R2,0x7[R5]
          MOV.L #0x8,R3
          MOV.B R3,0x2[R5]
nopub:    ADD #0x1,R14
          CMP #0x39,R14
          BLTU.B jset
          MOV.L #0x0,R14
          MOV.L #0x0,R3
          MOV.B R3,0x5[R5]
          MOV.B R3,0x8[R5]
          MOVU.B 0x4[R5],R3
          ADD #0x1,R3
          MOV.B R3,0x4[R5]
          AND #0x3f,R3
          BNE.B jset
          MOV.L #0x1,R3
          MOV.B R3,0x5[R5]
jset:     MOV.B R14,0x1[R5]
out:      RAW FB5280F00300
          MOVU.B 0x6[R5],R4
          AND #0x3f,R4
          MOVU.B 0x7[R5],R2
          RAW FB3202F00300
          MOVU.B [R3],R3
          AND #0x3,R3
          RAW 6C63
          OR R3,R4
          RAW FB5200170000
          MOV.B R4,0x6[R5]
          MOV.B R2,0x5[R5]
          POPM R2-R5
          RTS
