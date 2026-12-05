#include "../headers/elf_parser.h"
#include "../headers/vmm.h"
#include "../headers/kheap.h"

static u8 magic[4] = {0x7F, 'E', 'L', 'F'};

__attribute__((noreturn))
void jump_user_mode(u64 user_stack, u64 entry_point) {
    __asm__ volatile (
        "pushq %0\n\t"       /* user SS */
        "pushq %[ustack]\n\t"   /* user RSP */
        "pushq $0x202\n\t"      /* RFLAGS */
        "pushq %1\n\t"       /* user CS */
        "pushq %[entry]\n\t"    /* user RIP */
        "iretq\n\t"
        :
        : "g"(USER_DS | 3), "g"(USER_CS | 3), [ustack] "r"(user_stack), [entry] "r"(entry_point)
        : "memory"
    );

    __builtin_unreachable();
}

u32 elf_32();
u32 elf_64();

u32 load_elf(struct task *task, void *elf_data) {
    Elf64_Ehdr *ehdr = (Elf64_Ehdr *)elf_data;
    for (u64 i = 0; i < 4; i++) {
        if (ehdr->e_ident[i] != magic[i]) return 0x10; // abort cus magic is wrong
    }

    if (ehdr->e_ident[EI_CLASS] != ELFCLASS64) return 0x11; // abort cus we want the 64-bit ELF files

    if (ehdr->e_ident[EI_DATA] != ELFDATA2LSB) return 0x12; // abort cus we want little endian

    if (ehdr->e_machine != EM_X86_64) return 0x13; // abort cus this is an x86-64 machine

    Elf64_Phdr *phdrs = (Elf64_Phdr *)(elf_data + ehdr->e_phoff);

    for (u64 i = 0; i < ehdr->e_phnum; i++) {
        if (phdrs[i].p_type == PT_LOAD) {
            u64 va_start = phdrs[i].p_vaddr;
            u64 mem_size = phdrs[i].p_memsz;
            u64 f_size   = phdrs[i].p_filesz;
            u64 offset   = phdrs[i].p_offset;
            u64 flags    = phdrs[i].p_flags;

            u64 start = (va_start & ~0xFFF);
            u64 end   = ((va_start + mem_size) & ~0xFFF) + PAGE_SIZE;
            u64 page_count = (end - start) / PAGE_SIZE;
            u16 page_flags = 0x5;
            if (flags & PF_W) page_flags |= 0x2;

            vm_region_t *user_section = kalloc(sizeof(vm_region_t));
            *user_section = (vm_region_t){
                .base = start,
                .size = page_count * PAGE_SIZE,
                .flags = page_flags
            };

            vm_alloc(&task->space, user_section);
            vm_map_region(&task->space, user_section);

            memcpy((void *)(va_start), elf_data + offset, f_size);
        }
    }

    u64 entry = ehdr->e_entry;
    u64 user_stack = 0x700000000000; // rsp starts here then goes downwards

    u64 stack_size = 4; // in pages

    vm_region_t *user_stack_region = kalloc(sizeof(vm_region_t));
    *user_stack_region = (vm_region_t){
        .base = user_stack - (stack_size * PAGE_SIZE),
        .size = stack_size * PAGE_SIZE,
        .flags = 0x7
    };

    vm_alloc(&task->space, user_stack_region);
    vm_map_region(&task->space, user_stack_region);

    jump_user_mode(user_stack, entry);

    return 0;
}