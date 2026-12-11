int main();

char message[] = "Hi from userland!";

void exit(int error_code) {
    asm volatile (
        "syscall"
        :
        : "a"(0l),
        "D"(error_code)
        : "rcx", "r11", "memory"
    );
}

int fwrite(const int fd, const char *buff, unsigned long long count) {
    int retval;

    asm volatile (
        "syscall"
        : "=a"(retval)
        : "0"(1l),
        "D"(fd),
        "S"(buff),
        "d"(count)
        : "rcx", "r11", "memory"
    );

    return retval;
}

int fread(const int fd, char *buff, unsigned long long count) {
    int retval;

    asm volatile (
        "syscall"
        : "=a"(retval)
        : "0"(2l),
        "D"(fd),
        "S"(buff),
        "d"(count)
        : "rcx", "r11", "memory"
    );

    return retval;
}

int fopen(const char *restrict path, const char *restrict mode) {
    int retval;

    asm volatile (
        "syscall"
        : "=a"(retval)
        : "a"(3l),
        "D"(path),
        "S"(10l),
        "d"(20l)
        : "rcx", "r11", "memory"
    );

    return retval;
}

int fclose(int stream) {
    asm volatile (
        "syscall"
        :
        : "a"(4l),
        "D"(stream)
        : "rcx", "r11", "memory"
    );

    return 0;
}

__attribute__((naked))
void _start(void) {
    // do some funky stuff or sum idk
    __asm__ ("mov %rsp, %rbp");
    
    main();

    // terminate

    exit(0);
}

int main() {
    char buff[20];

    int f = fopen("/test.elf", "bean");
    fread(f, buff, 20);
    fclose(f);
}
