/* STANDALONE (17 Dec): the lean panel on Yaesu's STOCK DISPLAY V01-08 (no SQ9PD code). Every hook replays the stock
   instruction it replaced and goes on at the next one. Lean build notes below (SQ9PD-era) kept for reference. Hooks:
   0x201358D4 sprite body (SQ9PD 'bl 0x203FBA4C'): the sprite routine's entry pushed {r4-fp, ip, lr}; skip = pop it.
   0x20135658 fill entry (SQ9PD 'b 0x202FC418'; stock 'push {r3-r7, lr}'): nothing pushed yet, skip = bx lr.
   0x20135DD4 text entry (stock 'push {r0-r12, lr}'): skip = bx lr, else do the push and go on at 0x20135DD8.
   0x20123574 / 0x20123EA4 'bl 0x20155180' (memcpy of one 356-px row of the filter graphic): skip = return dst.
   0x201355BC clear-rectangle entry (SQ9PD 'b 0x202FC414'; stock 'push {r4-r8, lr}'): skip = bx lr.
   0x2015BAB0 'bl 0x20155180' (3D scope picture copy, 222 rows from y 180): lean_memcpy3d starts it at row 198.
   0x20120DE0 touch ('b 0x2015C048'): hit_hook -> touch.c touch_hit on a private stack (19 Dec; was 0x2010370C, raw readings).
   Everything that draws our panel runs on idle_stack (the firmware task's stack is not ours to use). */
    .arm
    .section .text.start, "ax"
    .global wf_main_hook, wf_sub_hook, spr2_hook, fill_hook, text_hook, copy_hook, hit_hook, clear_hook, blit_hook, mcpy_hook, shot_hook, spec_hook
spr2_hook:
    push {r0-r3, ip, lr}
    mov ip, sp
    ldr sp, =idle_stack_top
    push {ip, lr}
    sub sp, sp, #8
    str lr, [sp]                @ 5th argument: who called the sprite routine (lr is still the caller's here)
    bl lean_spr
    add sp, sp, #8
    pop {ip, lr}
    mov sp, ip
    cmp r0, #1
    pop {r0-r3, ip, lr}
    beq 1f
    addhi r1, r1, #20           @ 19 Dec: lean_spr returned 2: the DSP knob panel, drawn 20 px lower (panel.c DSP_DY)
    mov r6, r3                  @ stock 0x201358D4, the replaced instruction (entry push already done)
    ldr pc, =0x201358D8
1:  pop {r4-fp, ip, pc}
fill_hook:                      @ fill(fb, colour, y, x; w, h on the stack)
    push {r0-r3, ip, lr}
    mov r0, sp                  @ saved r0-r3: y = [2]
    add r1, sp, #28             @ &h
    bl lean_fillp
    cmp r0, #0
    pop {r0-r3, ip, lr}
    bxne lr
    push {r3-r7, lr}            @ stock fill entry 0x20135658
    ldr pc, =0x2013565C
clear_hook:                     @ 0x201355BC clear(fb, y, x, w; h on the stack): SQ9PD 'b 0x202FC414'
    push {r0-r3, ip, lr}
    mov r0, sp                  @ y = [1]
    add r1, sp, #24             @ &h
    bl lean_clearp
    cmp r0, #0
    pop {r0-r3, ip, lr}
    bxne lr
    push {r4-r8, lr}            @ stock clear entry 0x201355BC
    ldr pc, =0x201355C0
blit_hook:                      @ 0x20135534 blit(fb, y, x, src; w, h on the stack): SQ9PD 'b 0x202FC410'
    push {r0-r3, ip, lr}
    mov r0, sp
    add r1, sp, #28
    bl lean_blitp
    cmp r0, #0
    pop {r0-r3, ip, lr}
    bxne lr
    push {r4-sl, lr}            @ stock blit entry 0x20135534
    ldr pc, =0x20135538
mcpy_hook:                      @ 0x20155180 memcpy(dst, src, n) entry ('cmp r2, #3'): any task, so keep it short
    push {r0-r3, ip, lr}
    bl lean_mcpy
    cmp r0, #0
    pop {r0-r3, ip, lr}
    bxne lr                     @ skipped: r0 = dst
    cmp r2, #3                  @ the replaced instruction
    ldr pc, =0x20155184
@ 0x2012EC44 in the display message loop (FUN_2012ebb8), 'ldrb r0, [sp, #8]' = the message type from MAIN. When our
@ code asks for a screenshot (lean_shot_req), the next status message (0x20) is turned into 0x7A - MAIN's own
@ "screen shot" message (MODE held) - so the firmware takes it in its own task. Only r0 and ip are used (both free here).
shot_hook:
    ldr ip, =0x20800408         @ 19 Dec (B1): when MAIN's last frame came in (panel.c link_free)
    ldr r0, [ip]
    ldr ip, =lean_msg_us
    str r0, [ip]
    ldr ip, =lean_shot_req
    ldr r0, [ip]
    cmp r0, #0
    beq 1f
    ldrb r0, [sp, #8]
    cmp r0, #0x20
    bne 1f
    mov r0, #0x7A
    strb r0, [sp, #8]
    mov r0, #0
    str r0, [ip]
1:  ldrb r0, [sp, #8]           @ the replaced instruction
    ldr pc, =0x2012EC48
@ 0x2015DB80 FUN_2015db80 (the 2D spectrum painter: fb, y0, x0, w; h, src, window on the stack) -> lean_spec, then return
spec_hook:
    push {r4, lr}
    add r4, sp, #8              @ the caller's stack arguments
    push {r4}
    sub sp, sp, #4
    mov ip, r4
    str ip, [sp]
    bl lean_spec_s
    add sp, sp, #8
    pop {r4, pc}
@ STANDALONE (18 Dec): stock's waterfall row colouring -> our FT-710 palettes (spec.c). Both run in the firmware's
@ waterfall code; r4-r11 are the routine's and are left alone.
wf_main_hook:                   @ at 0x20157E88 (stock 'beq 0x20157EBC'): r8 = out row, r5 = level bytes, sl = LEVEL offset
    push {r0-r4, lr}            @ r4 only keeps the stack 8-byte aligned
    mov r2, r5                  @ lean_wf_main(offset, out, levels): spec.c
    mov r1, r8
    mov r0, sl
    bl lean_wf_main
    pop {r0-r4, lr}
    ldr pc, =0x20157EE0         @ where both stock loops end
wf_sub_hook:                    @ at 0x20157F1C (stock 'ble 0x20157F50'): one passband range [r1, r2)
    push {r0-r4, lr}
    mov r3, r2                  @ lean_wf_sub(levels, out, start, end): spec.c (an empty range does nothing)
    mov r2, r1
    mov r1, r8
    mov r0, r5
    bl lean_wf_sub
    pop {r0-r4, lr}
    ldr pc, =0x20157F50
text_hook:
    push {r0-r3, ip, lr}
    bl lean_text
    cmp r0, #0
    pop {r0-r3, ip, lr}
    bxne lr
    push {r0-r12, lr}           @ the replaced instruction
    ldr pc, =0x20135DD8
copy_hook:
    push {r0-r3, ip, lr}
    bl lean_copy
    cmp r0, #0
    pop {r0-r3, ip, lr}
    bxne lr                     @ skipped: r0 = dst, as memcpy returns
    ldr pc, =0x20155180
@ 0x20120DE0 (stock 'b 0x2015C048'): r0 = x, r1 = y of one finished, calibrated press -> r0 = key code. touch.c decides; ASK (-1)
@ = the firmware's own look-up at (maybe moved) x, y. Our C runs on its own stack (the caller's task has a small one).
hit_hook:
    push {r4, lr}
    sub sp, sp, #8
    str r0, [sp]
    str r1, [sp, #4]
    mov r4, sp
    ldr sp, =touch_stack_top
    mov r0, r4
    mov r1, lr                  @ the stock caller's return address = which touch event asked (touch.c touch_hit)
    bl touch_hit
    mov sp, r4
    cmn r0, #1
    bne 1f
    ldr r0, [sp]
    ldr r1, [sp, #4]
    ldr r4, =0x2015C048
    blx r4
    ldr r1, =lean_tc
    str r0, [r1]
1:  add sp, sp, #8
    pop {r4, pc}
    .ltorg
    .bss
    .align 3
    .global idle_stack
idle_stack: .space 2048
idle_stack_top:
touch_stack: .space 1536
touch_stack_top:
