#ifndef VOLUME_H
#define VOLUME_H

#include "utils.h"
#include "filesystem.h"

typedef struct VolumeEntry {
    id id;
    void *volume;

    // fs ops
    // all ops assume "cwd" as search location
    int (*get_entry)(VolumeEntry *, char *, void *); // data, name, entry
    int (*create_entry)(VolumeEntry *, char *, u8, u64);
    int (*delete_entry)(VolumeEntry *, char *);
    int (*read_entry)(VolumeEntry *, char *, u8 *, u64);
    int (*write_entry)(VolumeEntry *, char *, const u8 *, u64);
    int (*traverse_path)(VolumeEntry *, char *); // this one is special as if it starts with "/" then it assumes root
} VolumeEntry;

typedef struct VolumeTable {
    VolumeEntry *entries;
    size_t length;
    size_t capacity;
} VolumeTable;

int vol_table_init();
int register_volume(VolumeEntry *entry);
int unregister_volume(id volume_id);
VolumeEntry *get_volume(id volume_id);

#endif // VOLUME_H