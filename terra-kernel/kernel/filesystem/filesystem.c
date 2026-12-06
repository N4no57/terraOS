#include <stdbool.h>

#include "../headers/filesystem.h"
#include "../headers/volume.h"
#include "../headers/kheap.h"

FileTable file_table;

FSType detect_fs(u8 *boot_sector) {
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

typedef struct {
    u8 sectors_per_cluster; // Sectors per cluster
    u16 reserved_sectors; // Reserved sectors before FAT
    u8 num_fats; // Number of FAT tables (usually 2)
    u16 root_entry_count; // Number of root directory entries
    u8 media_descriptor; // Media descriptor type
    u16 sectors_per_fat; // Sectors per FAT table
    u32 hidden_sectors; // Hidden sectors before the partition
} fat12_header_t;

typedef struct {
    fat12_header_t metadata;

    u32 cwd; // this is in sectors
    char path[MAX_PATH];

    BlockDevice *device;
} FAT12Volume;

int fat12_mount(FAT12Volume *volume, BlockDevice *device);

int fs_mount(BlockDevice *device) {
    u8 *boot_sector = kalloc(device->sector_size);
    device->read_sector(device, 0, 1, boot_sector);

    FSType type = detect_fs(boot_sector);

    if (type == FS_UNKNOWN) return -1;

    VolumeEntry entry = {
        .type = type,
        .volume = NULL
    };

    switch (type) {
        case FS_FAT12: {
            FAT12Volume *volume = kalloc(sizeof(FAT12Volume));
            fat12_mount(volume, device);
            entry.volume = volume;
            break;
        } default: {
            return -1;
        }
    }

    register_volume(&entry);

    return entry.id;
}

// file table

int f_table_init() {
    file_table.length = 0;
    file_table.capacity = 8;
    file_table.entries = kalloc(file_table.capacity * sizeof(FileEntry));
    
    if (!file_table.entries) return -1;
    return 0;
}
