#include <stdbool.h>

#include "filesystem/file_descriptor.h"
#include "kheap.h"

int fd_init(fd_table *table) {
    table->length = 0;
    table->capacity = 8;
    table->entries = kalloc(table->capacity * sizeof(*table->entries));

    if (!table->entries) return -1;
    return 0;
}

// the idea is the idx of the array is the FD and the id points to file table id
// returns file descriptor
int fd_add(fd_table *table, id fid) {
    // check if empty position
    size_t empty_idx;
    bool empty_spot = false;
    for (size_t i = 0; i < table->length; i++) {
        if (table->entries[i] == INVALID_ID) {
            empty_idx = i;
            empty_spot = true;
            break;
        }
    }

    if (empty_spot) {
        // insert here and return out
        table->entries[empty_idx] = fid;
        return (int)empty_idx;
    }

    // increase table length and insert
    if (table->length >= table->capacity) {
        table->capacity *= 2;
        table->entries = krealloc(table->entries, table->capacity * sizeof(*table->entries));
    }

    table->entries[table->length++] = fid;

    return (int)(table->length - 1);
}

int fd_remove(fd_table *table, int fd) {
    if (fd < 0) return -1;
    if (table->entries[fd] == INVALID_ID) return -1;
    table->entries[fd] = INVALID_ID;
}

int fd_free(fd_table *table) {
    kfree(table->entries);
    *table = (fd_table){
        .capacity = 0,
        .length = 0,
        .entries = NULL
    };
}
