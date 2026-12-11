#include "filesystem/filesystem.h"
#include "filesystem/volume.h"
#include "filesystem/fat12.h"
#include "kheap.h"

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

int fs_mount(BlockDevice *device) {
    u8 *boot_sector = kalloc(device->sector_size);
    device->read_sector(device, 0, 1, boot_sector);

    FSType type = detect_fs(boot_sector);

    if (type == FS_UNKNOWN) return -1;

    VolumeEntry entry = {0};

    switch (type) {
        case FS_FAT12: {
            FAT12Volume *volume = kalloc(sizeof(FAT12Volume));
            fat12_mount(volume, device->id);
            entry.volume_data = volume;

            entry.traverse_path = fat12_traverse_path;
            entry.get_entry = fat12_get_entry;
            entry.create_entry = fat12_create_entry;
            entry.delete_entry = fat12_delete_entry;
            entry.read_entry = fat12_read_entry;
            entry.write_entry = fat12_write_entry;

            break;
        } default: {
            return -1;
        }
    }

    register_volume(&entry);

    return entry.id;
}

// file table
