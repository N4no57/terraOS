#ifndef FILE_INODE_T_H
#define FILE_INODE_T_H

#include <stdbool.h>

#include "utils.h"
#include "volume.h"

typedef struct FileInodeEntry {
    bool valid;

    u32 ref_count;

    VolumeEntry *volume;

    u32 entry_block;
    u32 data_block;
} FileInodeEntry;

typedef struct FileInodeTable {
    FileInodeEntry *entries;
    size_t capacity;
    size_t length;
} FileInodeTable;

#endif // FILE_INODE_T_H