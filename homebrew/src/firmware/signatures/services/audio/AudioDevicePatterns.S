@ SPDX-License-Identifier: MIT
@ PCM streaming and audio service ABI contracts.

@ Fills a requested PCM block and delegates live underflow to WAIT.
@ Both device backends check the wait/end links; the exported backend also checks Read.
@ pattern AUDIO_DEVICE_READER recipe thumb AUDIO_DEVICE_READER
    push {r0, r1, r2, r3, r4, r5, r6, r7, lr}
    sub sp, #4
    mov r1, r2
    movs r5, #0x40
@ anchor
    mov r6, r3
    ldr r7, [r3]
    ldr r0, [sp, #8]
    mov r2, r7
    blx #0 @ mask=call
    cmp r0, r7
    mov r4, r0
    bhs #22
    ldr r0, [sp, #8]
    blx #0 @ mask=call
    cmp r0, #0
    beq #2
    movs r5, #0xc0
    b #8
    ldr r1, [sp, #4]
    ldr r0, [sp, #8]
    blx #0 @ mask=call
    mov r5, r0
    mov r0, r5
    str r4, [r6]
    add sp, #0x14
    pop {r4, r5, r6, r7, pc}
@ end

@ Installs a firmware consumer callback, returning 0x100 for pending input.
@ Callers check the shared end predicate and callback; exports add consumer/OK checks.
@ pattern AUDIO_DEVICE_WAIT recipe thumb AUDIO_DEVICE_WAIT
    push {r4, r5, r6, lr}
    movs r4, #0xff
    ldr r2, [pc, #0] @ mask=literal
    adds r4, #1
    mov r5, r0
    blx #0 @ mask=call
@ anchor
    cmp r0, #0
    bne #22
    movs r4, #0
    mov r0, r5
    blx #0 @ mask=call
    cmp r0, #0
    beq #10
    mov r0, r5
    blx #0 @ mask=call
    cmp r0, #0
    beq #0
    movs r4, #0x80
    mov r0, r4
    pop {r4, r5, r6, pc}
@ end
