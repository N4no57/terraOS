#include "utils.h"
#include "pmm.h"
#include "vmm.h"
#include "kheap.h"
#include "idt.h"
#include "syscall.h"
#include "elf_parser.h"
#include "process.h"
#include "drivers/fdc.h"
#include "filesystem/block_device.h"
#include "filesystem/fat12.h"
#include "filesystem/filesystem.h"
#include "filesystem/volume.h"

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

struct task *testing; //! THIS IS FOR TESTING PURPOSES

void kernel_main(bios_mmap_entry *mmap, u64 mmap_count) {
    // early init phase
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
    vol_table_init();

    fdc_init();

    //! THIS IS KERNEL TESTING BS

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

    register_block_device(&floppy_disk);

    int vol_id = fs_mount(&floppy_disk);
    VolumeEntry *drive = get_volume(vol_id);

    // load user elf file

    u64 size;
    u8 *user_program_elf;
    char fName[] = "TEST.ELF";
    drive->read_entry(drive, fName, &user_program_elf, &size);

    struct task user_program = {
        .space = {
            .is_kernel = false,
            .regions = kernel_space.regions,
        }
    };
    user_program.pid = 1;

    fd_init(&user_program.fds);

    void *user_pml4_phys = pmm_alloc_frame();

    vm_region_t *user_pml4t = kalloc(sizeof(vm_region_t));
    *user_pml4t = (vm_region_t){
        .base = user_program.space.regions->base + user_program.space.regions->size,
        .size = sizeof(u64) * 512,
        .flags = 0x3
    };

    vm_alloc(&user_program.space, user_pml4t);

    user_program.space.pml4t = (u64 *)user_pml4t->base;

    vm_map(&kernel_space, (u64)user_program.space.pml4t, (u64)user_pml4_phys, 0x3);

    memcpy(user_program.space.pml4t, kernel_space.pml4t, 0x1000);

    user_program.space.regions->next = kernel_space.regions;

    testing = &user_program;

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