; STANDALONE (18 Dec): "SKkv;" (5 chars) -> cfg_sa.s skcmd (BUTTON SETUP); "MB;" also re-publishes the setup (0x3F102 = 16).
; 11 Dec late: "MB;" (not a CAT command) = the DISPLAY asks for a full mailbox re-send (its renderer just started, so
; it missed what MAIN published before): counted as accepted (commit counter +1, so cmd_cat sees it), then dropped;
; sets mailbox.s force-all (0x3F085), scan index 0, no hold-off, no channel re-send pending.
; Review L2: "AM;" (VFO-A -> memory) writes the radio's SELECTED memory channel. Our save sends MW 094+c first, which
; selects that channel; if MW was ever rejected, AM would overwrite whatever channel is selected (one of the user's).
; Called (BSR.A) from cmd.s at commit, after the length check: R3 = length, R5 = 0x3F000 (text at +4).
; Returns Z = 1: put the command into the CAT ring; Z = 0: drop it ("AM;" while the selected channel is not 094-099).
; Selected channel - 1 = MAIN RAM 0x60C9 (verified against "MC;" for 094, 096, 097, 098 in FT710Desk, 11 Dec).
; Uses R15 only (cmd.s reloads it after the call).
; LANE-SWR begin: "SWd;" (4 chars) -> swr_sa.s swrcmd (FFFF1908): SWR SCAN start / abort / re-publish
amchk:    CMP #0x4,R3
          BNE.B notsw
          MOVU.B 0x4[R5],R15
          CMP #0x53,R15
          BNE.B notsw
          MOVU.B 0x5[R5],R15
          CMP #0x57,R15
          BNE.B notsw
          BRA.A 0xffff1908
; LANE-SWR end
notsw:    CMP #0x5,R3
          BNE.B notsk
          MOVU.B 0x4[R5],R15
          CMP #0x53,R15
          BNE.B notsk
          MOVU.B 0x5[R5],R15
          CMP #0x4b,R15
          BNE.B notsk
          BRA.A 0xffff1708
notsk:    CMP #0x3,R3
          BNE.B ok
          MOVU.B 0x4[R5],R15
          CMP #0x4d,R15
          BNE.B notmb
          MOVU.B 0x5[R5],R15
          CMP #0x42,R15
          BNE.B ok
          MOVU.B 0x2[R5],R15
          ADD #0x1,R15
          MOV.B R15,0x2[R5]
          RAW FBF280F00300
          MOV.B #0x1,0x5[R15]
          MOV.B #0x0,0x1[R15]
          MOV.B #0x0,0x2[R15]
          MOV.B #0x0,0x8[R15]
          RAW FBF200F10300
          MOV.B #0x10,0x2[R15]
          BRA.B bad
notmb:    CMP #0x41,R15
          BNE.B ok
          MOVU.B 0x5[R5],R15
          CMP #0x4d,R15
          BNE.B ok
          MOV.L #0x60c9,R15
          MOVU.B [R15],R15
          CMP #0x5d,R15
          BLTU.B bad
          CMP #0x63,R15
          BLTU.B ok
bad:      MOV.L #0x1,R15
          CMP #0x0,R15
          RTS
ok:       MOV.L #0x0,R15
          CMP #0x0,R15
          RTS
