#include "headers/vmm.h"
#include "headers/pmm.h"

extern address_space_t kernel_space;
extern u64 early_next_free;

// pages to allocate each level of the page table except pml4t
void *pdpt_page;
void *pd_page;
void *pt_page;

vm_region_t kernel_region;
vm_region_t vga_region;

/**
 * @param addr A virtual address
 */
static void tlb_invalidate(void *addr) {
    __asm__ volatile("invlpg (%0)" :: "r"(addr) : "memory");
}

// 0 = PML4T (which is invalid for this use case)
// 1 = pdpt
// 2 = pd
// 3 = pt
// maps page table entry to designated window
static int temp_map(u8 page_level, u64 physical_address) {
    u64 window;
    switch (page_level) {
        case 0:
            return -0x10;
        case 1:
            window = (u64)pdpt_page;
            break;
        case 2:
            window = (u64)pd_page;
            break;
        case 3:
            window = (u64)pt_page;
            break;
        default:
            return -1;
    }

    u64 pml4t_index = (window >> 39) & 0x1FF;
    u64 pdpt_index = (window >> 30) & 0x1FF;
    u64 pd_index = (window >> 21) & 0x1FF;
    u64 pt_index = (window >> 12) & 0x1FF;

    u64 *pdpt = (u64 *)((kernel_space.pml4t[pml4t_index] & PAGE_MASK) + KERNEL_BASE);
    u64 *pd = (u64 *)((pdpt[pdpt_index] & PAGE_MASK) + KERNEL_BASE);
    u64 *pt = (u64 *)((pd[pd_index] & PAGE_MASK) + KERNEL_BASE);
    pt[pt_index] = physical_address | 0x13;
    tlb_invalidate((void *)window);
}

int vmm_init() {
    // this has to take the kernel address space and finalize it
    kernel_space.regions = &kernel_region;

    // mark kernel space as TAKEN
    kernel_region = (vm_region_t){
        .base = KERNEL_BASE,
        .size = early_next_free - KERNEL_BASE,
        .flags = 0x3,

        .next = &vga_region
    };

    // allocate and map VGA memory
    VGA_MEMORY = (u16 *)(KERNEL_BASE + 0xB8000);

    vga_region = (vm_region_t){
        .base = (u64)VGA_MEMORY,
        .size = 0x8000,
        .flags = 0x3,

        .next = NULL
    };

    u64 page_count = vga_region.size / PAGE_SIZE;
    for (u64 i = 0; i < page_count; i++) {
        u64 page_offset = i * PAGE_SIZE;

        vm_map(&kernel_space, vga_region.base + page_offset, 0xB8000 + page_offset, vga_region.flags);
    }

    return 0;
}

// region is the region we want to check inside of
// range is the address range we want to ensure is not inside
static bool inside_region(vm_region_t *region, vm_region_t *range) {
    u64 region_base = region->base;
    u64 region_end = region_base + region->size;
    u64 range_base = range->base;
    u64 range_end = range_base + range->size;

    if (region_base == range_base) return true;
    if (range_base < region_base && range_end > region_base) return true;
    if (range_base > region_base && region_end > range_base) return true;

    return false;
}

// allocate (reserves) a region of virtual address space
// inserts this space at the start of the linked list 
int vm_alloc(address_space_t *space, vm_region_t *region) {
    if (region->size == 0) return 0x10;
    if (region->base % PAGE_SIZE != 0) return 0x11;

    region->size += PAGE_SIZE - 1;
    region->size &= (-PAGE_SIZE);
    
    // the easy part: being given a desired memory address
    if (region->base != 0) {
        vm_region_t *space_region = space->regions;

        // traverse linked list and find a free region that includes the desired base
        // and check the regions size by searching for the base above that's closest so the base found
        while (space_region != NULL) {
            if (inside_region(space_region, region)) return -1;
            space_region = space_region->next;
        }

        // compute its size, chop chop, and have a region of desired base and size

        region->next = space->regions;
        space->regions = region;

        return 0;
    }

    // the hard part
    // what the FUCK is a valid "free" memory region? idk... what?
    // don't matter
    // TODO for later
    return -0x20;
}

int vm_free(address_space_t *space, vm_region_t **region, u64 base) {
    // simple find and free function
    if (base % PAGE_SIZE != 0) return 0x10;

    vm_region_t *space_region = space->regions;

    // early exit check
    if (space_region->base == base) { // well... that was easy
        // where this lives is unknown and outside of this functions paycheck
        *region = space_region;
        space->regions = space_region->next;
        return 0;
    }

    vm_region_t *previous = space_region;
    space_region = space_region->next;
    bool region_found = false;

    while (space_region != NULL) {
        if (space_region->base == base) {
            region_found = true;
            break;
        }

        previous = space_region;
        space_region = space_region->next;
    }

    if (!region_found) return 404;

    *region = space_region;
    previous->next = space_region->next;

    return 0;
}

/**
 * @param ctx a pointer to the page table to be modified with some metadata
 * @param virtual_address address to which you want to map a physical address to
 * @param physical_address actual memory address
 * @param flags some bits to tell the MMU what it should think of this page table entry
 */
void vm_map(address_space_t *space, u64 virtual_address, u64 physical_address, u64 flags) {
    u64 pml4t_index = (virtual_address >> 39) & 0x1FF;
    u64 pdpt_index = (virtual_address >> 30) & 0x1FF;
    u64 pd_index = (virtual_address >> 21) & 0x1FF;
    u64 pt_index = (virtual_address >> 12) & 0x1FF;

    u64 entry = space->pml4t[pml4t_index];
    u64 *pdpt = (u64 *)pdpt_page;
    if (((u64)entry & 0x1) == 0) { // check if present bit exists
        void *check = pmm_alloc_frame();
        if (!check) {
            panic("Out of physical memory for page table!");
        }
        entry = (u64)check;
        space->pml4t[pml4t_index] = entry | flags | 0x1;
        temp_map(1, entry);
        memset(pdpt, 0, 0x1000);
    } else {
        temp_map(1, (entry & PAGE_MASK));
    }

    entry = pdpt[pdpt_index];
    u64 *pd = (u64 *)pd_page;
    if (((u64)entry & 0x1) == 0) {
        void *check = pmm_alloc_frame();
        if (!check) {
            panic("Out of physical memory for page table!");
        }
        entry = (u64)check;
        pdpt[pdpt_index] = entry | flags | 0x1;
        temp_map(2, entry);
        memset(pd, 0, 0x1000);
    } else {
        temp_map(2, (entry & PAGE_MASK));
    }

    entry = pd[pd_index];
    u64 *pt = (u64 *)pt_page;
    if (((u64)entry & 0x1) == 0) {
        void *check = pmm_alloc_frame();
        if (!check) {
            panic("Out of physical memory for page table!");
        }
        entry = (u64)check;
        pd[pd_index] = entry | flags | 0x1;
        temp_map(3, entry);
        memset(pt, 0, 0x1000);
    } else {
        temp_map(3, (entry & PAGE_MASK));
    }

    pt[pt_index] = physical_address | flags;
}

/**
 * @param ctx basically a pointer to a page table in a nice wrapper
 * @param virtual_address the virtual address the you want to be unmapped
 */
void vm_unmap(address_space_t *space, u64 virtual_address) {
    u64 pml4t_index = (virtual_address >> 39) & 0x1FF;
    u64 pdpt_index = (virtual_address >> 30) & 0x1FF;
    u64 pd_index = (virtual_address >> 21) & 0x1FF;
    u64 pt_index = (virtual_address >> 12) & 0x1FF;

    void *pdpt_phys = (void *)(space->pml4t[pml4t_index] & PAGE_MASK);
    u64 *pdpt = (u64 *)pdpt_page;
    temp_map(1, (u64)pdpt_phys);
    
    void *pd_phys = (void *)(pdpt[pdpt_index] & PAGE_MASK);
    u64 *pd = (u64 *)pd_page;
    temp_map(2, (u64)pd_phys);

    void *pt_phys = (void *)(pd[pd_index] & PAGE_MASK);
    u64 *pt = (u64 *)pt_page;
    temp_map(3, (u64)pt_phys);

    void *pte = (void *)(pt[pt_index] & PAGE_MASK);

    pt[pt_index] = 0;

    pmm_free_frame(pte);

    bool empty = true;
    for (u16 i = 0; i < 512; i++) {
        if (pt[i] & 0x1) {
            empty = false;
            break;
        }
    }

    if (empty) {
        pmm_free_frame(pt_phys);
    }

    empty = true;
    for (u16 i = 0; i < 512; i++) {
        if (pd[i] & 0x1) {
            empty = false;
            break;
        }
    }

    if (empty) {
        pmm_free_frame(pd_phys);
    }

    empty = true;
    for (u16 i = 0; i < 512; i++) {
        if (pdpt[i] & 0x1) {
            empty = false;
            break;
        }
    }

    if (empty) {
        pmm_free_frame(pdpt_phys);
    }
}

void vm_map_region(address_space_t *space, vm_region_t *region) {
    // TODO make this function non-reliant on vm_map()

    u64 page_count = region->size / PAGE_SIZE;
    for (u64 i = 0; i < page_count; i++) {
        u64 page_offset = i * PAGE_SIZE;
        
        void *address = pmm_alloc_frame();
        vm_map(space, region->base + page_offset, (u64)address, region->flags);
    }
}

void vm_unmap_region(address_space_t *space, vm_region_t *region) {
    // TODO make this function non-reliant on vm_unmap()

    u64 page_count = region->size / PAGE_SIZE;
    for (u64 i = 0; i < page_count; i++) {
        u64 page_offset = i * PAGE_SIZE;

        void *address = vm_virt_to_phys(space, region->base + page_offset);
        vm_unmap(space, region->base + page_offset);
        pmm_free_frame(address);
    }
}

/**
 * @param ctx basically a pointer to a page table in a nice wrapper
 * @param virtual_address the virtual address the you want to get the physical address of
 * @return the physical address that the virtual address in this page table is allocated to
 */
void *vm_virt_to_phys(address_space_t *space, u64 virtual_address) {
    u64 pml4t_index = (virtual_address >> 39) & 0x1FF;
    u64 pdpt_index = (virtual_address >> 30) & 0x1FF;
    u64 pd_index = (virtual_address >> 21) & 0x1FF;
    u64 pt_index = (virtual_address >> 12) & 0x1FF;

    void *pdpt_phys = (void *)(space->pml4t[pml4t_index] & PAGE_MASK);
    u64 *pdpt = (u64 *)pdpt_page;
    temp_map(1, (u64)pdpt_phys);
    
    void *pd_phys = (void *)(pdpt[pdpt_index] & PAGE_MASK);
    u64 *pd = (u64 *)pd_page;
    temp_map(2, (u64)pd_phys);

    void *pt_phys = (void *)(pd[pd_index] & PAGE_MASK);
    u64 *pt = (u64 *)pt_page;
    temp_map(3, (u64)pt_phys);

    return (void *)((pt[pt_index] & PAGE_MASK) + (virtual_address & 0xFFF));
}
