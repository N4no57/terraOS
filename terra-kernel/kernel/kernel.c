#include "headers/utils.h"
#include "headers/pmm.h"
#include "headers/vmm.h"
#include "headers/kheap.h"
#include "headers/idt.h"
#include "headers/fdc.h"
#include "headers/block_device.h"
#include "headers/syscall.h"
#include "headers/fat12.h"
#include "headers/elf_parser.h"
#include "headers/filesystem.h"
#include "headers/process.h"

void kernel_main(bios_mmap_entry *mmap, u64 mmap_count) __attribute__((section(".kernel")));
void sse_init();
void paging_init();
u64 v2p(void* v);

extern u64 syscall_stack;
extern u8 __bss_start[];
extern u8 __bss_end[];

u16 *VGA_MEMORY = (u16*)(KERNEL_BASE + 0xB8000);

u64 next_free = POOL_START;
u64 *pml4t = NULL;
u8 *mem_bitmap = NULL;
u64 mem_bitmap_size = 0; // in bytes
u64 mem_bitmap_bit_size = 0; // in bits
void *heap_start = 0;
void *heap_end = 0;

u64 syscall_stack = 0;

static u64 early_next_free;

void *early_alloc_page();

void move_mmap(bios_mmap_entry **mmap, u64 mmap_count) {
    u64 mmap_size = sizeof(bios_mmap_entry) * mmap_count;
    u64 page_count = (mmap_size + 4096 - 1) / 4096;
    void *start = early_alloc_page();
    for (u64 i = 0; i < page_count - 1; i++) { // allocate memory for the mmap entries
        early_alloc_page();
    }

    memcpy(start, (void *)*mmap, mmap_count * sizeof(u64));
    *mmap = start;
}

void early_memory_init(bios_mmap_entry **mmap, u64 mmap_count) {
    early_next_free = (u64)__bss_end;
    early_next_free += PAGE_SIZE - 1;
    early_next_free &= (-PAGE_SIZE);

    move_mmap(mmap, mmap_count);

    u64 last_usable_end = 0;
    u64 usable_ram = 0;

    bios_mmap_entry *temp = *mmap;
    for (u64 i = 0; i < mmap_count; i++) {
        bios_mmap_entry *entry = &temp[i];
        if (entry->type == 1) {
            u64 end = entry->base_addr + entry->length;
            usable_ram += entry->length;
            if (end > last_usable_end) last_usable_end = end;
        }
    }

    u64 num_pages = (last_usable_end + PAGE_SIZE - 1) / PAGE_SIZE;
    mem_bitmap_size = (num_pages + 7) / 8;
    mem_bitmap_bit_size = num_pages;
    u64 page_count = (mem_bitmap_size + PAGE_SIZE - 1) / PAGE_SIZE; // the time has come to allocate the bitmap

    mem_bitmap = early_alloc_page();

    for (u64 i = 0; i < page_count - 1; i++) {
        early_alloc_page();
    }
}

void *early_alloc_page() {
    void *page = (void *)early_next_free;
    early_next_free += PAGE_SIZE;
    return page;
}

void kernel_main(bios_mmap_entry *mmap, u64 mmap_count) {
    /// early init phase
    cpu_early_init();
    early_memory_init(mmap, mmap_count);

    descriptor_init();
    paging_init();

    // core init phase
    pmm_init(mmap, mmap_count);
    // vmm_init();

    // heap_init();

    syscall_init();

    // late init phase
    init_block_device_interface();


    // kernel.bin technically ends at the end of the BSS section as per the linker
    // so the memory pool can start at the nearest page aligned address "up"
    next_free = ((u64)__bss_end + PAGE_SIZE) & (-4096);
    
    // mmap is in a some address given by mmap and at any point it can be used or overwritten (that address being 0xFFFFFFFF80021000)
    // sooooo...
    u64 mmap_size = sizeof(bios_mmap_entry) * mmap_count;
    u64 page_count = (mmap_size + 4096 - 1) / 4096;
    for (u64 i = 0; i < page_count; i++) { // allocate memory for the mmap entries
        alloc_page();
    }

    // relocate GDT address of descriptor to higher half
    relocate_gdt();
    finish_tss_setup();

    // enable SSE first because compiler may vectorize certain instructions after this
    sse_init();

    // zero bss
    memset(
        __bss_start,
        0,
        (u64)__bss_end - (u64)__bss_start
    );
    
    // init IDT. Doing it first is for reasons unbeknownst to man
    idt_init();

    alloc_page(); // allocate the first two pages as this is where the stack lives, bootloader took care of setting it already
    alloc_page();

    paging_init();
    pmm_init(mmap, mmap_count);
    
    // allocate buffer for floppy disk read/write operations
    // has to be withing a 64 KiB boundary
    if (((next_free & 0xFFFF) + PAGE_SIZE * 3) > 0x10000) {
        while (true) {
            __asm__ volatile ("hlt");
        }
    }

    void *floppy_buffer = alloc_page();
    alloc_page();
    alloc_page(); // three pages for the full 18 * 512 byte size of a track

    heap_start = alloc_page();
    for (u8 i = 0; i < 3 + 0x20; i++) {
        heap_end = alloc_page() + PAGE_SIZE;
    }
    heap_init();

    memset((void*)VGA_MEMORY, 0, 80 * 25 * 2); // clear screen

    enable_syscall();
    syscall_stack = ((u64)(alloc_page() + PAGE_SIZE) & -16); // allocate a page for the syscall stack

    fdc_dma_buffer = (u64)floppy_buffer;
    fdc_dma_phys_addr = (u32)v2p(floppy_buffer);

    fdc_init();

    init_block_device_interface();
    vol_table_init();

    FDCDriverData test_fdc_data = {
        .drive_num = 0
    };

    BlockDevice floppy_disk = {
        .read_sector = fdc_read_sector,
        .write_sector = fdc_write_sector,
        .driver_data = &test_fdc_data,
        .sector_size = 512,
        .sector_count = 5
    };

    u8 boot_sector[512];

    fdc_read_sector(&floppy_disk, 0, 1, boot_sector);

    floppy_disk.sector_count = *(u16 *)(&boot_sector[0x13]) == 0 ? *(u32 *)(&boot_sector[0x20]) : *(u16 *)(&boot_sector[0x13]);

    fs_mount(&floppy_disk);

    //! Everything below this line is TESTING ONLY and not actual kernel bs

    // load user elf file

    u32 size;
    u8 *user_program_elf;
    // fat12_read_entry(&drive, "TEST    ", "ELF", &user_program_elf, &size);

    struct task user_program = {0};
    user_program.pid = 1;

    void *user_pml4_phys = pmm_alloc();
    user_program.pml4t = (u64 *)((u64)user_pml4_phys + KERNEL_BASE);
    map_page((page_table_t){pml4t, true}, (u64)user_program.pml4t, (u64)user_pml4_phys, 0x3);
    memcpy(user_program.pml4t, pml4t, 0x1000);

    __asm__ volatile (
        "mov %0, %%cr3"
        :
        : "r"(user_pml4_phys)
    );

    load_elf(&user_program, (void *)user_program_elf);

    while (1) {
        __asm__ volatile ("hlt");
    }
}

void sse_init() {
    // init SSE
    u32 edx;
    __asm__ volatile (
        "mov $0x1, %%eax\n\t"
        "cpuid\n\t"
        : "=d"(edx)
        :
        : "rax", "rbx", "rcx"
    ); // check if SSE is available otherwise PANIK
    if (!(edx & (1 << 25))) {
        panic("SSE not supported");
    }

    __asm__ volatile (
        "mov %%cr0, %%rax\n\t"
        "and $0xFFFB, %%ax\n\t" // clear coprocessor emulation CR0.EM
        "or $0x2, %%ax\n\t"     // set coprocessor monitoring  CR0.MP
        "mov %%rax, %%cr0\n\t"
        "mov %%cr4, %%rax\n\t"
        "or $0x600, %%ax\n\t" // set CR4.OSFXSR and CR4.OSXMMEXCPT at the same time
        "mov %%rax, %%cr4\n\t"
        :
        :
        : "rax"
    ); // SSE IS ENABLED
}

void paging_init() {
    pml4t = alloc_page();
    u64 *pdpt = alloc_page();
    u64 *pdt = alloc_page();
    u64 *pt = alloc_page();

    memset(pml4t, 0, PAGE_SIZE);
    memset(pdpt, 0, PAGE_SIZE);
    memset(pdt, 0, PAGE_SIZE);
    memset(pt, 0, PAGE_SIZE);

    u64 pml4_phys = v2p(pml4t);
    u64 pdpt_phys = v2p(pdpt);
    u64 pdt_phys = v2p(pdt);
    u64 pt_phys = v2p(pt);

    pml4t[511] = pdpt_phys | 0x03; // present + writable
    pdpt[510] = pdt_phys | 0x03;     // present + writable
    pdt[0] = pt_phys | 0x03;       // present + writable

    for (u64 i = 0; i < 512; i++) {
        pt[i] = (i * PAGE_SIZE) | 0x03; // present + writable
    }

    __asm__ volatile (
        "mov %0, %%cr3\n\t" // load PML4T physical address into CR3
        :
        : "r"(pml4_phys)
        : "memory"
    );
}

u64 v2p(void* v) { // only use this for kernel addresses otherwise it will return the wrong value
    return (u64)v - KERNEL_BASE;
}