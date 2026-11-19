/* SPDX-License-Identifier: MIT */
/* Immutable KVM bytecode cells execute after the resident loader returns.
 * Read every callback before releasing the page containing its service table.
 * r0=page, r1=page bytes, r2=loader services; preserve the caller's registers.
 */
.syntax unified
.thumb
#include "native_protocol.h"
@ cell release_entry
release_entry:
    push {r4-r7, lr}
    b release_align
@ cell release_align
release_align:
    sub sp, #4
    b release_page
@ cell release_page
release_page:
    movs r4, r0
    b release_size
@ cell release_size
release_size:
    movs r5, r1
    b release_free
@ cell release_free
release_free:
    ldr r6, [r2, #FW_WORD_OFFSET(FW_LOADER_API_EXEC_FREE)]
    b release_unlock
@ cell release_unlock
release_unlock:
    ldr r7, [r2, #FW_WORD_OFFSET(FW_LOADER_API_EXEC_IRQ_UNLOCK)]
    b release_lock
@ cell release_lock
release_lock:
    ldr r3, [r2, #FW_WORD_OFFSET(FW_LOADER_API_EXEC_IRQ_LOCK)]
    b release_locked
@ cell release_locked
release_locked:
    blx r3
    b release_arg0
@ cell release_arg0
release_arg0:
    movs r0, r4
    b release_arg1
@ cell release_arg1
release_arg1:
    movs r1, r5
    b release_call
@ cell release_call
release_call:
    blx r6
    b release_unlocked
@ cell release_unlocked
release_unlocked:
    blx r7
    b release_unalign
@ cell release_unalign
release_unalign:
    add sp, #4
    b release_return
@ cell release_return
release_return:
    pop {r4-r7, pc}
    b release_return
