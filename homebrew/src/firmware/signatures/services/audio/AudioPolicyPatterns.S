@ SPDX-License-Identifier: MIT
@ PCM streaming and audio service ABI contracts.

@ Selects the per-task server endpoint and deletes the message on failure.
@ The delete call, task/context references and shared return are followed and checked.
@ pattern AUDIO_POLICY_CM_SEND recipe thumb AUDIO_POLICY_CM_SEND
    push {r0, r1, r2, r4, r5, r6, r7, lr}
@ anchor
    sub sp, #0x60
    mov r6, r1
    blx #0 @ mask=call
    ldr r1, [pc, #0] @ mask=literal
    lsls r0, r0, #2
    ldr r7, [r1, r0]
    ldr r0, [sp, #0x60]
    blx #0 @ mask=call
    mov r5, r0
    movs r0, #0x56
    str r0, [sp, #0x5c]
    rev16 r0, r5
    movs r2, #0x50
    lsls r0, r0, #0x10
    str r0, [sp, #4]
    ldrh r1, [r6, #8]
    lsrs r0, r1, #8
    lsls r1, r1, #8
    orrs r0, r1
    mov r1, sp
    strh r0, [r1]
    strh r0, [r1, #8]
    ldr r1, [r6]
    add r0, sp, #8
    adds r0, #2
    ldr r1, [r1, #0x10]
    blx #0 @ mask=call
    adds r0, r0, #6
    ldr r1, [r7, #0x10]
    uxth r4, r0
    ldr r0, [sp, #0x5c]
    subs r0, r0, r4
    uxth r2, r0
    add r0, sp, #4
    adds r0, r0, r4
    blx #0 @ mask=call
    adds r0, r0, r4
    uxth r4, r0
    cmp r4, #0x56
    bls #2
    blx #0 @ mask=call
    ldr r1, [pc, #0] @ mask=literal
    add r2, sp, #4
    mov r0, r4
    subs r1, r1, #1
    blx #0 @ mask=call
    cmp r5, #0
    beq #12
    ldr r3, [sp, #0x68]
    ldr r2, [sp, #0x60]
    mov r1, r6
    mov r0, r5
    blx #0 @ mask=call
    b #0 @ mask=target
    ldr r0, [sp, #0x68]
    blx #0 @ mask=call
    movs r0, #5
    mvns r0, r0
    b #0 @ mask=target
@ end

@ Loads the raw context at player +276 and records the number of bytes read.
@ Its cross-bank call must lead to the checked PCM reader and consumer-wait helper.
@ pattern AUDIO_POLICY_RAW_READER recipe thumb AUDIO_POLICY_RAW_READER
    movs r1, #0xff
@ anchor
    adds r1, #0x15
    push {r4, lr}
    ldr r4, [r1, r0]
    adds r0, #0xc0
    ldr r1, [r0, #4]
    mov r3, r4
    ldr r2, [r4, #0x2c]
    adds r3, #0x30
    mov r0, r4
    blx #0 @ mask=call
    ldr r1, [r4, #0x30]
    str r1, [r4, #0x34]
    pop {r4, pc}
@ end

@ Builds 0x0BA0 with an application descriptor, flags 12 and a stream subblock.
@ Existing applications use the shorter request; the default-preference getter is checked.
@ pattern AUDIO_POLICY_POLICY recipe thumb AUDIO_POLICY_POLICY
    push {r4, r5, r6, r7, lr}
    sub sp, #0x14
    mov r5, r0
    movs r0, #0
    str r0, [sp, #0x10]
    mov r4, r1
    mov r0, r5
    blx #0 @ mask=call
    cmp r0, #0
    str r0, [sp, #0xc]
    beq #242
    mov r0, r5
    str r5, [sp]
    blx #0 @ mask=call
    movs r5, r0
    beq #62
    ldr r7, [pc, #0] @ mask=literal
    subs r7, #0x20
    ldr r0, [r7, #0x14]
    ldr r0, [r0, #8]
    mov r8, r8
    mov r6, r0
@ anchor
    ldr r1, [r7, #0x14]
    ldr r0, [r5, #0x4c]
    cmp r1, #0
    str r0, [sp, #4]
    beq #40
    movs r5, #0
    b #32
    ldr r0, [r7, #0x14]
    mov r1, r5
    blx #0 @ mask=call
    ldr r2, [r0, #0x4c]
    ldr r1, [sp, #4]
    cmp r2, r1
    bne #14
    ldr r2, [r0, #4]
    ldr r1, [sp]
    cmp r2, r1
    beq #6
    adds r0, #0x40
    ldrh r0, [r0]
    cmp r0, #0
    bne #4
    adds r5, r5, #1
    cmp r5, r6
    blt #-40
    ldr r5, [sp, #0xc]
    ldr r0, [pc, #0] @ mask=literal
    movs r7, #0xa0
    adds r5, #0x40
    ldrh r1, [r5]
    cmp r1, #0
    beq #30
    movs r4, #1
    str r4, [r0]
    movs r0, #0xc
    blx #0 @ mask=call
    mov r1, r0
    adds r1, #8
    mov ip, r1
    strb r7, [r0, #1]
    ldrh r1, [r5]
    lsrs r1, r1, #8
    strb r1, [r0, #2]
    ldrh r1, [r5]
    strb r1, [r0, #3]
    strb r4, [r0, #7]
    b #80
    movs r6, #2
    str r6, [r0]
    blx #0 @ mask=call
    str r0, [sp]
    movs r0, #0x1c
    blx #0 @ mask=call
    mov r2, r0
    adds r2, #8
    mov r1, r0
    adds r1, #0x18
    strb r7, [r0, #1]
    movs r3, #0
    mov ip, r1
    mov r1, r6
    strb r3, [r0, #2]
    strb r3, [r0, #3]
    strb r1, [r0, #7]
    ldr r1, [sp]
    movs r5, #1
    strb r5, [r0, #8]
    ldr r5, [sp]
    movs r6, #0x10
    lsrs r7, r4, #8
    strb r6, [r0, #9]
    strb r3, [r2, #2]
    strb r7, [r2, #4]
    lsrs r1, r1, #8
    strb r4, [r2, #5]
    strb r1, [r2, #6]
    strb r5, [r2, #7]
    strb r3, [r2, #8]
    strb r3, [r2, #9]
    strb r3, [r2, #0xa]
    strb r3, [r2, #0xb]
    strb r3, [r2, #0xc]
    strb r3, [r2, #0xd]
    movs r1, #0xc
    strb r3, [r2, #0xe]
    strb r1, [r2, #0xf]
    mov r2, ip
    movs r4, #3
    movs r3, #4
    strb r4, [r2]
    strb r3, [r2, #1]
    movs r1, #1
    strb r1, [r2, #2]
    movs r3, #0xb
    str r3, [sp, #4]
    str r1, [sp]
    str r0, [sp, #8]
    ldr r1, [pc, #0] @ mask=literal
    ldr r0, [pc, #0] @ mask=literal
    ldr r2, [sp, #0xc]
    movs r3, #0
    blx #0 @ mask=call
    cmp r0, #1
    bne #0
    str r0, [sp, #0x10]
    ldr r0, [sp, #0x10]
    add sp, #0x14
    pop {r4, r5, r6, r7, pc}
@ end

@ Defaults to preference 4, with manifest overrides for music 3 and navigation 28.
@ Both override comparisons must use the same string-comparison helper.
@ pattern AUDIO_POLICY_PREFERENCE recipe thumb AUDIO_POLICY_PREFERENCE
    push {r4, r5, lr}
    sub sp, #0x14
@ anchor
    movs r5, #0
    movs r4, #4
    str r5, [sp, #0x10]
    blx #0 @ mask=call
    blx #0 @ mask=call
    cmp r0, #0x20
    bne #58
    movs r0, #6
    mov r1, sp
    str r5, [sp]
    blx #0 @ mask=call
    ldr r0, [sp]
    add r2, sp, #0x10
    adr r1, #0 @ mask=literal
    blx #0 @ mask=call
    cmp r0, #0
    bne #34
    ldr r0, [sp, #0x10]
    cmp r0, #0
    beq #28
    ldr r1, [pc, #0] @ mask=literal
    blx #0 @ mask=call
    cmp r0, #0
    beq #12
    ldr r0, [sp, #0x10]
    adr r1, #0 @ mask=literal
    blx #0 @ mask=call
    cmp r0, #0
    beq #4
    b #4
    movs r4, #3
    b #0
    movs r4, #0x1c
    add sp, #0x14
    mov r0, r4
    pop {r4, r5, pc}
@ end
