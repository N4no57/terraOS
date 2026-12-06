#ifndef PROCESS_H
#define PROCESS_H

#include "utils.h"
#include "vmm.h"
#include "filesystem/file_descriptor.h"

struct regs {
    u64 rax;
    u64 rbx;
    u64 rcx;
    u64 rdx;
    u64 rsi;
    u64 rdi;
    u64 rsp;
    u64 rbp;
    u64 r8;
    u64 r9;
    u64 r10;
    u64 r11;
    u64 r12;
    u64 r13;
    u64 r14;
    u64 r15;
};

struct task {
    address_space_t space;
    struct regs regs;
    u32 pid;
    u8 state;
    fd_table fds;
};

#endif // PROCESS_H