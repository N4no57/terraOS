#ifndef FT_H
#define FT_H

#include <stdbool.h>

#include "utils.h"

typedef struct FileEntry {
    id inode_id;

    u32 flags;
    u32 ref_count;

    char *filename;

    bool valid;

    // file ops
} FileEntry;

typedef struct FileTable {
    FileEntry *entries;
    size_t length;
    size_t capacity;
} FileTable;

int ft_init();
int ft_add(FileEntry *entry);
int ft_remove(id fte_id);
FileTable *ft_get(id fte_id);
FileTable *ft_find(char *filename);

#endif // FT_H