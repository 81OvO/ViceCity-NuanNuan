#include "render_lifetime.h"
.text
.globl mandy_render_retired
.def mandy_render_retired; .scl 2; .type 32; .endef
/* On the final release path RSI holds the render. Its native resources have
   been retired, but the title has not yet returned the object to its pool.
   This notification takes no locks, calls no engine code and touches only the
   mod's pointer array. Nonfinal releases branch past this site. */
mandy_render_retired:
    /* The native frame still has its outgoing arguments area. Preserve the
       registers used by the observer without changing the native stack. */
    movq %rcx, 0(%rsp)
    movq %rdx, 8(%rsp)
    movq %r8, 16(%rsp)
    movq %r9, 24(%rsp)
    movq %rax, %r9
    leaq mandy_render_slots(%rip), %rdx
    leaq (8*MANDY_DISPLAY_SLOTS)(%rdx), %r8
    movl $MANDY_RETIRED_SLOT, %ecx
.Lslot:
    cmpq %rsi, (%rdx)
    jne .Lnext
    movq %rsi, %rax
    lock cmpxchgq %rcx, (%rdx)
.Lnext:
    addq $8, %rdx
    cmpq %r8, %rdx
    jne .Lslot
    movq %r9, %rax
    movq 0(%rsp), %rcx
    movq 8(%rsp), %rdx
    movq 16(%rsp), %r8
    movq 24(%rsp), %r9
    jmpq *mandy_render_retire_resume(%rip)
