@ SPDX-License-Identifier: MIT
@ Instruction signatures for Rm217Memory.
@ Calls and literal operands are decoded and validated by the Java resolver.

@ Force recipe allocation before entering a forged Java memory view.
@ Boot range walker: accepts only intervals contained in a zero-terminated ROM range table.
@ pattern RANGE recipe thumb RANGE
@ anchor
    push {r4, r5, r6, lr}
    adds r4, r0, #0
    adds r5, r1, #0
    bl #0 @ mask=target
    lsls r0, r0, #0x1f
    beq #24
    ldr r0, [pc, #0] @ mask=literal
    adds r2, r4, r5
    b #24
    cmp r1, r4
    bhi #4
    ldr r3, [r0, #4]
    cmp r3, r4
    bhi #8
    cmp r2, r1
    blo #8
    ldr r1, [r0, #4]
    cmp r2, r1
    bhs #2
    movs r0, #1
    pop {r4, r5, r6, pc}
    adds r0, #8
    ldr r1, [r0]
    cmp r1, #0
    bne #-34
    movs r0, #0
    pop {r4, r5, r6, pc}
@ end
