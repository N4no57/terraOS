#ifndef VOLUME_H
#define VOLUME_H

#include "utils.h"
#include "filesystem.h"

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

int vol_table_init();
int register_volume(VolumeEntry *entry);
int unregister_volume(id volume_id);
VolumeEntry *get_volume(id volume_id);

#endif // VOLUME_H