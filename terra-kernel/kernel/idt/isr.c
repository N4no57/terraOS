#include "../headers/isr.h"
#include "../headers/fdc.h"

// Video memory for debug output
static volatile unsigned short *video = (volatile unsigned short *)(0xFFFFFFFF80000000 + 0xB8000);

#define SCREEN_WIDTH 80

static void print_at(const char *str, int x, int y, unsigned char color) {
    volatile unsigned short *pos = video + (y * SCREEN_WIDTH) + x;
    while (*str) {
        *pos++ = (color << 8) | *str++;
    }
}

static void print_hex(u64 n, int x, int y) {
    char hex[] = "0x0000000000000000";
    char *digits = "0123456789ABCDEF";
    for (int i = 17; i >= 2; i--) {
        hex[i] = digits[n & 0xF];
        n >>= 4;
    }
    print_at(hex, x, y, 0x0F);
}

static const char *exception_names[] = {
    "Division by Zero",
    "Debug",
    "NMI",
    "Breakpoint",
    "Overflow",
    "Bound Range Exceeded",
    "Invalid Opcode",
    "Device Not Available",
    "Double Fault",
    "Coprocessor Segment Overrun",
    "Invalid TSS",
    "Segment Not Present",
    "Stack Fault",
    "General Protection Fault",
    "Page Fault",
    "Reserved",
    "x87 FPU Error",
    "Alignment Check",
    "Machine Check",
    "SIMD Floating Point",
    "Virtualization",
    "Control Protection",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved"
};

void isr_handler(u64 int_no, u64 error_code) {
    print_at("EXCEPTION: ", 0, 10, 0x0C);
    if (int_no < 32) {
        print_at(exception_names[int_no], 11, 10, 0x0C);
    }
    print_at("INT#: ", 0, 11, 0x0C);
    print_hex(int_no, 6, 11);

    // Halt on exception
    while (1) {
        __asm__ volatile ("hlt");
    }
}

void irq_handler(u64 int_no) {
    u8 irq_no = int_no - 32;

    if (irq_no == 0x01) {
        // Keyboard interrupt - read scancode and pass to keyboard driver
        u8 scancode;
        __asm__ volatile ("inb %1, %0" : "=a"(scancode) : "Nd"((u16)0x60));
    }

    if (irq_no == 0x06) {
        // FDC interrupt - handle floppy disk operations
        fdc_irq_handler();
    }

    // Send End of Interrupt (EOI) to PIC
    if (int_no >= 0x28) {
        __asm__ volatile ("outb %0, %1" : : "a"((u8)0x20), "Nd"((u16)0xA0));
    }
    __asm__ volatile ("outb %0, %1" : : "a"((u8)0x20), "Nd"((u16)0x20));
}