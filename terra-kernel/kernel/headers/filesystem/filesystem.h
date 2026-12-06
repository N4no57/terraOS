#ifndef FS_H
#define FS_H

#include "utils.h"
#include "block_device.h"

// general kernel filesystem stuff

#define MAX_PATH 256

typedef enum FS_TYPE {
    FS_FAT12,
    FS_FAT16,
    FS_FAT32,
    FS_EXFAT,
    FS_NTFS,
    FS_UNKNOWN
} FSType;

FSType detect_fs(u8 *boot_sector);
int fs_mount(BlockDevice *device);

#endif // FS_H