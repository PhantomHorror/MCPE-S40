@ SPDX-License-Identifier: MIT
@ Instruction signatures for BatteryBindings.
@ Calls and literal operands are decoded and validated by the Java resolver.

@ Converts the stored charge estimate into capacity using the same nominal-capacity getter twice.
@ pattern BATTERY_CAPACITY recipe thumb battery_capacity
    ldr r0, [pc, #0] @ mask=literal
@ anchor
    push {r4, lr}
    ldr r0, [r0]
    movs r1, #0x3c
    subs r0, r0, #1
    lsls r0, r0, #1
    blx #0 @ mask=target
@ end
