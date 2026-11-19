/* SPDX-License-Identifier: MIT */
.syntax unified
.arm
.section .text.entry,"ax",%progbits
.global search_entry, search_request
.type search_entry,%function
search_entry:
    push {r4, lr}
    ldr r0, search_request
    bl search_scan
    pop {r4, pc}
search_request:
    .word 0
.size search_entry, .-search_entry
