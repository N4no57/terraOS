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

#define INVALID_ID SIZE_MAX
typedef size_t id;

typedef struct VolumeEntry {
    id id;
    void *volume;
    FSType type;
} VolumeEntry;

typedef struct VolumeTable {
    VolumeEntry *entries;
    size_t length;
    size_t capacity;
} VolumeTable;

typedef struct fd_table { // per process file descriptors
    id *entries;    // id of file entry this fd points to
    int length;     // int instead of u32/u64/size_t because fd is of type int or sum
    int capacity;
} fd_table;

// global file table

typedef struct FileEntry {
    id inode_id;

    u32 flags;
    u32 ref_count;

    // file ops
} FileEntry;

typedef struct FileTable {
    FileEntry *entries;
    size_t length;
    size_t capacity;
} FileTable;

FSType detect_fs(u8 *boot_sector);
int fs_mount(BlockDevice *device);

int vol_table_init();
int register_volume(VolumeEntry *entry);
int unregister_volume(id volume_id);
VolumeEntry *get_volume(id volume_id);

int fd_init(fd_table *table);
int fd_add(fd_table *table, id fid);
int fd_remove(fd_table *table, int fd);
int fd_free(fd_table *table);


#endif // FS_H