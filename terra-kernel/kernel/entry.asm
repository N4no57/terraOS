section .stack
align 16

kernel_stack_bottom:
    resb 0x4000
kernel_stack_top:

section .kernel_enter
global kernel_entry
extern kernel_main

kernel_entry:
    cli

    lea rsp, [rel kernel_stack_top]
    and rsp, -16

    xor rbp, rbp

    call kernel_main

hang:
    cli
    hlt
    jmp hang