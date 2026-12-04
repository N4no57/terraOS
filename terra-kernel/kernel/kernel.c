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
void cpu_early_init();
void descriptor_init();
void sse_init();
void paging_init();
u64 early_v2p(void* v);

extern u8 __bss_end[];

u16 *VGA_MEMORY;
u64 early_next_free;
address_space_t kernel_space; // this is the base kernel pml4t

void *early_alloc_page();

void move_mmap(bios_mmap_entry **mmap, u64 mmap_count) {
    u64 mmap_size = sizeof(bios_mmap_entry) * mmap_count;
    u64 page_count = (mmap_size + PAGE_SIZE - 1) / PAGE_SIZE;
    void *start = early_alloc_page();
    for (u64 i = 0; i < page_count - 1; i++) { // allocate memory for the mmap entries
        early_alloc_page();
    }

    memcpy(start, (void *)*mmap, mmap_count * sizeof(bios_mmap_entry));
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
    early_memory_init(&mmap, mmap_count);

    descriptor_init();
    idt_init();
    paging_init();

    // core init phase
    pmm_init(mmap, mmap_count);
    vmm_init();


    // TODO move to dedicated function
    memset(VGA_MEMORY, 0, 0x8000);
    // end todo


    heap_init();

    syscall_init();

    // late init phase
    init_block_device_interface();


    while (1) {
        __asm__ volatile ("hlt");
    }
    
    // // allocate buffer for floppy disk read/write operations
    // // has to be withing a 64 KiB boundary
    // if (((next_free & 0xFFFF) + PAGE_SIZE * 3) > 0x10000) {
    //     while (true) {
    //         __asm__ volatile ("hlt");
    //     }
    // }

    // void *floppy_buffer = alloc_page();
    // alloc_page();
    // alloc_page(); // three pages for the full 18 * 512 byte size of a track

    // heap_start = alloc_page();
    // for (u8 i = 0; i < 3 + 0x20; i++) {
    //     heap_end = alloc_page() + PAGE_SIZE;
    // }
    // heap_init();

    // memset((void*)VGA_MEMORY, 0, 80 * 25 * 2); // clear screen

    // enable_syscall();
    // syscall_stack = ((u64)(alloc_page() + PAGE_SIZE) & -16); // allocate a page for the syscall stack

    // fdc_dma_buffer = (u64)floppy_buffer;
    // fdc_dma_phys_addr = (u32)v2p(floppy_buffer);

    // fdc_init();

    // init_block_device_interface();
    // vol_table_init();

    // FDCDriverData test_fdc_data = {
    //     .drive_num = 0
    // };

    // BlockDevice floppy_disk = {
    //     .read_sector = fdc_read_sector,
    //     .write_sector = fdc_write_sector,
    //     .driver_data = &test_fdc_data,
    //     .sector_size = 512,
    //     .sector_count = 5
    // };

    // u8 boot_sector[512];

    // fdc_read_sector(&floppy_disk, 0, 1, boot_sector);

    // floppy_disk.sector_count = *(u16 *)(&boot_sector[0x13]) == 0 ? *(u32 *)(&boot_sector[0x20]) : *(u16 *)(&boot_sector[0x13]);

    // fs_mount(&floppy_disk);

    // //! Everything below this line is TESTING ONLY and not actual kernel bs

    // // load user elf file

    // u32 size;
    // u8 *user_program_elf;
    // // fat12_read_entry(&drive, "TEST    ", "ELF", &user_program_elf, &size);

    // struct task user_program = {0};
    // user_program.pid = 1;

    // void *user_pml4_phys = pmm_alloc();
    // user_program.pml4t = (u64 *)((u64)user_pml4_phys + KERNEL_BASE);
    // map_page((page_table_t){pml4t, true}, (u64)user_program.pml4t, (u64)user_pml4_phys, 0x3);
    // memcpy(user_program.pml4t, pml4t, 0x1000);

    // __asm__ volatile (
    //     "mov %0, %%cr3"
    //     :
    //     : "r"(user_pml4_phys)
    // );

    // load_elf(&user_program, (void *)user_program_elf);
}

void cpu_early_init() {
    sse_init();
}

void descriptor_init() {
    // relocate GDT address of descriptor to higher half
    relocate_gdt();
    finish_tss_setup();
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
    kernel_space.is_kernel = true; 

    // allocate page table window pages
    pdpt_page = early_alloc_page();
    pd_page = early_alloc_page();
    pt_page = early_alloc_page();


    // set up paging
    kernel_space.pml4t = early_alloc_page();
    u64 *pdpt = early_alloc_page();
    u64 *pdt = early_alloc_page();
    u64 *pt = early_alloc_page();

    memset(kernel_space.pml4t, 0, PAGE_SIZE);
    memset(pdpt, 0, PAGE_SIZE);
    memset(pdt, 0, PAGE_SIZE);
    memset(pt, 0, PAGE_SIZE);

    u64 pml4_phys = early_v2p(kernel_space.pml4t);
    u64 pdpt_phys = early_v2p(pdpt);
    u64 pdt_phys = early_v2p(pdt);
    u64 pt_phys = early_v2p(pt);

    kernel_space.pml4t[511] = pdpt_phys | 0x03; // present + writable
    pdpt[510] = pdt_phys | 0x03;     // present + writable
    pdt[0] = pt_phys | 0x03;       // present + writable

    u64 page_count = early_next_free - (u64)KERNEL_BASE;
    page_count /= PAGE_SIZE;

    for (u64 i = 0; i < page_count; i++) {
        pt[i] = (i * PAGE_SIZE) | 0x03; // present + writable
    }

    __asm__ volatile (
        "mov %0, %%cr3\n\t" // load PML4T physical address into CR3
        :
        : "r"(pml4_phys)
        : "memory"
    );
}

u64 early_v2p(void* v) { // only use this for kernel addresses otherwise it will return the wrong value
    return (u64)v - KERNEL_BASE;
}