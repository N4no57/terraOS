int main();

int test = 0;

__attribute__((naked))
void _start(void) {
    // do some funky stuff or sum idk
    
    main();

    // terminate

    while (1) {}
}

int main() {
    asm("syscall");
}
