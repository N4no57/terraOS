#ifndef FD_H
#define FD_H

#include "utils.h"

typedef struct fd_table { // per process file descriptors
    id *entries;    // id of file entry this fd points to
    int length;     // int instead of u32/u64/size_t because fd is of type int or sum
    int capacity;
} fd_table;

int fd_init(fd_table *table);
int fd_add(fd_table *table, id fid);
int fd_remove(fd_table *table, int fd);
int fd_free(fd_table *table);

#endif // FD_H 