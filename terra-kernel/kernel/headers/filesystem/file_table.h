#ifndef FT_H
#define FT_H

#include <stdbool.h>

#include "utils.h"

typedef struct FileEntry {
    u32 flags;

    u64 file_offset;
    u64 file_size;
    
    char *filename;

    void *fs_data; // data for the underlying operations

    // file ops

    i64 (*read)(struct FileEntry *, void *, u64);
    i64 (*write)(struct FileEntry *, const void *, u64);
    i32 (*close)(struct FileEntry *);
    
    bool valid;
} FileEntry;

typedef struct FileTable {
    FileEntry *entries;
    size_t length;
    size_t capacity;
} FileTable;

int ft_init();
int ft_add(FileEntry *entry);
int ft_remove(id fte_id);
FileEntry *ft_get(id fte_id);
FileEntry *ft_find(char *filename);

#endif // FT_H