.text
.globl mandy_appearance_timer
.def mandy_appearance_timer; .scl 2; .type 32; .endef
.seh_proc mandy_appearance_timer
mandy_appearance_timer:
    subq $72, %rsp
    .seh_stackalloc 72
    .seh_endprologue
    movq %rcx, 32(%rsp)
    movq %rdx, 40(%rsp)
    movq %r8, 48(%rsp)
    movq %r9, 56(%rsp)
    movq (%rcx), %rcx
    call mandy_appearance_poll
    movq 32(%rsp), %rcx
    movq 40(%rsp), %rdx
    movq 48(%rsp), %r8
    movq 56(%rsp), %r9
    addq $72, %rsp
    jmpq *mandy_timer_original(%rip)
.seh_endproc

/* The payload returns the previous model id in EDX and success in EAX.
   Forward the NPC case without translating that private return convention. */
.globl mandy_redirect_npc_model
.def mandy_redirect_npc_model; .scl 2; .type 32; .endef
mandy_redirect_npc_model:
    movabsq $0xfbf1dae41545b75d, %rax
    cmpq %rax, %rcx
    je .Lkeep_player_model
    movabsq $0x6b13b6b43f959856, %rax
    cmpq %rax, %rcx
    je .Lkeep_player_model
    jmpq *mandy_redirect_original(%rip)
.Lkeep_player_model:
    xorl %eax, %eax
    xorl %edx, %edx
    retq
