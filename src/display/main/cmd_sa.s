; LANE-SWR: 'ours' pass-through calls swr_sa.s swr_e0 (FFFF1904, keeps every register) for every E0 frame not ours
; STANDALONE (18 Dec): on Yaesu's STOCK MAIN V01-12. FFF953AA was 'BSR.W FFF95829 (stock E0 handler) ; BRA.B FFF95405';
; it is now 'BRA.A ours ; NOP'. Frames that are not ours run exactly those two stock instructions (R14/R15 kept).
; MAIN (RX651) side of the DISPLAY->MAIN command channel. Entered from the E0 dispatch at FFF953AA.
; R1 = received frame: e0 b1 c c c sum. Other E0 frames (keys, scope touch) go on to the stock handler unchanged.
; 18 Dec (review): commit refuses a length > 0x60 (0x3F000 is not cleared at power-on), so a CAT ring slot can never overrun.
;   b1 0x70        start: clear the buffer, append 3 chars (0 = none)
;   b1 0x71..0x7E  append, numbered 1..14 cyclically: a repeat of the last number (the DISPLAY re-sent it) is ignored
;   b1 0x7F        commit: c0 = total length; only if it matches is the text put into MAIN's CAT ring (port 3),
;                  so a lost or doubled frame drops the command instead of running a wrong one.
; At commit, amchk.s (0xFFFF1200) drops an "AM;" unless the selected channel is 094-099 (review L2).
; Every frame sets 0x1B3CC = 1 like MAIN's own E0 handler (FFF95829): MAIN's loop then ACKs (06) it.
; RAM (proven untouched by the firmware): 0x3F000 length, 0x3F001 last number, 0x3F002 commit counter (+1 per command
; put into the ring; the DISPLAY reads it back through the mailbox and resends a command that did not arrive), 0x3F004.. text.
ours:     PUSHM R14-R15
          MOVU.B 0x1[R1],R14
          MOV.L R14,R15
          AND #0xf0,R15
          CMP #0x70,R15
          BEQ.W mine
          POPM R14-R15
          BSR.A 0xffff1904
          BSR.A 0xfff95829
          BRA.A 0xfff95405
; 19 Dec (B1): our own frames go past swr_e0 too: the FIRST frame of any command stops a running SWR scan
mine:     POPM R14-R15
          BSR.A 0xffff1904
          MOVU.B 0x1[R1],R14
          PUSHM R1-R5
          RAW FB5200F00300
          RAW FBF2CCB30100
          MOV.B #0x1,[R15]
          AND #0xf,R14
          CMP #0xf,R14
          BEQ.W commit
          CMP #0x0,R14
          BNE.W more
          MOV.B #0x0,[R5]
          MOV.B #0x0,0x1[R5]
          BRA.W append
more:     MOVU.B 0x1[R5],R15
          CMP R15,R14
          BEQ.W done
          MOV.B R14,0x1[R5]
append:   MOVU.B [R5],R2
          ADD #0x2,R1,R3
          MOV.L #0x3,R4
loop:     MOVU.B [R3],R14
          ADD #0x1,R3
          CMP #0x0,R14
          BEQ.W next
          CMP #0x60,R2
          BGEU.B next
          ADD R2,R5,R15
          MOV.B R14,0x4[R15]
          ADD #0x1,R2
next:     SUB #0x1,R4
          BNE.W loop
          MOV.B R2,[R5]
          BRA.W done
commit:   MOVU.B [R5],R3
          CMP #0x0,R3
          BEQ.W done
          CMP #0x61,R3
          BGEU.B drop
          MOVU.B 0x2[R1],R15
          CMP R15,R3
          BNE.W drop
          BSR.A 0xffff1200
          BNE.W drop
          MVFC PSW,R4
          CLRPSW I
          RAW FBE2EC1F0100
          MOVU.B [R14],R15
          MUL #0x6a,R15
          RAW 73FF4CE101
          MOV.B #0x3,[R15]
          MOV.W R3,0x2[R15]
          ADD #0x4,R15,R1
          ADD #0x4,R5,R2
          SMOVF
          MOVU.B [R14],R15
          ADD #0x1,R15
          CMP #0x3c,R15
          BNE.W store
          MOV.L #0x0,R15
store:    MOV.B R15,[R14]
          MVTC R4,PSW
          MOVU.B 0x2[R5],R15
          ADD #0x1,R15
          MOV.B R15,0x2[R5]
drop:     MOV.B #0x0,[R5]
done:     POPM R1-R5
          BRA.A 0xfff95405
