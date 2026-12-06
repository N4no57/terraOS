#ifndef FT_H
#define FT_H

#include "utils.h"

typedef struct FileEntry {
    id inode_id;

    u32 flags;
    u32 ref_count;

    char *filename;

    // file ops
} FileEntry;

typedef struct FileTable {
    FileEntry *entries;
    size_t length;
    size_t capacity;
} FileTable;

int ft_init();

#endif // FT_H