int main();

int test = 0;

__attribute__((naked))
void _start(void) {
    // do some funky stuff or sum idk
    __asm__ ("mov %rsp, %rbp");
    
    main();

    // terminate

    asm (
        "mov $0, %%rax\n\t"
        "syscall\n\t"
        ::: "%rax"
    ); // sys_exit
}

char message[] = "Hi from userland!";

int main() {
    asm (
        "mov $3, %%rax\n\t" // sys_open
        "mov %0, %%rdi\n\t" // filename
        "mov %1, %%rsi\n\t" // flags
        "mov %2, %%rdx\n\t" // mode
        "syscall\n\t"
        : 
        : "g"(message), "g"(10), "g"(20)
        : "%rax", "%rdi", "%rsi", "%rdx"
    );
}
