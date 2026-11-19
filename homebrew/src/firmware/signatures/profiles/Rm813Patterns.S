@ SPDX-License-Identifier: MIT
@ RM-813 native task, KVM wrapper and foreground Java display contracts.
@ Relocated calls and literal operands are checked by Rm813Bindings.

@ pattern CACHE pattern arm CACHE
    push {r4, r5, r6, lr}
    ldr ip, [pc, #0] @ mask=literal
@ anchor
    mov r4, r0
    mov r5, r1
    blx ip
    ldr ip, [pc, #0] @ mask=literal
    mov r0, r4
    mov r1, r5
    blx ip
    mov ip, #0
    mcr p15, #0, ip, c7, c5, #4
    pop {r4, r5, r6, pc}
@ end

@ pattern APP_ID pattern thumb APP_ID
    ldr r1, [pc, #0] @ mask=literal
    movs r0, #0
@ anchor
    mvns r0, r0
    ldr r1, [r1]
    cmp r1, #0
    beq #0
    ldr r0, [r1, #4]
    bx lr
@ end

@ pattern EVENT_POP pattern thumb EVENT_POP
    push {r3, r4, r5, r6, r7, lr}
    mov r5, r1
    mov r6, r2
    mov r7, r3
    bl #0 @ mask=target
    mov r4, r0
    movs r0, #0
    cmp r4, #0
    beq #52
    ldr r1, [r4, #8]
    cmp r1, #0
    beq #46
@ anchor
    subs r1, r1, #1
    str r1, [r4, #8]
    ldr r0, [r4]
    movs r1, #0x64
    lsls r0, r0, #4
    adds r0, r0, r4
    ldr r0, [r0, #0xc]
    str r0, [r5]
    ldr r0, [r4]
    lsls r0, r0, #4
    adds r0, r0, r4
    ldr r0, [r0, #0x10]
    str r0, [r6]
    ldr r0, [r4]
    lsls r0, r0, #4
    adds r0, r0, r4
    ldr r0, [r0, #0x14]
    str r0, [r7]
    ldr r0, [r4]
    adds r0, r0, #1
    blx #0 @ mask=target
    movs r0, #1
    str r1, [r4]
    pop {r3, r4, r5, r6, r7, pc}
@ end

@ pattern DISPATCH pattern arm DISPATCH
    ldrb r2, [lr, #1]
    ldrb r3, [lr, #2]
    mov sl, lr
    add lr, sl, #3
@ anchor
    orr r1, r3, r2, lsl #8
    ldr r1, [r8, r1, lsl #2]
    ldrh r4, [r1, #0x1e]
    ldr r0, [r1, #0x14]
    sub r4, r6, r4, lsl #2
    ldr r2, [r4]
    cmp r2, #0
    beq #0 @ mask=target
    ldr r2, [r1, #4]
    sub r3, r4, #4
    cmp r2, #0
    beq #0 @ mask=target
    ldr sb, [r5, #0x438]
    tst r0, #8
    addeq r3, r3, #4
    cmp sb, #0
    beq #0 @ mask=target
    str r3, [sb, #0x20]
    str r4, [sb, #0x24]
    str sb, [r5, #0x468]
    str r1, [r5, #0x448]
    ldr ip, [pc, #0] @ mask=literal
    add sl, r5, #0x420
    stm sl, {r6, r7, r8, fp, lr}
    blx ip
    ldm sl, {r6, r7, r8, fp, lr}
@ end

@ pattern NATIVE_WRAPPER pattern thumb NATIVE_WRAPPER
    push {r4, r5, r6, lr}
    ldr r1, [pc, #0] @ mask=literal
    ldr r5, [pc, #0] @ mask=literal
    ldr r0, [r1]
    ldr r4, [r5]
    cmp r0, #0
    bne #2
    movs r0, #0x10
    str r0, [r1]
    subs r0, r0, #1
    str r0, [r1]
    ldr r1, [pc, #0] @ mask=literal
@ anchor
    lsls r0, r0, #2
    str r2, [r1, r0]
    blx r2
    ldr r0, [r5]
    cmp r4, r0
    beq #14
    adr r1, #0 @ mask=literal
    adr r0, #0 @ mask=literal
    bl #0 @ mask=target
    bl #0 @ mask=target
    blx #0 @ mask=target
    pop {r4, r5, r6, pc}
@ end

@ pattern CLEAN pattern arm CLEAN
    push {r0, lr}
    mov r2, r0
@ anchor
    add r3, r1, r0
    sub r3, r3, #1
    mov lr, #0
    mcr p15, #0, lr, c7, c10, #4
    mcrr p15, #0, r3, r2, c14
    mcr p15, #0, lr, c7, c10, #4
    mrs r2, apsr
    cpsid if
    str r2, [sp, #-4]!
    bl #0 @ mask=target
    ldr r2, [sp], #4
    msr cpsr_fsxc, r2
    pop {r0, pc}
@ end

@ pattern INVALIDATE pattern arm INVALIDATE
    push {r0, lr}
    mov lr, #0
@ anchor
    mov r2, r0
    add r3, r1, r0
    sub r3, r3, #1
    mcrr p15, #0, r3, r2, c5
    mcr p15, #0, lr, c7, c5, #4
    mcrr p15, #0, r3, r2, c5
    mcr p15, #0, lr, c7, c5, #4
    mcr p15, #0, r2, c7, c5, #7
    mcr p15, #0, lr, c7, c10, #4
    mcr p15, #0, lr, c7, c5, #4
    bl #0 @ mask=target
    pop {r0, pc}
@ end

@ pattern VM_TIMER pattern thumb VM_TIMER
    mov r1, r0
    subs r1, #0xc0
    movs r0, #0
@ anchor
    uxth r1, r1
    mov r2, r1
    subs r1, #0xd2
    cmp r1, #0xb
    push {r4, lr}
    bhi #6
    mov r0, r1
    bl #0 @ mask=target
    b #18
    cmp r2, #0xdf
    bne #16
    bl #0 @ mask=target
    cmp r0, #0
    bne #6
    ldr r1, [pc, #0] @ mask=literal
    movs r0, #0xdf
    blx #0 @ mask=target
    movs r0, #1
    pop {r4, pc}
@ end

@ pattern MSG_COUNT pattern thumb MSG_COUNT
    push {r1, r2, r3, r4, r5, r6, r7, lr}
    movs r4, #0
    movs r6, #1
    ldr r0, [pc, #0] @ mask=literal
    ldr r5, [pc, #0] @ mask=literal
@ anchor
    lsls r6, r6, #0xc
    movs r7, #0x34
    ldrb r0, [r0]
    cmp r0, #0
    beq #0 @ mask=target
    bl #0 @ mask=target
    ldr r3, [pc, #0] @ mask=literal
    subs r1, r4, #2
    ldr r0, [r3]
    adds r0, #8
    lsls r0, r0, #0x15
    lsrs r0, r0, #0x15
    adds r2, r5, r0
    adds r2, r2, r6
    strh r1, [r2]
@ end

@ pattern SPECIAL_TIMER pattern thumb SPECIAL_TIMER
    push {r1, r2, r3, r4, r5, lr}
    ldr r5, [pc, #0] @ mask=literal
    ldr r0, [r5, #4]
    cmp r0, #0
    beq #74
    movs r0, #0xc
    blx #0 @ mask=target
    movs r4, #0
    cmp r0, #0
@ anchor
    beq #60
    movs r2, #2
    strb r2, [r0, #3]
    movs r2, #0x11
    strb r2, [r0, #1]
    movs r2, #0x33
    strb r4, [r0, #2]
    strb r2, [r0]
    movs r2, #1
    strb r2, [r0, #4]
    movs r2, #8
    strb r2, [r0, #5]
    ldr r2, [r5, #4]
    adds r1, r0, #4
    lsrs r3, r2, #8
    strb r3, [r0, #6]
    strb r2, [r0, #7]
    strb r4, [r0, #8]
    strb r4, [r1, #5]
    strb r4, [r1, #6]
    mov r2, r0
    mov r3, sp
    strb r4, [r1, #7]
    movs r1, #0xc
    movs r0, #0
    stm r3!, {r0, r1, r2}
    mov r2, r0
    mov r1, r0
    ldr r0, [pc, #0] @ mask=literal
    movs r3, #2
    bl #0 @ mask=target
    str r4, [r5, #4]
    pop {r1, r2, r3, r4, r5, pc}
@ end

@ pattern LCD_UPDATE pattern thumb LCD_UPDATE
    lsls r0, r1, #2
    ldr r1, [pc, #0] @ mask=literal
    push {r4, lr}
@ anchor
    subs r1, #8
    adds r0, r0, r1
    subs r0, #0x40
    ldr r0, [r0, #0x3c]
    adds r0, r0, #1
    bne #2
    blx #0 @ mask=target
    pop {r4, pc}
@ end

@ pattern UI_REFRESH pattern thumb UI_REFRESH
    push {r0, r1, r2, r3, r4, r5, r6, r7, lr}
    sub sp, #0x14
    mov r6, r0
    movs r0, #0xff
    ldr r5, [sp, #0x40]
    ldr r4, [sp, #0x38]
    adds r0, #0x12
    mov r7, r1
    blx #0 @ mask=target
    mov r3, sp
    ldr r1, [pc, #0] @ mask=literal
@ anchor
    strh r6, [r3, #0xc]
    strh r7, [r3, #0xe]
    ldr r0, [sp, #0x1c]
    strh r0, [r3, #0x10]
    ldr r0, [sp, #0x20]
    strh r0, [r3, #0x12]
    movs r0, r4
    bne #4
    ldr r0, [r1, #4]
    adds r0, #0x80
    ldr r0, [r0, #0x18]
    mov r6, r0
    ldr r0, [r1, #4]
    ldr r0, [r0, #0x10]
    lsls r1, r0, #0x1c
    lsrs r1, r1, #0x1e
    bne #42
    lsls r0, r0, #0x1e
    bmi #38
    ldr r2, [sp, #0x3c]
    mov r3, r5
    add r1, sp, #4
    add r0, sp, #0xc
    bl #0 @ mask=target
    cmp r0, #0
    beq #22
    cmp r4, #0
    beq #2
    movs r3, #1
    b #0
    movs r3, #0
    add r2, sp, #4
    add r1, sp, #0xc
    mov r0, r6
    bl #0 @ mask=target
    cmp r0, #0
    bne #6
    movs r0, #0xff
    adds r0, #0x12
    blx #0 @ mask=target
    b #0 @ mask=target
@ end

@ pattern UI_COPY pattern thumb UI_COPY
    push {r0, r1, r2, r3, r4, r5, r6, r7, lr}
    sub sp, #0x14
@ anchor
    mov r4, r2
    mov r6, r1
    movs r1, #0xe8
    ldr r5, [pc, #0] @ mask=literal
    ldr r0, [r5, #4]
    ldrb r1, [r1, r0]
    cmp r1, #0
    beq #92
    ldr r0, [r0, #0x10]
    movs r7, #2
    lsls r1, r0, #0x1c
    lsrs r1, r1, #0x1e
    bne #68
    lsls r0, r0, #0x1e
    bmi #64
    cmp r3, #0
    mov r0, r7
    beq #0
    movs r0, #0
    bl #0 @ mask=target
    ldr r0, [r5, #4]
    ldr r1, [r0, #0x10]
    lsls r2, r1, #0x1c
    lsrs r2, r2, #0x1e
    bne #42
    lsls r1, r1, #0x1e
    bmi #38
    ldrh r2, [r0, #0xe]
    movs r1, #8
    str r2, [sp]
    movs r2, #0xa
    ldrh r3, [r0, #0xc]
    ldrsh r2, [r0, r2]
    ldrsh r1, [r0, r1]
    movs r0, #0
    bl #0 @ mask=target
    ldr r0, [r5, #4]
    ldr r0, [r0, #0x10]
    lsls r1, r0, #0x1c
    lsrs r1, r1, #0x1e
    bne #8
    lsls r0, r0, #0x1e
    bmi #4
    movs r0, #3
    bl #0 @ mask=target
    ldr r0, [r5, #4]
    adds r0, #0xe0
    ldrb r1, [r0, #8]
    cmp r1, #1
    beq #0
    movs r7, #0
    strb r7, [r0, #8]
    ldr r0, [pc, #0] @ mask=literal
    ldrh r1, [r4]
    ldr r2, [r0, #4]
    mov r0, r2
    adds r0, #0xa0
    mov r3, r2
    ldrh r5, [r0, #8]
    ldrh r7, [r0, #0xa]
    strh r1, [r0, #8]
    ldrh r1, [r4, #2]
    movs r2, #2
    strh r1, [r0, #0xa]
    movs r1, #0
    ldrsh r2, [r4, r2]
    ldrsh r1, [r4, r1]
    ldrh r0, [r4, #6]
    str r2, [sp, #0x10]
    str r1, [sp, #0xc]
    str r0, [sp, #8]
    movs r1, #2
    ldrh r2, [r4, #4]
    ldrsh r1, [r6, r1]
    movs r0, #0
    str r2, [sp, #4]
    str r1, [sp]
    ldrsh r0, [r6, r0]
    movs r2, #0x94
    ldr r1, [r2, r3]
    mov r6, r0
    mov r2, r3
    ldr r0, [sp, #0x14]
    adds r2, #0x9c
    mov r3, r6
    blx #0 @ mask=target
    ldr r0, [pc, #0] @ mask=literal
    ldr r0, [r0, #4]
    mov r2, r0
    adds r2, #0xa0
    mov r1, r0
    adds r1, #0xe0
    strh r5, [r2, #8]
    strh r7, [r2, #0xa]
    ldrb r2, [r1, #9]
    cmp r2, #0
    beq #70
    adds r0, #0x80
    movs r2, #0
    ldr r1, [r0, #4]
    ldrsh r2, [r4, r2]
    cmp r1, r2
    blt #0
    mov r1, r2
    str r1, [r0, #4]
    movs r3, #2
    ldrh r5, [r4, #6]
    ldrsh r3, [r4, r3]
    ldr r2, [r0, #8]
    ldr r1, [r0, #0x10]
    adds r3, r3, r5
    adds r1, r2, r1
    cmp r1, r3
    bhs #0
    mov r1, r3
    movs r3, #2
    str r1, [r0, #0x10]
    ldrsh r3, [r4, r3]
    cmp r2, r3
    blt #0
    mov r2, r3
    str r2, [r0, #8]
    ldrh r4, [r4, #4]
    ldr r3, [r0, #0xc]
    cmp r3, r4
    bhs #0
    mov r3, r4
    subs r1, r1, r2
    str r3, [r0, #0xc]
    str r1, [r0, #0x10]
    movs r0, #0
    add sp, #0x24
    pop {r4, r5, r6, r7, pc}
    movs r2, #1
    strb r2, [r1, #9]
    movs r1, #0
    adds r0, #0x80
    ldrsh r1, [r4, r1]
    str r1, [r0, #4]
    movs r1, #2
    ldrsh r1, [r4, r1]
    str r1, [r0, #8]
    ldrh r1, [r4, #4]
    str r1, [r0, #0xc]
    ldrh r1, [r4, #6]
    str r1, [r0, #0x10]
    movs r0, #0xff
    adds r0, #0x12
    blx #0 @ mask=target
    bl #0 @ mask=target
    movs r0, #1
    b #-48
@ end

@ pattern UI_SIGNAL pattern thumb UI_SIGNAL
@ anchor
    movs r1, #0
    movs r0, #0x30
    push {r4, lr}
    blx #0 @ mask=target
    pop {r4, pc}
@ end
