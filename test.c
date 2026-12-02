int main();

int test = 0;

__attribute__((naked))
void _start(void) {
    // do some funky stuff or sum idk
    __asm__ ("mov %rsp, %rbp");
    
    main();

    // terminate

    asm ("mov $0, %%rax" ::: "%rax"); // sys_exit
    asm ("syscall");
}

char message[] = "Hi from userland!";

int main() {
    asm ("mov $1, %%rax" ::: "%rax"); // sys_write
    asm ("mov $1, %%rdi" ::: "%rdi");
    asm (
        "mov %0, %%rsi\n\t" // buf
        "mov %1, %%rdx\n\t" // size
        : 
        : "g"(message), "g"(18)
        : "%rsi", "%rdx"
    );
    asm("syscall");
}
