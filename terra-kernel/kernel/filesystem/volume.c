#include "filesystem/volume.h"
#include "kheap.h"

VolumeTable volume_table;

id next_vol_id = 0;

id get_vol_table_id() {
    return next_vol_id++;
}

int vol_table_init() {
    volume_table.capacity = 8;
    volume_table.length = 0;
    volume_table.entries = kalloc(volume_table.capacity * sizeof(VolumeEntry));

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

    memcpy(&volume_table.entries[volume_table.length], entry, sizeof(VolumeEntry));
    volume_table.length++;

    return 0;
}

int unregister_volume(id volume_id) {
    VolumeEntry *volume = get_volume_entry(volume_id);
    if (volume == NULL) return -1; // Device not found

    // do a swap remove manoeuvre

    memcpy(&volume_table.entries[--volume_table.length], volume, sizeof(VolumeEntry ));

    return 0;
}

VolumeEntry *get_volume(id volume_id) {
    for (u64 i = 0; i < volume_table.length; i++) {
        if (volume_table.entries[i].id == volume_id) {
            return &volume_table.entries[i];
        }
    }
    return NULL; // Device not found
}
