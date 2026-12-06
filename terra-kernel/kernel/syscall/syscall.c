#include "../headers/utils.h"
#include "../headers/vmm.h"
#include "../headers/kheap.h"
#include "../headers/process.h"

extern address_space_t kernel_space;

// time to do actual syscalls
#define SYS_EXIT    0
#define SYS_WRITE   1
#define SYS_READ    2
#define SYS_OPEN    3
#define SYS_CLOSE   4

void sys_exit();
int sys_open(const char *filename, int flags, u64 mode);
void sys_read(int fd, void *buf, size_t count);
void sys_write(int fd, const void *buf, size_t count);
void sys_close(int fd);

u64 syscall_stack = 0;

u64 syscall_handler(u64 syscall, u64 arg_0, u64 arg_1, u64 arg_2, u64 arg_3, u64 arg_4, u64 arg_5) {
    u64 retval = 0;

    switch (syscall) {
        case SYS_EXIT:
            sys_exit();
            break;
        case SYS_READ:
            sys_read(arg_0, (void *)arg_1, arg_2);
            break;
        case SYS_WRITE:
            sys_write(arg_0, (void *)arg_1, arg_2);
            break;
        case SYS_OPEN:
            retval = (u64)sys_open((void *)arg_0, arg_1, arg_2);
            break;
        case SYS_CLOSE:
            sys_close(arg_0);
            break;
        default:
            break;
    }

    return retval;
}

void sys_exit() {
    while (1) {
        __asm__ volatile ("hlt");
    }
}

extern struct task *testing; // !TESTING PURPOSES ONLY!!!

int sys_open(const char *filename, int flags, u64 mode) {
    //! THIS IS FOR TESTING PURPOSES!!!!!
    fd_table *fdt = &testing->fds;

    // normal execution
    // the order is:
    // inode -> file -> descriptor

    // the file table is checked for if there is an open file with the same flags/mode

    return fd_add(fdt, 0);
}

void sys_read(int fd, void *buf, size_t count) {

}

void sys_write(int fd, const void *buf, size_t count) {
    // its gonna do fuck all so if its anything but 1 then we fucked
    if (fd != 1) {
        while (1) {
            __asm__ volatile ("hlt");
        }
    }

    char *b = (char *)buf;

    for (size_t i = 0; i < count; i++) {
        VGA_MEMORY[i] = 0x0F00 | b[i];
    }

    return;
}

void sys_close(int fd) {

}

extern void syscall_stub();

void enable_syscall() {
    // enable syscall and sysret
    u64 IA32_EFER_VAL = read_msr(IA32_EFER);
    IA32_EFER_VAL |= 1;
    write_msr(IA32_EFER, IA32_EFER_VAL);

    // set syscall segments
    u64 STAR_MSR_VAL = ((u64)KERNEL_CS << 32ull) | ((u64)KERNEL_DS << 48ull) | 0;
    write_msr(STAR_MSR, STAR_MSR_VAL);

    // set syscall subroutine address
    u64 LSTAR_MSR_VAL = (u64)&syscall_stub;
    write_msr(LSTAR_MSR, LSTAR_MSR_VAL);

    // set flags reg mask to 0
    u64 SFMASK_MSR_VAL = 0;
    write_msr(SFMASK_MSR, SFMASK_MSR_VAL);
}

void syscall_init() {
    enable_syscall();

    vm_region_t *syscall_stack_region = kalloc(sizeof(vm_region_t));
    *syscall_stack_region = (vm_region_t){
        .base = kernel_space.regions->base + kernel_space.regions->size,
        .size = 0x4000,
        .flags = 0x3,
    };

    vm_alloc(&kernel_space, syscall_stack_region);
    vm_map_region(&kernel_space, syscall_stack_region);

    syscall_stack = syscall_stack_region->base;
}
