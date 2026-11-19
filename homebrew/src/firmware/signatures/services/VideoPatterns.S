@ SPDX-License-Identifier: MIT
@ Remaining timer, queue and Java event ABI checks for VideoBindings.

@ OS timer start preserves the timer ID and checks processor mode before table access.
@ pattern TIMER_START recipe thumb timer_start
@ anchor
    push {r0, r1, r4, r5, r6, r7, lr}
    movs r7, r0
    sub sp, #0x14
    blx #0 @ mask=target
    lsls r0, r0, #0x1b
    lsrs r0, r0, #0x1b
    cmp r0, #0x11
    bne #2
    bl #0 @ mask=target
    ldr r0, [pc, #0] @ mask=literal
    movs r2, #1
    lsls r2, r2, #0xb
    adds r2, r0, r2
    str r2, [sp, #0x10]
@ end

@ OS timer stop has the matching mode check and exposes the supported timer-count bound.
@ pattern TIMER_STOP recipe thumb timer_stop
@ anchor
    push {r1, r2, r3, r4, r5, r6, r7, lr}
    movs r6, r0
    movs r7, #0
    blx #0 @ mask=target
    lsls r0, r0, #0x1b
    lsrs r0, r0, #0x1b
    cmp r0, #0x11
    bne #2
    bl #0 @ mask=target
    ldr r0, [pc, #0] @ mask=literal
    movs r2, #1
    lsls r2, r2, #0xb
    adds r2, r0, r2
    str r2, [sp, #8]
    movs r2, #1
    movs r1, #0xff
    lsls r2, r2, #0xc
    adds r1, #0x28
@ end

@ Timer records have stride 28; the state byte is at record+18 after a 20-byte table prefix.
@ pattern TIMER_TABLE recipe thumb timer_table
    movs r0, #0x1c
    ldr r1, [pc, #0] @ mask=literal
@ anchor
    muls r0, r6, r0
    adds r1, #0x14
    adds r5, r0, r1
    ldrb r0, [r5, #0x12]
    cmp r0, #1
    beq #122
    cmp r0, #2
    beq #92
    cmp r0, #3
    bne #110
    ldrb r0, [r5, #0x11]
@ end

@ The stopped timer state is value 1 at record+18, matching TIMER_TABLE's state read.
@ pattern TIMER_STOP_STATE recipe thumb timer_stop_state
@ anchor
    movs r0, #1
    strb r0, [r5, #0x12]
    ldr r0, [pc, #0] @ mask=literal
    ldr r0, [r0]
@ end

@ Internal queues use a ROM descriptor pointing to a RAM circular-list tail; zero means empty.
@ pattern CM_DISPATCH recipe thumb cm_dispatch
@ anchor
    push {r0, r1, r4, r5, r6, r7, lr}
    movs r5, r0
    ldr r0, [r0]
    sub sp, #0x44
    str r0, [sp, #0x30]
    blx #0 @ mask=target
@ end

@ Pop follows the circular-list tail, frees the removed node, and clears a single-node queue.
@ pattern CM_POP recipe thumb cm_pop
@ anchor
    push {r4, lr}
    ldr r1, [r0]
    movs r3, r0
    movs r4, #0
    cmp r1, #0
    beq #20
    ldr r0, [r1, #4]
    ldr r2, [r0, #4]
    ldr r4, [r0]
    cmp r2, r0
    beq #2
    str r2, [r1, #4]
    b #2
    movs r1, #0
    str r1, [r3]
    bl #0 @ mask=target
    movs r0, r4
    pop {r4, pc}
@ end

@ Internal processing indexes task contexts by current task, then loads descriptor+16.
@ pattern CM_QUEUE recipe thumb cm_queue
@ anchor
    push {r4, r5, lr}
    sub sp, #0x24
    blx #0 @ mask=target
    ldr r1, [pc, #0] @ mask=literal
    lsls r0, r0, #2
    ldr r5, [r1, r0]
    movs r2, #0x1e
    ldr r1, [r5, #0x10]
    add r0, sp, #4
    blx #0 @ mask=target
@ end

@ The ComMgr dirty flag is bit0 of queue byte60.
@ pattern CM_SUBSCRIPTIONS recipe thumb cm_subscriptions
@ anchor
    ldr r1, [sp, #0x90]
    adds r1, #0x20
    ldrb r0, [r1, #0x1c]
    lsls r2, r0, #0x1f
    beq #218
    lsrs r0, r0, #1
    lsls r0, r0, #1
    strb r0, [r1, #0x1c]
@ end

@ The Java foreground object stores state 3 at byte 20.
@ pattern FOREGROUND recipe thumb foreground
    ldr r0, [pc, #0] @ mask=literal
@ anchor
    ldr r1, [r0, #4]
    cmp r1, #0
    beq #10
    ldr r1, [r1, #0x14]
    movs r0, #1
    lsls r1, r1, #0x18
    lsrs r1, r1, #0x18
    cmp r1, #3
    beq #0
    movs r0, #0
    bx lr
@ end

@ Keyboard messages E104..E106 are decoded into the existing Java event queue.
@ pattern KEYBOARD recipe thumb keyboard
    push {r0, r1, r2, r3, r4, lr}
    ldr r2, [pc, #0] @ mask=literal
@ anchor
    adds r1, r1, r2
    beq #86
    cmp r1, #1
    beq #86
    cmp r1, #2
    bne #76
    movs r2, #3
    ldrb r1, [r0, #8]
    ldrb r3, [r0, #9]
    lsls r1, r1, #8
    orrs r1, r3
    ldrb r3, [r0, #0xa]
    lsls r1, r1, #0x10
    lsls r3, r3, #8
    orrs r1, r3
    ldrb r3, [r0, #0xb]
    orrs r1, r3
    str r1, [sp]
    ldrb r1, [r0, #0xc]
    ldrb r3, [r0, #0xd]
    lsls r1, r1, #8
    orrs r1, r3
    mov r3, sp
    strh r1, [r3, #4]
    ldrb r1, [r0, #0xe]
    ldrb r3, [r0, #0xf]
    lsls r1, r1, #8
    orrs r1, r3
    mov r3, sp
    strh r1, [r3, #6]
    ldrb r1, [r0, #0x10]
    ldrb r3, [r0, #0x11]
    lsls r1, r1, #8
    orrs r1, r3
    mov r3, sp
    strh r1, [r3, #8]
    ldrb r1, [r0, #0x12]
    ldrb r0, [r0, #0x13]
    lsls r1, r1, #8
    orrs r1, r0
    strh r1, [r3, #0xa]
    movs r1, #1
    movs r0, #0
    bl #0 @ mask=target
    pop {r0, r1, r2, r3, r4, pc}
    movs r2, #1
    b #-84
    movs r2, #2
    b #-88
@ end

@ Allocate a two-byte ISI body, set message 1C and send through the Java server object.
@ pattern JAVA_SERVER recipe thumb java_server
    push {r4, lr}
    ldr r4, [pc, #0] @ mask=literal
    movs r0, #2
    bl #0 @ mask=target
@ anchor
    movs r1, #0x1c
    strb r1, [r0, #1]
    movs r2, r0
    movs r1, #0x11
    movs r0, r4
    bl #0 @ mask=target
    pop {r4, pc}
@ end

@ Resource release indexes eight-byte records, increments availability at +4 and reads type at +5.
@ pattern RESOURCE_TABLE recipe thumb resource_table
    ldr r1, [pc, #0] @ mask=literal
@ anchor
    lsls r0, r5, #3
    adds r2, r0, r1
    ldrb r0, [r2, #4]
    adds r0, r0, #1
    lsls r0, r0, #0x18
    lsrs r0, r0, #0x18
    cmp r0, #1
    strb r0, [r2, #4]
    bls #118
    ldrb r0, [r2, #5]
    cmp r0, #1
@ end

@ OS resources use an eight-byte record and UINT32_MAX empty waiter-head sentinel.
@ pattern RESOURCE_HEAD recipe thumb resource_head
@ anchor
    movs r0, #0xff
    strb r0, [r2, #6]
    ldr r1, [r2]
    adds r0, r1, #1
    beq #78
    ldr r0, [r1, #4]
    movs r3, #0
    str r0, [r2]
    subs r5, r3, #1
    str r5, [r1, #4]
    ldr r2, [pc, #0] @ mask=literal
    movs r0, #2
    str r3, [r1]
    strb r0, [r1, #0xd]
@ end
