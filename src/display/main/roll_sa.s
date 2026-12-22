; 19 Dec 2026 (the owner: the FIX scope window must glide along with the dial and never lose the passband). Our own code.
; Hook: FFF94BC3 'bsr.a FFFBBD58' (stock's per-loop routine; it is also where stock slides the CURSOR window) -> roll, which
; ends in a jump to FFFBBD58. Uses stock's own routines: FFFB4EBE(2) = FIX window start of the VFO's band, FFFB4E18(2, hz) =
; set it (the CAT "FD002" command does just that call), FFF9772F(vfo) = span index, widths at FFF89D24. RAM only, no EEPROM.
; Acts only in FIX (0x464F + 21990 == 2), when the VFO has changed, and not during an SWR scan (0x3F140).
; Tuning: the VFO is kept at least max(span / 10, 4 kHz) (at most half the span) from the edges; over a band edge the window is
; carried on. A jump of a span or more, or entering FIX: centred if the VFO is outside, moved along if it is within 4 kHz of an edge. A window placed by hand stays.
; State: 0x3F070 last VFO (Hz), 0x3F074 last window start (0 = not in FIX). Not cleared at power-on: worst case one centring.
; Also here (the owner: the LEVEL soft key showed -15 with LEVEL at -30): stock keeps LEVEL per band and per VFO; FFF9C6AB gives the
; address of the one in use. Its value is copied to 0x3F078 (mailbox index 56 reads that, patch_main_sa.py); when it changes the
; mailbox scan (0x3F081) goes to 56 next, unless a full re-send (0x3F085) is running.
; Assemble: rx-elf-as (GNU), see asm_gnu.sh -> roll_sa.hex, at FFFF2400
        .text
roll:   pushm r6-r11
        bsr.a auto_tick             ; AUTO LEVEL (auto_sa.s)
        mov.l #0x3f070, r6
        bsr.a fw_level              ; the LEVEL in use, or the trim while auto is on
        movu.b [r1], r1
        mov.l #0x3f0a0, r3
        movu.b [r3], r2
        cmp #0xa7, r2
        bne.b man
        movu.b 1[r3], r2
        cmp #1, r2
        bne.b man
        or #0x80, r1                ; bit 7 tells the DISPLAY: auto is on
man:
        movu.b 8[r6], r2
        cmp r1, r2
        beq.b lvok
        mov.b r1, 8[r6]
        mov.l #0x3f080, r3
        movu.b 5[r3], r2
        cmp #0, r2
        bne.b lvok
        mov.l #56, r2
        mov.b r2, 1[r3]
lvok:   mov.l #0x9bf0, r1           ; MIC EQ on / off (index 55): the same, so the key follows a tap at once
        movu.b [r1], r1
        movu.b 9[r6], r2
        cmp r1, r2
        beq.b eqok
        mov.b r1, 9[r6]
        mov.l #0x3f080, r3
        movu.b 5[r3], r2
        cmp #0, r2
        bne.b eqok
        mov.l #55, r2
        mov.b r2, 1[r3]
eqok:
        mov.l #0x25d54, r14
        mov.l [r14], r14
        mov.l #0x464f, r15
        movu.b 22382[r15], r7
        cmp #0, r7
        bne.b vfob
        mov.l 1104[r14], r8
        bra.b have
vfob:   mov.l #1, r7
        mov.l 1108[r14], r8
have:   movu.b 21990[r15], r1
        cmp #2, r1
        beq.b fix
        mov.l r8, [r6]
        mov.l #0, r1
        mov.l r1, 4[r6]
        bra.w out
fix:    mov.l #0x3f140, r1
        movu.b [r1], r1
        cmp #0, r1
        bne.w out
        mov.l #2, r1
        bsr.a fw_getleft
        mov.l r1, r10
        mov.l [r6], r9
        mov.l r8, [r6]
        mov.l 4[r6], r1
        cmp #0, r1
        beq.b go
        cmp r9, r8
        bne.b go
        mov.l r10, 4[r6]
        bra.w out
go:     mov.l r7, r1
        bsr.a fw_spanidx
        movu.b r1, r1
        cmp #9, r1
        bleu.b idxok
        bra.w out
idxok:
        mov.l #0xfff89d24, r14
        mov.l [r1, r14], r7
        mov.l r7, r3
        divu #10, r3
        mov.l #4000, r4
        max r4, r3
        mov.l r7, r4
        shlr #1, r4
        min r4, r3
        mov.l 4[r6], r1
        cmp #0, r1
        beq.w jump
        sub r9, r8, r2
        abs r2
        cmp r7, r2
        bltu.b near
        bra.w jump
near:
        mov.l r1, r10
        add r10, r3, r4
        cmp r4, r8
        bgeu.b hi
        cmp r9, r8
        bltu.b dolow
        cmp r10, r8
        bgeu.b hi
dolow:  sub r3, r8, r10
        bra.b set
hi:     add r10, r7, r4
        mov.l r4, r5
        sub r3, r4
        cmp r4, r8
        bleu.b store
        cmp r9, r8
        bgtu.b dohi
        cmp r5, r8
        bleu.b store
dohi:   add r8, r3, r10
        sub r7, r10
        bra.b set
jump:   cmp r10, r8
        bltu.b ctr
        add r10, r7, r4
        cmp r4, r8
        bgtu.b ctr
        mov.l r4, r5
        mov.l #4000, r2
        mov.l r7, r4
        shlr #1, r4
        min r4, r2
        add r10, r2, r4
        cmp r4, r8
        bgeu.b jhi
        bra.w dolow
jhi:    sub r2, r5
        cmp r5, r8
        bleu.b jin
        bra.w dohi
jin:    mov.l r10, 4[r6]
        bra.b out
ctr:    mov.l r7, r4
        shlr #1, r4
        sub r4, r8, r10
set:    mov.l #30000, r1
        max r1, r10
        mov.l #75000000, r1
        sub r7, r1
        min r1, r10
store:  mov.l r10, 4[r6]
        mov.l r10, r2
        mov.l #2, r1
        bsr.a fw_setleft
out:    popm r6-r11
        bra.a fw_loop
