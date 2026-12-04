#ifndef VMM_H
#define VMM_H

#include "utils.h"
#include <stdbool.h>

// page table flag bits:
// 0	P (Present)	            Must be 1 or page fault occurs
// 1	RW (Read/Write)	        0 = read-only, 1 = writable
// 2	US (User/Supervisor)	0 = kernel only, 1 = user accessible
// 3	PWT	                    Page-level write-through caching
// 4	PCD	                    Page-level cache disable
// 5	A (Accessed)	        Set by CPU when accessed
// 6	D (Dirty)	            Set on write (only meaningful in PTE)
// 7	PS (Page Size)	        Only in PDE/PDPTE (huge pages)
// 8	G (Global)	            Prevents TLB invalidation on CR3 reload
// 9–11	Available	            Free for OS use

extern void *pdpt_page;
extern void *pd_page;
extern void *pt_page;

typedef struct {
    u64 base;
    u64 size;
    u64 flags;

    vm_region_t *previous;
    vm_region_t *next;
} vm_region_t;

typedef struct {
    u64 *pml4t;

    vm_region_t *regions;

    bool is_kernel;
} address_space_t;

int vmm_init();

int vm_alloc(address_space_t *space, vm_region_t *region, bool strict);
void vm_map(address_space_t *space, u64 virtual_address, u64 physical_address, u64 flags);
void vm_unmap(address_space_t *space, u64 virtual_address);
int vm_free(address_space_t *space);
void *vm_virt_to_phys(address_space_t *space, u64 virtual_address);

#endif