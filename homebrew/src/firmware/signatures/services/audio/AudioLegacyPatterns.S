@ SPDX-License-Identifier: MIT
@ PCM streaming and audio service ABI contracts.

@ SendToServer deletes the owned message if no server is registered.
@ pattern SEND recipe thumb send
    push {r4, r5, r6, lr}
    adds r6, r1, #0
    adds r4, r0, #0
    adds r5, r2, #0
    bl #0 @ mask=target
    cmp r0, #0
@ anchor
    beq #12
    lsls r2, r4, #0x18
    lsrs r2, r2, #0x18
    adds r3, r5, #0
    adds r1, r6, #0
    bl #0 @ mask=target
    pop {r4, r5, r6, pc}
    adds r0, r5, #0
    bl #0 @ mask=target
    movs r0, #5
    mvns r0, r0
    pop {r4, r5, r6, pc}
@ end
