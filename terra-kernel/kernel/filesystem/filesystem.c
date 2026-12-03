#include <stdbool.h>

#include "../headers/filesystem.h"
#include "../headers/kheap.h"

VolumeTable volume_table;
FileTable file_table;

FS_TYPE detect_fs(u8 *boot_sector) {
    if (*(u16 *)(boot_sector + 0x1FE) == 0xAA55) {
        u32 root_dir_sectors = ((*(u16 *)(boot_sector + 0x11) * 32) + (*(u16 *)(&boot_sector[0x0B]) - 1)) / *(u16 *)(&boot_sector[0x0B]);

        u32 sector_count = *(u16 *)(&boot_sector[0x13]) == 0 ? *(u32 *)(&boot_sector[0x20]) : *(u16 *)(&boot_sector[0x13]);

        u32 data_sectors = sector_count - (*(u16 *)(&boot_sector[0x0E]) + (boot_sector[0x10] * *(u16 *)(&boot_sector[0x16])) + root_dir_sectors);

        u32 total_clusters = data_sectors / boot_sector[0x0D];

        if (*(u16 *)(boot_sector + 0x0B) == 0) {
            return FS_EXFAT;
        } else if(total_clusters < 4085) {
            return FS_FAT12;
        } else if(total_clusters < 65525) {
            return FS_FAT16;
        } else {
            return FS_FAT32;
        }
    } else if (memcmp(boot_sector + 0x03, "NTFS    ", 8) == 0) {
        return FS_NTFS;
    }

    return FS_UNKNOWN;
}

// volume table

id next_vol_id = 0;

id get_vol_table_id() {
    return next_vol_id++;
}

int vol_table_init() {
    volume_table.capacity = 8;
    volume_table.length = 0;
    volume_table.entries = kalloc(file_table.capacity * sizeof(VolumeEntry));

    if (!volume_table.entries) return -1;
    return 0;
}

VolumeEntry *get_volume_entry(id volume_id) {
    for (u64 i = 0; i < volume_table.length; i++) {
        if (volume_table.entries[i].id == volume_id) {
            return &volume_table.entries[i];
        }
    }
    return NULL; // Device not found
}

int register_volume(VolumeEntry *entry) {
    if (volume_table.length >= volume_table.capacity) {
        volume_table.capacity *= 2;
        volume_table.entries = krealloc(volume_table.entries, volume_table.capacity * sizeof(*volume_table.entries));
    }

    entry->id = get_vol_table_id();

    memcpy(&volume_table.entries[volume_table.length++], entry, sizeof(VolumeEntry));

    return 0;
}

int unregister_volume(id volume_id) {
    VolumeEntry *volume = get_volume_entry(volume_id);
    if (volume == NULL) return -1; // Device not found

    // do a swap remove manoeuvre

    memcpy(&volume_table.entries[--volume_table.length], volume, sizeof(VolumeEntry ));

    return 0;
}

void *get_volume(id volume_id) {
    for (u64 i = 0; i < volume_table.length; i++) {
        if (volume_table.entries[i].id == volume_id) {
            return volume_table.entries[i].volume;
        }
    }
    return NULL; // Device not found
}

// FD table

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
    table->entries[fd] == INVALID_ID;
}

int fd_free(fd_table *table) {
    kfree(table->entries);
    *table = (fd_table){
        .capacity = 0,
        .length = 0,
        .entries = NULL
    };
}

// file table

int f_table_init() {
    file_table.length = 0;
    file_table.capacity = 8;
    file_table.entries = kalloc(file_table.capacity * sizeof(FileEntry));
    
    if (!file_table.entries) return -1;
    return 0;
}
