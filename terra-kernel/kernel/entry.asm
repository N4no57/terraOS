section .bss
align 16

kernel_stack_bottom:
    resb 0x4000
kernel_stack_top:

section .kernel_enter
global kernel_entry
extern kernel_main
extern __bss_start
extern __bss_end

kernel_entry:
    cli

    lea rsp, [rel kernel_stack_top]
    and rsp, -16

    xor rbp, rbp

    mov rbx, rdi

    ; zero bss
    mov rax, __bss_end
    sub rax, __bss_start ; size of bss

    mov rdi, __bss_start ; start
    mov rcx, rax
    xor rax, rax
    rep stosb

    mov rdi, rbx

    call kernel_main

hang:
    cli
    hlt
    jmp hang