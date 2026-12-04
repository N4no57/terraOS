#include "headers/pmm.h"

u8 *mem_bitmap = NULL;
size_t mem_bitmap_size = 0; // in bytes
size_t mem_bitmap_bit_size = 0; // in bits

extern u64 early_next_free;

void pmm_init(bios_mmap_entry *mmap, u64 mmap_count) {
    u64 last_usable_end = 0;
    u64 usable_ram = 0;

    for (u64 i = 0; i < mmap_count; i++) {
        bios_mmap_entry *entry = &mmap[i];
        if (entry->type == 1) {
            u64 end = entry->base_addr + entry->length;
            usable_ram += entry->length;
            if (end > last_usable_end) last_usable_end = end;
        }
    }

    //* The bitmap and its size is bootstrapped in early_memory_init()

    memset(mem_bitmap, 0xFF, mem_bitmap_size);

    // mark usable memory as free in 4KiB chunks
    for (u64 i = 0; i < mmap_count; i++) {
        bios_mmap_entry *entry = &mmap[i];
        if (entry->type != 1) continue;
        if (entry->base_addr > last_usable_end) continue;
        for (u64 i = (entry->base_addr + PAGE_SIZE - 1) / PAGE_SIZE; i < (entry->base_addr + entry->length + PAGE_SIZE - 1) / PAGE_SIZE; i++) {
            u64 array_index = i / 8;
            u8 bit_offset = i % 8;
            mem_bitmap[array_index] &= ~(1 << bit_offset);
        }
    }

    // tell the pmm that the space allocated by the page table to the kernel is in fact not usable
    for (u64 i = 0; i < (early_next_free - KERNEL_BASE + PAGE_SIZE - 1) / PAGE_SIZE; i++) {
        u64 array_index = i / 8;
        u8 bit_offset = i % 8;
        mem_bitmap[array_index] |= (1 << bit_offset);
    }
}

/**
 * @return a pointer to the start of a page aligned 4KiB block of memory
 */
void* pmm_alloc_frame() {
    for (u64 i = 0; i < mem_bitmap_bit_size; i++) {
        u64 array_index = i / 8;
        u8 bit_offset = i % 8;
        if ((mem_bitmap[array_index] & (1 << bit_offset)) == 0) { // free
            mem_bitmap[array_index] |= (1 << bit_offset); // mark used
            return (void*)(i * PAGE_SIZE); // return physical address
        }
    }
    return NULL; // out of memory
}

/**
 * @return a pointer to the start of an array of page aligned 4KiB blocks of memory
 */
void* pmm_alloc_frames(u64 n) {
    for (u64 i = 0; i < mem_bitmap_bit_size - n; i++) {
        u64 array_i_s = i / 8;
        u8 bit_off_s = i % 8;

        u64 array_i_e = (i + n) / 8;
        u8 bit_off_e = (i + n) % 8;

        if ((mem_bitmap[array_i_s] & (1 << bit_off_s)) != 0) continue;
        if ((mem_bitmap[array_i_e] & (1 << bit_off_e)) != 0) continue;

        for (u64 j = 0; j < n; j++) {
            u64 array_index = j / 8;
            u8 bit_offset = j % 8;
            mem_bitmap[array_index] |= (1 << bit_offset); // mark used
        }

        return (void*)(i * PAGE_SIZE); // return physical address
    }
    return NULL; // out of memory
}

/**
 * @param block A pointer to an allocated 4KiB memory block
 */
void pmm_free_frame(void* block) {
    u64 page_index = (u64)block / PAGE_SIZE;
    if (page_index >= mem_bitmap_bit_size) return; // safety check
    u64 array_index = page_index / 8;
    u8 bit_offset = page_index % 8;
    mem_bitmap[array_index] &= ~(1 << bit_offset); // mark free
}