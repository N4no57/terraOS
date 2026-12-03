#ifndef FS_H
#define FS_H

#include "utils.h"

// general kernel filesystem stuff

#define MAX_PATH 256

typedef enum FS_TYPE {
    FS_FAT12,
    FS_FAT16,
    FS_FAT32,
    FS_EXFAT,
    FS_NTFS,
    FS_UNKNOWN
} FS_TYPE;


typedef size_t fd_idx;

typedef struct fd_table { // per process file descriptors
    fd_idx *elements;
    int length;     // int instead of u32/u64/size_t because fd is of type int or sum
    int capacity;
} fd_table;

FS_TYPE detect_fs(u8 *boot_sector);

#endif // FS_H