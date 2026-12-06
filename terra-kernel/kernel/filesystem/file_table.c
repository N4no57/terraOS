#include "filesystem/file_table.h"
#include "kheap.h"

FileTable file_table;

int ft_init() {
    file_table.length = 0;
    file_table.capacity = 8;
    file_table.entries = kalloc(file_table.capacity * sizeof(FileEntry));
    
    if (!file_table.entries) return -1;
    return 0;
}

int ft_add(FileEntry *entry) {
    size_t empty_idx;
    bool empty_spot = false;
    for (u64 i = 0; i < file_table.length; i++) {
        if (!file_table.entries[i].valid) {
            empty_idx = i;
            empty_spot = true;
            break;
        }
    }

    if (empty_spot) {
        memcpy(file_table.entries + empty_idx, entry, sizeof(FileEntry));
        return 0;
    }

    if (file_table.length >= file_table.capacity) {
        file_table.capacity *= 2;
        FileEntry *entries = krealloc(file_table.entries, file_table.capacity * sizeof(FileEntry));
        if (!entries) {
            panic("ho-oh");
        }
        file_table.entries = entries;
    }

    memcpy(file_table.entries + file_table.length, entry, sizeof(FileEntry));
    file_table.length++;

    return 0;
}

int ft_remove(id fte_id) {
    file_table.entries[fte_id].valid = false;
    return 0;
}

FileEntry *ft_get(id fte_id) {
    return &file_table.entries[fte_id];
}

FileEntry *ft_find(char *filename) {
    for (u64 i = 0; i < file_table.length; i++) {
        if (strcmp(filename, file_table.entries[i].filename) == 0) {
            return &file_table.entries[i];
        }
    }

    return NULL;
}
