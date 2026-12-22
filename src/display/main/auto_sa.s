; 19 Dec 2026 (the owner: AUTO LEVEL, on by holding the LEVEL key). Our own code, written from what such a function does.
; The DISPLAY does the levelling (spec.c). MAIN's part: while auto is on, the LEVEL the knob, its pop-up and the LEVEL key work on is
; a trim of our own (0-120 = -30.0 .. +30.0 dB, 60 = 0) instead of stock's LEVEL of the band and VFO, which stay as they were.
; Stock's FFF9C6AB gives the address of the LEVEL in use (two callers: the knob step FFFC7025 and the text FFF99490; ours: roll_sa.s);
; its first 5 bytes 'add #-16,r0 ; mov.l #2,r2' -> 'bra.a lvl ; nop'.
; The DISPLAY switches it with the BUTTON SETUP command "SKFC;" (off) / "SKFD;" (on): entry 15 (the page) = 12 / 13; tick takes it
; and puts the page back. Kept in our own 5 bytes of the EEPROM at 0x7F20 (5A 18 auto trim sum), written 3 s after the last change,
; not during TX or an SWR scan, and only if those bytes were ours or blank.
; RAM 0x3F0A0: +0 magic A7, +1 auto, +2 trim, +3 / +4 as saved, +5 writable, +6 entry 15, +7 / +8 as last seen, +12 time of change; 0x3F0B0 buffer.
; Clock: swr_sa.s keeps 0x3F150 (0.1 ms). Assemble: bash asm_gnu.sh auto_sa.s FFFF2600
        .text
        bra.a tick
        bra.a lvl
lvl:    mov.l #0x3f0a0, r14
        movu.b [r14], r15
        cmp #0xa7, r15
        bne.b stock
        movu.b 1[r14], r15
        cmp #1, r15
        bne.b stock
        add #2, r14, r1
        rts
stock:  add #-16, r0, r0
        mov.l #2, r2
        bra.a fw_level2
tick:   pushm r6-r7
        mov.l #0x3f0a0, r6
        mov.l #0x3f100, r14
        movu.b [r14], r1
        cmp #0xc5, r1
        bne.w done
        movu.b [r6], r1
        cmp #0xa7, r1
        beq.w loaded
        mov.l #0x7f20, r1
        mov.l #0x3f0b0, r2
        mov.l #5, r3
        bsr.a fw_eeread
        mov.l #0x3f0b0, r7
        mov.b #0, 1[r6]
        mov.b #60, 2[r6]
        mov.b #0, 5[r6]
        mov.b #15, 6[r6]
        movu.b [r7], r1
        cmp #0x5a, r1
        bne.b blank
        movu.b 1[r7], r1
        cmp #0x18, r1
        bne.b blank
        movu.b 2[r7], r2
        cmp #2, r2
        bgeu.b blank
        movu.b 3[r7], r3
        cmp #121, r3
        bgeu.b blank
        add r2, r3, r1
        add #0x33, r1
        and #0xff, r1
        movu.b 4[r7], r4
        cmp r4, r1
        bne.b blank
        mov.b r2, 1[r6]
        mov.b r3, 2[r6]
        mov.b #1, 5[r6]
        bra.b init
blank:  mov.l [r7], r1
        cmp #-1, r1
        bne.b init
        movu.b 4[r7], r1
        cmp #0xff, r1
        bne.b init
        mov.b #1, 5[r6]
init:   movu.b 1[r6], r1
        mov.b r1, 3[r6]
        mov.b r1, 7[r6]
        movu.b 2[r6], r1
        mov.b r1, 4[r6]
        mov.b r1, 8[r6]
        mov.b #0xa7, [r6]
        bra.w done
loaded: movu.b 31[r14], r1
        add #-12, r1, r2
        cmp #2, r2
        bgeu.b notcmd
        mov.b r2, 1[r6]
        movu.b 6[r6], r1
        mov.b r1, 31[r14]
        mov.b #1, 1[r14]
        bra.b save
notcmd: mov.b r1, 6[r6]
save:   mov.l #0x3f150, r14
        mov.l [r14], r5
        movu.b 1[r6], r1
        movu.b 2[r6], r2
        movu.b 7[r6], r3
        movu.b 8[r6], r4
        cmp r1, r3
        bne.b moved
        cmp r2, r4
        bne.b moved
        movu.b 3[r6], r3
        movu.b 4[r6], r4
        cmp r1, r3
        bne.b due
        cmp r2, r4
        beq.b done
due:    mov.l 12[r6], r3
        sub r3, r5
        mov.l #30000, r3
        cmp r3, r5
        bltu.b done
        movu.b 5[r6], r3
        cmp #1, r3
        bne.b done
        mov.l #0x3f140, r15
        movu.b [r15], r3
        cmp #0, r3
        bne.b done
        mov.l #0x20b04, r14
        movu.b 103[r14], r3
        cmp #0, r3
        bne.b done
        mov.b r1, 3[r6]
        mov.b r2, 4[r6]
        mov.l #0x3f0b0, r7
        mov.b #0x5a, [r7]
        mov.b #0x18, 1[r7]
        mov.b r1, 2[r7]
        mov.b r2, 3[r7]
        add r2, r1
        add #0x33, r1
        mov.b r1, 4[r7]
        mov.l #0x7f20, r1
        mov.l r7, r2
        mov.l #5, r3
        bsr.a fw_eewrite
        bra.b done
moved:  mov.b r1, 7[r6]
        mov.b r2, 8[r6]
        mov.l r5, 12[r6]
done:   popm r6-r7
        rts
