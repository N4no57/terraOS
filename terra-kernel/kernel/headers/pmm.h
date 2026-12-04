#ifndef PMM_H
#define PMM_H

#include "utils.h"

extern u8 *mem_bitmap;
extern size_t mem_bitmap_size;
extern size_t mem_bitmap_bit_size;

void pmm_init(bios_mmap_entry *mmap, u64 mmap_count);
void* pmm_alloc_frame();
void* pmm_alloc_frames(u64 n);
void pmm_free_frame(void* block);

#endif