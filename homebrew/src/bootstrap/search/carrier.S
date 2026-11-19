/* SPDX-License-Identifier: MIT */
/* Each cell is two Thumb instructions inside one Java lookupswitch key.
 * The generator places labels at the compiler's actual key offsets. Branches
 * skip JVM headers/offsets. Adjacent trampolines keep conditional branches in
 * Thumb-1 range. The two request LDRs read a patched, data-only switch offset.
 * No instruction is modified after the VM loads/synchronizes this method.
 */
.syntax unified
.thumb
@ cell scan_entry
scan_entry:
    push {r4-r7, lr}
    b scan_request
@ cell scan_request
scan_request:
    ldr r0, [pc, #0]
    b scan_start
@ cell scan_start
scan_start:
    ldr r1, [r0]
    b scan_length
@ cell scan_length
scan_length:
    ldr r2, [r0, #4]
    b scan_end
@ cell scan_end
scan_end:
    adds r2, r1, r2
    b scan_needle
@ cell scan_needle
scan_needle:
    ldr r3, [r0, #8]
    b scan_mask
@ cell scan_mask
scan_mask:
    ldr r4, [r0, #12]
    b scan_wanted
@ cell scan_wanted
scan_wanted:
    ands r3, r4
    b scan_first
@ cell scan_first
scan_first:
    movs r5, #0
    b scan_count
@ cell scan_count
scan_count:
    movs r6, #0
    b scan_test
@ cell scan_test
scan_test:
    cmp r1, r2
    b scan_empty
@ cell scan_empty
scan_empty:
    bhs scan_done_jump
    b scan_load
@ cell scan_done_jump
scan_done_jump:
    b scan_done_first
    b scan_done_first
@ cell scan_load
scan_load:
    ldr r7, [r1]
    b scan_masked
@ cell scan_masked
scan_masked:
    ands r7, r4
    b scan_compare
@ cell scan_compare
scan_compare:
    cmp r7, r3
    b scan_unequal
@ cell scan_unequal
scan_unequal:
    bne scan_advance_jump
    b scan_second
@ cell scan_advance_jump
scan_advance_jump:
    b scan_advance
    b scan_advance
@ cell scan_second
scan_second:
    ldr r7, [r1, #4]
    b scan_second_mask
@ cell scan_second_mask
scan_second_mask:
    ldr r5, [r0, #28]
    b scan_second_masked
@ cell scan_second_masked
scan_second_masked:
    ands r7, r5
    b scan_second_needle
@ cell scan_second_needle
scan_second_needle:
    ldr r5, [r0, #24]
    b scan_second_compare
@ cell scan_second_compare
scan_second_compare:
    cmp r7, r5
    b scan_second_unequal
@ cell scan_second_unequal
scan_second_unequal:
    bne scan_second_jump
    b scan_seen
@ cell scan_second_jump
scan_second_jump:
    movs r5, #0
    b scan_advance
@ cell scan_seen
scan_seen:
    cmp r6, #0
    b scan_not_first
@ cell scan_not_first
scan_not_first:
    bne scan_count_jump
    b scan_remember
@ cell scan_count_jump
scan_count_jump:
    b scan_increment
    b scan_increment
@ cell scan_remember
scan_remember:
    movs r5, r1
    b scan_increment
@ cell scan_increment
scan_increment:
    adds r6, #1
    b scan_done_first
@ cell scan_advance
scan_advance:
    adds r1, #4
    b scan_test
@ cell scan_done_first
scan_done_first:
    str r5, [r0, #16]
    b scan_done_count
@ cell scan_done_count
scan_done_count:
    str r6, [r0, #20]
    b scan_return
@ cell scan_return
scan_return:
    pop {r4-r7, pc}
    b scan_return

/* Synchronize a newly populated PIC scanner through the discovered cache API.
 * Request words are (start, byte length, cache_sync). Preserve native ABI stack
 * alignment across BLX; this entry never relies on KNI argument extraction.
 */
@ cell cache_entry
cache_entry:
    push {r4, lr}
    b cache_request
@ cell cache_request
cache_request:
    ldr r2, [pc, #0]
    b cache_start
@ cell cache_start
cache_start:
    ldr r0, [r2]
    b cache_length
@ cell cache_length
cache_length:
    ldr r1, [r2, #4]
    b cache_function
@ cell cache_function
cache_function:
    ldr r3, [r2, #8]
    b cache_call
@ cell cache_call
cache_call:
    blx r3
    b cache_return
@ cell cache_return
cache_return:
    pop {r4, pc}
    b cache_return
