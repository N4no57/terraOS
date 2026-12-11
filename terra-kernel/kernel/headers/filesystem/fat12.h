#ifndef FAT12_H
#define FAT12_H

#include "filesystem.h"
#include "volume.h"
#include "utils.h"

typedef struct {
    u8 sectors_per_cluster; // Sectors per cluster
    u16 reserved_sectors; // Reserved sectors before FAT
    u8 num_fats; // Number of FAT tables (usually 2)
    u16 root_entry_count; // Number of root directory entries
    u8 media_descriptor; // Media descriptor type
    u16 sectors_per_fat; // Sectors per FAT table
    u32 hidden_sectors; // Hidden sectors before the partition
} fat12_header_t;

typedef struct __attribute__((packed)) {
    u8 order; // Order of this entry in the sequence of long name entries
    u16 name1[5]; // First 5 characters of the long name (UTF-16)
    u8 attributes; // Attributes (should be 0x0F for long name entries)
    u8 type; // Type (should be 0 for long name entries)
    u8 checksum; // Checksum of the short name
    u16 name2[6]; // Next 6 characters of the long name (UTF-16)
    u16 first_cluster_low; // Always 0 for long name entries
    u16 name3[2]; // Last 2 characters of the long name (UTF-16)
} fat12_long_name_entry_t;

typedef struct __attribute__((packed)) {
    u8 filename[8]; // Filename (8 characters)
    u8 extension[3]; // File extension (3 characters)
    u8 attributes; // File attributes
    u8 reserved; // Reserved for future use
    u8 creation_time_ticks; // Creation time in ticks
    u16 creation_time; // Creation time
    u16 creation_date; // Creation date
    u16 last_access_date; // Last access date
    u16 first_cluster_high; // High word of the first cluster number (FAT32 only)
    u16 last_modification_time; // Last modification time
    u16 last_modification_date; // Last modification date
    u16 first_cluster_low; // Low word of the first cluster number
    u32 file_size; // File size in bytes
} fat12_directory_entry_t;

typedef struct __attribute__((packed)) {
    fat12_long_name_entry_t long_name;
    fat12_directory_entry_t entry;
} fat12_directory_t;

typedef struct {
    fat12_header_t metadata;

    u32 cwd; // this is in sectors
    char path[MAX_PATH];

    id block_device;
} FAT12Volume;

// return value meaning:
// -1 general failure
// -2 entry not found
// -3 entry already exists
// -4 insufficient disk space
// -5 invalid filesystem/unsupported operation

int fat12_mount(FAT12Volume *volume, id block_device);

int fat12_get_entry(VolumeEntry *volume, char *name, fat12_directory_t *entry);

// int fat12_create_entry(VolumeEntry *volume, char name[8], char ext[3], u8 flags, u32 size);
// int fat12_delete_entry(VolumeEntry *volume, char name[8], char ext[3]);

// int fat12_read_entry(VolumeEntry *volume, char name[8], char ext[3], u8 **buffer, u32 *size);
// int fat12_write_entry(VolumeEntry *volume, char name[8], char ext[3], u8 *buffer, u32 size);

int fat12_traverse_path(VolumeEntry *volume, char *path);

#endif // FAT12_H