[bits 64]
global syscall_stub

extern syscall_handler
extern syscall_stack


; ABI is 
; DI, SI, DX, R10, R8, R9
; RCX = return
; R11 = RFlags
syscall_stub:
    mov [user_stack], rsp
    mov [user_base], rbp
    mov [user_flags], r11
    mov [user_return_addr], rcx
    mov rsp, syscall_stack

    mov rcx, r10

    call syscall_handler

    mov rsp, [user_stack]
    mov rbp, [user_base]
    mov r11, [user_flags]
    mov rcx, [user_return_addr]

    sysret

user_stack:
    dq 0
user_base:
    dq 0
user_flags:
    dq 0
user_return_addr:
    dq 0
