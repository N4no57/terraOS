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

typedef struct VolumeEntry {
    void *volume;
    FS_TYPE type;
} VolumeEntry;

typedef struct VolumeTable {
    VolumeEntry *entries;
    size_t length;
    size_t capacity;
} VolumeTable;


typedef size_t fd_idx;

typedef struct fd_table { // per process file descriptors
    fd_idx *entries;
    int length;     // int instead of u32/u64/size_t because fd is of type int or sum
    int capacity;
} fd_table;

// global file table

typedef struct FileEntry {
    size_t inode_idx;

    u32 flags;
    u32 ref_count;

    // file ops
} FileEntry;

typedef struct FileTable {
    FileEntry *entries;
    size_t length;
    size_t capacity;
} FileTable;

FS_TYPE detect_fs(u8 *boot_sector);

#endif // FS_H