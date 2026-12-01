#include "../headers/fat12.h"
#include "../headers/kheap.h"

typedef enum fat12_entry_flags {
    FAT_READ_ONLY   = 0x01,
    FAT_HIDDEN      = 0x02,
    FAT_SYSTEM      = 0X04,
    FAT_VOLUME_ID   = 0X08,
    FAT_DIRECTORY   = 0X10,
    FAT_ARCHIVE     = 0X20,
} fat12_entry_flags;

int fat12_mount(FAT12Volume *volume, BlockDevice *device) {
    u8 boot_sector[512];

    if (device->read_sector(device, 0, 1, boot_sector) != 0) {
        return -1; // Error reading boot sector
    }

    volume->metadata = (fat12_header_t){
        .sectors_per_cluster = *(u8 *)(boot_sector + 13),
        .reserved_sectors = *(u16 *)(boot_sector + 14),
        .num_fats = *(u8 *)(boot_sector + 16),
        .root_entry_count = *(u16 *)(boot_sector + 17),
        .media_descriptor = *(u8 *)(boot_sector + 21),
        .sectors_per_fat = *(u16 *)(boot_sector + 22),
        .hidden_sectors = *(u32 *)(boot_sector + 28),
    };

    memcpy(volume->path, "/", 2);
    volume->cwd = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat;

    volume->device = device;

    return 0; // Successfully mounted
}

u32 cluster_to_sector(FAT12Volume *volume, u32 cluster) {
    u32 root_dir_sectors  = volume->metadata.root_entry_count * 32 / volume->device->sector_size;
    u32 first_data_sector = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat + root_dir_sectors;
    u32 first_sector_of_cluster = first_data_sector + (cluster - 2) * volume->metadata.sectors_per_cluster;

    return first_sector_of_cluster;
}

u32 sector_to_cluster(FAT12Volume *volume, u32 sector) {
    u32 root_dir_sectors  = volume->metadata.root_entry_count * 32 / volume->device->sector_size;
    u32 first_data_sector = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat + root_dir_sectors;
    u32 cluster = (sector - first_data_sector) / volume->metadata.sectors_per_cluster + 2;

    return cluster;
}

u16 fat12_read(const u8 *fat, u16 cluster) {
    size_t offset = cluster + cluster / 2;

    if (cluster & 1)
        return ((fat[offset] >> 4) | (fat[offset + 1] << 4)) & 0xFFF;

    return (fat[offset] | ((fat[offset + 1] & 0x0F) << 8));
}

void fat12_write(u8 *fat, u16 cluster, u16 value) {
    size_t offset = cluster + cluster / 2;
    value &= 0xFFF;

    if (cluster & 1) {
        fat[offset] = (fat[offset] & 0x0F) | ((value & 0x0F) << 4);
        fat[offset + 1] = (value >> 4) & 0xFF;
    } else {
        fat[offset] = value & 0xFF;
        fat[offset + 1] = (fat[offset + 1] & 0xF0) | ((value >> 8) & 0x0F);
    }
}

int load_fat(FAT12Volume *volume, u8 *FAT) {
    // assume FAT array sizing is handled outside of this function

    return volume->device->read_sector(volume->device, volume->metadata.reserved_sectors, volume->metadata.sectors_per_fat, FAT);
}

int save_fat(FAT12Volume *volume, u8 *FAT) {
    // assume FAT array sizing is handled outside of this function

    volume->device->write_sector(volume->device, volume->metadata.reserved_sectors, volume->metadata.sectors_per_fat, FAT);
    return volume->device->write_sector(volume->device, volume->metadata.reserved_sectors + volume->metadata.sectors_per_fat, volume->metadata.sectors_per_fat, FAT);
}

int get_cluster_chain(FAT12Volume *volume, u16 **cluster_chain, u32 *length, u32 start_cluster) {
    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * volume->device->sector_size * sizeof(u8));

    load_fat(volume, FAT);

    *length = 0;
    u32 capacity = 8;
    *cluster_chain = kalloc(capacity);

    if (!(*cluster_chain)) return -1;

                u16 current = start_cluster;

    while (current != 0xFFF) {
        if (*length >= capacity) {
            capacity *= 2;
            u16 *temp = krealloc(*cluster_chain, capacity);
        
            if (!temp) return -1;
            *cluster_chain = temp;
        }

        (*cluster_chain)[(*length)++] = current;
        current = fat12_read(FAT, current);
    }

    kfree(FAT);

    return 0;
}

int allocate_cluster_chain(FAT12Volume *volume, u16 **cluster_chain, u32 *length, u32 count) {
    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * volume->device->sector_size * sizeof(u8));

    load_fat(volume, FAT);

    *length = 0;
    *cluster_chain = kalloc(count * sizeof(u16));

    u32 fat_index = 0;
    u32 n = count;
    while (n > 0 && fat_index < volume->metadata.sectors_per_fat * volume->device->sector_size * sizeof(u8)) {
        u16 entry = fat12_read(FAT, fat_index);
        if (entry == 0x000) {
            (*cluster_chain)[(*length)++] = fat_index & 0xFFF;
            n -= 1;
        }

        fat_index += 1;
    }

    if (n > 0) {
        return -1; // Not enough memory
    }

    for (int i = 0; i < *length; i++) {
        fat12_write(FAT, (*cluster_chain)[i], (*cluster_chain)[i + 1]);
    }

    fat12_write(FAT, (*cluster_chain)[(*length)-1], 0xFFF); // EOF

    save_fat(volume, FAT);

    kfree(FAT);

    return 0;
}

int free_cluster_chain(FAT12Volume *volume, u32 start_cluster) {
    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * volume->device->sector_size * sizeof(u8));

    load_fat(volume, FAT);

    u16 current = start_cluster;
    while (current != 0xFFF) {
        u16 next_cluster = fat12_read(FAT, current);
        fat12_write(FAT, current, 0);
        if (next_cluster == 0xFFF) break;
        
        current = next_cluster;
    }

    save_fat(volume, FAT);

    kfree(FAT);

    return 0;


}

int extend_cluster_chain(FAT12Volume *volume, u16 **cluster_chain, u32 *length, u32 additional_count) {
    // needs to take current cluster chain and add more clusters to it
    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * volume->device->sector_size * sizeof(u8));

    load_fat(volume, FAT);

    u32 old_length = *length;
    u16 *old_chain = *cluster_chain;

    *length = old_length;
    *cluster_chain = krealloc(*cluster_chain, (old_length + additional_count) * sizeof(u16));

    u32 fat_index = 0;
    u32 n = additional_count;
    while (n > 0 && fat_index < volume->metadata.sectors_per_fat * volume->device->sector_size * sizeof(u8)) {
        u16 entry = fat12_read(FAT, fat_index);
        void *test = (void*)((u64)entry);
        if (entry == 0x000) {
            (*cluster_chain)[(*length)++] = fat_index & 0xFFF;
            n -= 1;
        }

        fat_index += 1;
    }

    if (n > 0) {
        return -1; // Not enough memory
    }
}

void short_name_to_long_name(char name[8], char ext[3], char long_name[13*2]) {
    memset(long_name, 0, 13*2);

    u8 long_name_idx = 0;
    
    for (u8 i = 0; i < 8; i++) {
        if (name[i] == 0) break;

        long_name[long_name_idx] = name[i];
        long_name_idx += 2;
    }

    if (ext[0] == 0) return;

    long_name[long_name_idx] = '.';
    long_name_idx += 2;

    for (u8 i = 0; i < 3; i++) {
        if (ext[i] == 0) break;

        long_name[long_name_idx] = ext[i];
        long_name_idx += 2;
    }
}

int delete_entry(FAT12Volume *volume, char name[8], char ext[3]) {
    return 0;
}

fat12_directory_t generate_entry(char name[8], char ext[3], u8 flags) {
    fat12_directory_t entry = {
        .entry = {
            .attributes = flags,
            .reserved = 0,
            .creation_time = 0xFF, // TODO
            .creation_date = 0xFF, // TODO
            .last_access_date = 0xFF, // TODO
            .first_cluster_high = 0,
            .last_modification_time = 0xFF, // TODO
            .last_modification_date = 0xFF, // TODO
            .first_cluster_low = 0,
            .file_size = 0
        },
        .long_name = {
            .order = 0x41,
            .attributes = 0x0F,
            .type = 0,
            .first_cluster_low = 0,
        }
    };

    memcpy(entry.entry.filename, name, 8);
    memcpy(entry.entry.extension, ext, 3);

    u16 long_name[13];
    short_name_to_long_name((char *)entry.entry.filename, (char *)entry.entry.extension, (char *)long_name);

    memcpy(entry.long_name.name1, long_name, sizeof(u16) * 5);
    memcpy(entry.long_name.name2, long_name + 5, sizeof(u16) * 6);
    memcpy(entry.long_name.name3, long_name + 11, sizeof(u16) * 2);

    return entry;
}

int create_entry(FAT12Volume *volume, char name[8], char ext[3], u8 flags) {
    fat12_directory_t entry = generate_entry(name, ext, flags);

    char sector[volume->device->sector_size * volume->metadata.sectors_per_cluster];

    u16 entry_location = 0;

    volume->device->read_sector(volume->device, volume->cwd, 1, sector);

    for (int j = 0; j < volume->device->sector_size * volume->metadata.sectors_per_cluster / 64; j++) {
        if (sector[j*64] == 0 || sector[j*64] == 0xE5) {
            entry_location = j*64;
            break;
        }
    }

    memcpy(&sector[entry_location], &entry, sizeof(entry));

    return volume->device->write_sector(volume->device, volume->cwd, 1, sector);
}

int get_entry(FAT12Volume *volume, char name[8], char ext[3]) {
    return 0;
}

int read_entry(FAT12Volume *volume, char name[8], char ext[3]) {
    return 0;
}

int write_entry(FAT12Volume *volume, char name[8], char ext[3]) {
    return 0;
}
