@ SPDX-License-Identifier: MIT
@ RM-813 VM executable-page allocation and paired kernel release contracts.
@ Relocated calls and literal operands are checked by Rm813ExecutableMemory.

@ pattern CODE_PAGES pattern thumb CODE_PAGES
    mov r0, r4
    adds r0, #8
@ anchor
    asrs r7, r0, #0xc
    adds r7, r7, #1
    lsls r0, r7, #0xc
    str r0, [sp, #0x18]
    bl #0 @ mask=target
    ldr r0, [sp, #0x18]
    blx #0 @ mask=target
    str r0, [sp, #0x14]
    bl #0 @ mask=target
    ldr r0, [sp, #0x14]
    cmp r0, #0
    beq #0 @ mask=target
    movs r1, #1
    movs r2, #0
    str r1, [sp, #8]
    str r1, [sp, #0xc]
    movs r1, #8
    str r2, [sp, #4]
    str r2, [sp, #0x10]
    str r1, [sp]
    movs r2, #3
    ldr r1, [sp, #0x18]
    ldr r0, [sp, #0x14]
    mov r3, r2
    blx #0 @ mask=target
    ldr r1, [sp, #0x18]
    ldr r0, [sp, #0x14]
    blx #0 @ mask=target
@ end

@ pattern ALLOCATE pattern thumb ALLOCATE
    ldr r1, [pc, #0] @ mask=literal
    push {r3, r4, r5, r6, r7, lr}
    cmp r0, r1
    bhs #44
@ anchor
    movs r6, #1
    movs r4, #0
    lsls r6, r6, #0xc
    b #0
    adds r4, r4, #1
    mov r1, r6
    lsls r1, r4
    cmp r1, r0
    blo #-12
    ldr r2, [pc, #0] @ mask=literal
    mov r5, r4
    ldr r1, [r2]
    b #0
    adds r4, r4, #1
    lsls r3, r4, #2
    adds r3, r3, r2
    ldr r3, [r3, #4]
    adds r3, r3, #1
    bne #2
    cmp r1, r4
    bhs #-18
    cmp r1, r4
    bhs #12
    mov r2, r0
    movs r0, #0xef
    adr r1, #0 @ mask=literal
    bl #0 @ mask=target
    movs r0, #0
    pop {r3, r4, r5, r6, r7, pc}
    lsls r0, r4, #2
    adds r0, r0, r2
    ldr r7, [r0, #4]
    ldr r1, [r7]
    str r1, [r0, #4]
    b #14
    subs r0, r4, #1
    mov r1, r6
    lsls r1, r0
    adds r0, r1, r7
    subs r1, r4, #1
    bl #0 @ mask=target
    subs r4, r4, #1
    cmp r5, r4
    bne #-22
    mov r4, r6
    lsls r4, r5
    movs r2, #1
    mov r1, r4
    mov r0, r7
    bl #0 @ mask=target
    cmp r4, r6
    mov r1, r6
    bhs #0
    mov r1, r4
    movs r2, #0x55
    mov r0, r7
    blx #0 @ mask=target
    mov r0, r7
    pop {r3, r4, r5, r6, r7, pc}
@ end

@ pattern FREE pattern thumb FREE
    push {r4, r5, r6, r7, lr}
    mov r4, r0
    sub sp, #0x3c
    ldr r0, [pc, #0] @ mask=literal
    mov r5, r1
    cmp r1, r0
    bhs #20
    ldr r0, [pc, #0] @ mask=literal
@ anchor
    subs r0, #8
    ldr r1, [r0]
    cmp r1, r4
    bhi #10
    ldr r0, [r0, #4]
    adds r2, r4, r5
    cmp r2, r0
    bhi #2
    lsls r0, r4, #0x14
    beq #6
    mov r3, r5
    mov r2, r4
    adr r1, #0 @ mask=literal
    b #84
    ldr r0, [pc, #0] @ mask=literal
    movs r6, #1
    subs r0, #0xc
    lsls r6, r6, #0xc
    ldrb r0, [r0]
    lsls r0, r0, #0x1f
    beq #94
    ldr r0, [pc, #0] @ mask=literal
    movs r1, #0
    ldr r7, [r0]
    b #80
    lsls r0, r1, #2
    adds r0, r0, r3
    ldr r0, [r0, #4]
    b #66
    cmp r4, r0
    blo #8
    mov r3, r6
    lsls r3, r1
    adds r3, r3, r0
    cmp r3, r4
    bhi #34
    cmp r2, r0
    bls #8
    mov r3, r6
    lsls r3, r1
    adds r3, r3, r0
    cmp r2, r3
    blo #20
    cmp r0, r4
    blo #2
    cmp r2, r0
    bhi #12
    mov r3, r6
    lsls r3, r1
    adds r3, r3, r0
    cmp r3, r4
    bls #18
    cmp r3, r2
    bhs #14
    ldr r1, [pc, #0] @ mask=literal
    mov r3, r5
    mov r2, r4
    movs r0, #0xef
    bl #0 @ mask=target
    add sp, #0x3c
    pop {r4, r5, r6, r7, pc}
    ldr r0, [r0]
    adds r3, r0, #1
    bne #-74
    adds r1, r1, #1
    ldr r3, [pc, #0] @ mask=literal
    cmp r7, r1
    bhi #-90
    bl #0 @ mask=target
    mov r7, r0
    bl #0 @ mask=target
    movs r2, #0
    movs r1, #1
    mov r3, r0
    str r1, [sp, #0x34]
    str r2, [sp, #0x38]
    movs r0, #0xd
    str r0, [sp, #0x30]
    movs r1, #6
    str r2, [sp, #0x2c]
    movs r0, #1
    str r1, [sp, #0x28]
    str r0, [sp, #0x24]
    movs r2, #8
    movs r1, #0
    str r2, [sp, #0x20]
    str r1, [sp, #0x1c]
    movs r0, #5
    movs r1, #0xa
    str r3, [sp, #0xc]
    mov r3, sp
    str r0, [sp, #0x18]
    str r1, [sp, #0x10]
    movs r2, #0xb
    movs r1, #4
    movs r0, #7
    str r7, [sp, #0x14]
    stm r3!, {r0, r1, r2}
    movs r2, #3
    movs r3, #0
    mov r1, r5
    mov r0, r4
    bl #0 @ mask=target
    movs r1, #0
    b #0
    adds r1, r1, #1
    mov r0, r6
    lsls r0, r1
    cmp r0, r5
    blo #-12
    ldr r0, [pc, #0] @ mask=literal
    ldr r0, [r0]
    cmp r0, r1
    blo #-118
    mov r0, r4
    bl #0 @ mask=target
    b #-126
@ end

@ pattern ATTRIBUTES pattern thumb ATTRIBUTES
@ anchor
    push {r0, r1, r2, r3}
    push {r4, lr}
    add r2, sp, #0x10
    ldr r1, [sp, #0xc]
    bl #0 @ mask=target
    pop {r4}
    pop {r3}
    add sp, #0x10
    bx r3
@ end

@ pattern IRQ_LOCK pattern thumb IRQ_LOCK
    ldr r1, [pc, #0] @ mask=literal
@ anchor
    movs r0, #1
    push {r4, lr}
    str r0, [r1, #8]
    blx #0 @ mask=target
    pop {r4, pc}
@ end

@ pattern IRQ_UNLOCK pattern thumb IRQ_UNLOCK
    ldr r1, [pc, #0] @ mask=literal
@ anchor
    movs r0, #1
    push {r4, lr}
    str r0, [r1, #0xc]
    blx #0 @ mask=target
    pop {r4, pc}
@ end
