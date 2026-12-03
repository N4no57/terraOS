#include "../headers/filesystem.h"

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

// FD table

int fd_init(fd_table *table) {
    table->capacity = 8;
    table->length = 0;
    table->entries = kalloc(table->capacity * sizeof(*table->entries));

    if (!table->entries) return -1;
    return 0;
}

// volume table
