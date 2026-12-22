; 18 Dec (review): entry jump table FFFF1700 cfg_tick / FFFF1704 cfgpub / FFFF1708 skcmd (fixed addresses for callers).
; EEPROM safety: 0x3F103 = writable. Set only when the block at 0x7F00 is OURS (header + sum) or completely BLANK (19 x 0xFF);
; anything else there (e.g. factory data on a real radio) is never overwritten: the setup then lives in RAM only.
; STANDALONE (18 Dec): BUTTON SETUP storage in MAIN. Our own 19-byte block at EEPROM 0x7F00 (the chip's unused range:
; the firmware uses 0x0000-0x5836, sim), through stock's own SPI routines: read FFFB14A4(R1 = addr, R2 = dst, R3 = len),
; write FFFB14ED(R1 = addr, R2 = src, R3 = len) (page writes, status poll, WREN; synchronous).
; Block: 0x5A 0x17, cfg[16] (k 0-14 = key slots page 1-3 x 5, k 15 = page; value 0-14 = function, 15 = default), sum.
; RAM: 0x3F100 magic (0xC5 = loaded), 0x3F101 dirty, 0x3F102 entries still to publish (mailbox index 57),
;      0x3F110.. cfg[16], 0x3F120.. 19-byte buffer. (Stock uses nothing above 0x25E60.)
; cfg_tick: called at every status-block build (mailbox_sa.s entry), keeps every register.
          BRA.A cfg_tick
          BRA.A cfgpub
          BRA.A skcmd
cfg_tick: PUSHM R1-R5
          RAW FB5200F10300
          MOVU.B [R5],R1
          CMP #0xc5,R1
          BEQ.W loaded
          RAW FB12007F0000
          RAW FB2220F10300
          MOV.L #0x13,R3
          BSR.A 0xfffb14a4
          RAW FB5200F10300
          RAW FB3220F10300
          MOVU.B [R3],R1
          CMP #0x5a,R1
          BNE.W defaults
          MOVU.B 0x1[R3],R1
          CMP #0x17,R1
          BNE.W defaults
          MOV.L #0x0,R1
          MOV.L #0x0,R2
sumlp:    ADD R2,R3,R4
          MOVU.B 0x2[R4],R4
          ADD R4,R1
          ADD #0x1,R2
          CMP #0x10,R2
          BLTU.B sumlp
          AND #0xff,R1
          MOVU.B 0x12[R3],R4
          CMP R4,R1
          BNE.W defaults
          MOV.L #0x0,R2
cplp:     ADD R2,R3,R4
          MOVU.B 0x2[R4],R1
          ADD R2,R5,R4
          MOV.B R1,0x10[R4]
          ADD #0x1,R2
          CMP #0x10,R2
          BLTU.B cplp
          MOV.L #0x1,R1
          MOV.B R1,0x3[R5]
          BRA.W setmag
defaults: MOV.L #0x0,R2
          MOV.L #0x1,R4
blkck:    ADD R2,R3,R1
          MOVU.B [R1],R1
          CMP #0xff,R1
          BEQ.B blkok
          MOV.L #0x0,R4
blkok:    ADD #0x1,R2
          CMP #0x13,R2
          BLTU.B blkck
          MOV.B R4,0x3[R5]
          MOV.L #0x0,R2
          MOV.L #0xf,R1
dflp:     ADD R2,R5,R4
          MOV.B R1,0x10[R4]
          ADD #0x1,R2
          CMP #0x10,R2
          BLTU.B dflp
setmag:   MOV.L #0xc5,R1
          MOV.B R1,[R5]
          MOV.L #0x0,R1
          MOV.B R1,0x1[R5]
          MOV.L #0x10,R1
          MOV.B R1,0x2[R5]
loaded:   MOVU.B 0x1[R5],R1
          CMP #0x0,R1
          BEQ.W done
          MOV.L #0x0,R1
          MOV.B R1,0x1[R5]
          MOVU.B 0x3[R5],R4
          CMP #0x0,R4
          BEQ.W done
          RAW FB3220F10300
          MOV.L #0x5a,R4
          MOV.B R4,[R3]
          MOV.L #0x17,R4
          MOV.B R4,0x1[R3]
          MOV.L #0x0,R2
bdlp:     ADD R2,R5,R4
          MOVU.B 0x10[R4],R4
          ADD R4,R1
          ADD R2,R3,R15
          MOV.B R4,0x2[R15]
          ADD #0x1,R2
          CMP #0x10,R2
          BLTU.B bdlp
          MOV.B R1,0x12[R3]
          RAW FB12007F0000
          MOV.L R3,R2
          MOV.L #0x13,R3
          BSR.A 0xfffb14ed
done:     POPM R1-R5
          RTS
; cfgpub: from mailbox_sa.s 'ready' (R5 = 0x3F080, the mailbox state). While entries are left, publish one as
; index 57 = k << 4 | value, with the usual hold-off; Z = 1 then (the mailbox skips its own scan this tick).
; Uses R2-R4, R14, R15 (the mailbox saved R2-R5).
cfgpub:   RAW FBE200F10300
          MOVU.B [R14],R15
          CMP #0xc5,R15
          BNE.B cpno
          MOVU.B 0x2[R14],R15
          CMP #0x0,R15
          BEQ.B cpno
          SUB #0x1,R15
          MOV.B R15,0x2[R14]
          MOV.L #0xf,R2
          SUB R15,R2
          ADD R2,R14,R3
          MOVU.B 0x10[R3],R3
          AND #0xf,R3
          MOV.L R2,R4
          MUL #0x10,R4
          OR R3,R4
          MOV.L #0x39,R2
          MOV.B R2,0x6[R5]
          MOV.B R4,0x7[R5]
          MOV.L #0x8,R2
          MOV.B R2,0x2[R5]
          MOV.L #0x0,R2
          CMP #0x0,R2
          RTS
cpno:     MOV.L #0x1,R2
          CMP #0x0,R2
          RTS
; skcmd: from amchk.s (BRA.A) for "SKkv;" (R3 = 5, R5 = 0x3F000, text at +4): cfg[k] = v (hex digits), dirty; the
; command channel's commit counter + 1 (so the DISPLAY sees it accepted); Z = 0: never into the CAT ring.
skcmd:    PUSHM R1-R4
          MOVU.B 0x6[R5],R1
          BSR.W hexv
          CMP #0x10,R1
          BGEU.B skx
          MOV.L R1,R2
          MOVU.B 0x7[R5],R1
          BSR.W hexv
          CMP #0x10,R1
          BGEU.B skx
          RAW FBE200F10300
          ADD R2,R14,R4
          MOV.B R1,0x10[R4]
          MOV.L #0x1,R1
          MOV.B R1,0x1[R14]
skx:      MOVU.B 0x2[R5],R15
          ADD #0x1,R15
          MOV.B R15,0x2[R5]
          POPM R1-R4
          MOV.L #0x1,R15
          CMP #0x0,R15
          RTS
hexv:     CMP #0x30,R1
          BLTU.B hbad
          CMP #0x3a,R1
          BLTU.B hdig
          CMP #0x41,R1
          BLTU.B hbad
          CMP #0x47,R1
          BGEU.B hbad
          ADD #-0x37,R1
          RTS
hdig:     ADD #-0x30,R1
          RTS
hbad:     MOV.L #0xff,R1
          RTS
