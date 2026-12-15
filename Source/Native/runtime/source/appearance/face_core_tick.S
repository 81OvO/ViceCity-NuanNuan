/* SPDX-License-Identifier: GPL-3.0-or-later
 * GAME_INPUT_RVA is the x64 INPUT_DISPATCH site in layout/game_layout.h.
 * Observe before the native prologue. Leave the caller's return address,
 * shadow space and any stack arguments untouched. Avoid assuming a C
 * prototype or return convention for the input handler. */
.text
.globl face_core_input
.def face_core_input; .scl 2; .type 32; .endef
.seh_proc face_core_input
face_core_input:
    subq $136, %rsp
    .seh_stackalloc 136
    .seh_endprologue
    movq %rcx, 32(%rsp)
    movq %rdx, 40(%rsp)
    movq %r8,  48(%rsp)
    movq %r9,  56(%rsp)
    movdqu %xmm0, 64(%rsp)
    movdqu %xmm1, 80(%rsp)
    movdqu %xmm2, 96(%rsp)
    movdqu %xmm3, 112(%rsp)
    call face_core_tick
    movdqu 64(%rsp), %xmm0
    movdqu 80(%rsp), %xmm1
    movdqu 96(%rsp), %xmm2
    movdqu 112(%rsp), %xmm3
    movq 32(%rsp), %rcx
    movq 40(%rsp), %rdx
    movq 48(%rsp), %r8
    movq 56(%rsp), %r9
    addq $136, %rsp
    jmpq *face_core_input_original(%rip)
.seh_endproc
