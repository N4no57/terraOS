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
