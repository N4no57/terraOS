[bits 64]
global syscall_stub

extern syscall_handler
extern syscall_stack


; ABI is 
; DI, SI, DX, R10, R8, R9
; RCX = return
; R11 = RFlags
; RAX = syscall no
syscall_stub:
    mov [user_stack], rsp
    mov [user_base], rbp
    mov [user_flags], r11
    mov [user_return_addr], rcx
    mov rsp, [syscall_stack]
    mov rbp, rsp

    sub rsp, 16 ; keep stack 0x10 byte aligned
    
    mov [rsp], r9 ; arg 5
    mov r9, r8    ; arg 4    
    mov r8, r10   ; arg 3
    mov rcx, rdx  ; arg 2
    mov rdx, rsi  ; arg 1
    mov rsi, rdi  ; arg 0
    mov rdi, rax  ; syscall

    call syscall_handler

    mov rsp, [user_stack]
    mov rbp, [user_base]
    mov r11, [user_flags]
    mov rcx, [user_return_addr]

    o64 sysret

user_stack:
    dq 0
user_base:
    dq 0
user_flags:
    dq 0
user_return_addr:
    dq 0
