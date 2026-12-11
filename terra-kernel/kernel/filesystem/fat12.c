#include <stdbool.h>

#include "filesystem/fat12.h"
#include "kheap.h"

#define ROOT_DIR_CLUSTER 0

/* //! THIS IS FOR TEMP REASONS
typedef struct FAT12File {
    VolumeEntry *volume;
    u8 *buff;
    u64 size;
} FAT12File;
*/

typedef enum fat12_entry_flags {
    FAT_READ_ONLY   = 0x01,
    FAT_HIDDEN      = 0x02,
    FAT_SYSTEM      = 0X04,
    FAT_VOLUME_ID   = 0X08,
    FAT_DIRECTORY   = 0X10,
    FAT_ARCHIVE     = 0X20,
} fat12_entry_flags;

typedef struct {
    u32 cluster;
    u32 index;
    bool valid;
} entry_get_t;

// TODO implement some method to group clusters into bigger consecutive reads
typedef struct {
    u32 cluster;
    u32 consecutive_count;
} cluster_chain_item;


// helper functions
u32 cluster_to_sector(FAT12Volume *volume, u32 cluster) {
    BlockDevice *device = get_block_device(volume->block_device);

    u32 root_dir_sectors  = volume->metadata.root_entry_count * 32 / device->sector_size;
    u32 first_data_sector = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat + root_dir_sectors;
    u32 first_sector_of_cluster = first_data_sector + (cluster - 2) * volume->metadata.sectors_per_cluster;

    return first_sector_of_cluster;
}

u32 sector_to_cluster(FAT12Volume *volume, u32 sector) {
    BlockDevice *device = get_block_device(volume->block_device);

    u32 root_dir_sectors  = volume->metadata.root_entry_count * 32 / device->sector_size;
    u32 first_data_sector = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat + root_dir_sectors;
    u32 cluster = (sector - first_data_sector) / volume->metadata.sectors_per_cluster + 2;

    return cluster;
}

bool root_dir_sector(FAT12Volume *volume, u32 sector) {
    BlockDevice *device = get_block_device(volume->block_device);

    u32 root_dir_sectors  = volume->metadata.root_entry_count * 32 / device->sector_size;
    u32 first_data_sector = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat + root_dir_sectors;

    return sector < first_data_sector;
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
    BlockDevice *device = get_block_device(volume->block_device);

    return device->read_sector(device, volume->metadata.reserved_sectors, volume->metadata.sectors_per_fat, FAT);
}

int save_fat(FAT12Volume *volume, u8 *FAT) {
    // assume FAT array sizing is handled outside of this function
    BlockDevice *device = get_block_device(volume->block_device);

    int result = device->write_sector(device, volume->metadata.reserved_sectors, volume->metadata.sectors_per_fat, FAT);
    if (result != 0) return result;

    return device->write_sector(device, volume->metadata.reserved_sectors + volume->metadata.sectors_per_fat, volume->metadata.sectors_per_fat, FAT);
}

int get_cluster_chain(FAT12Volume *volume, u16 **cluster_chain, u32 *length, u32 start_cluster) {
    BlockDevice *device = get_block_device(volume->block_device);

    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * device->sector_size * sizeof(u8));

    int result = load_fat(volume, FAT);
    if (result != 0) {
        kfree(FAT);
        return -1;
    }

    *length = 0;
    u32 capacity = 8;
    *cluster_chain = kalloc(capacity * sizeof(u16));
    if (!(*cluster_chain)) {
        kfree(FAT);
        return -1;
    }

    u16 current = start_cluster;

    while (current != 0xFFF) {
        if (*length >= capacity) {
            capacity *= 2;
            u16 *temp = krealloc(*cluster_chain, capacity * sizeof(u16));
            if (!temp) {
                kfree(FAT);
                kfree(*cluster_chain);
                *cluster_chain = NULL;
                return -1;
            }

            *cluster_chain = temp;
        }

        (*cluster_chain)[(*length)++] = current;
        current = fat12_read(FAT, current);
    }

    kfree(FAT);

    return 0;
}

int allocate_cluster_chain(FAT12Volume *volume, u16 **cluster_chain, u32 count) {
    BlockDevice *device = get_block_device(volume->block_device);

    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * device->sector_size * sizeof(u8));

    int result = load_fat(volume, FAT);
    if (result != 0) {
        kfree(FAT);
        return -1;
    }

    u32 length = 0;
    *cluster_chain = kalloc(count * sizeof(u16));
    if (!(*cluster_chain)) {
        kfree(FAT);
        *cluster_chain = NULL;
        return -1;
    }

    u32 fat_index = 0;
    u32 n = count;
    while (n > 0 && fat_index < sector_to_cluster(volume, device->sector_count)) { // TODO bug here with the second condition
        u16 entry = fat12_read(FAT, fat_index);
        if (entry == 0x000) {
            (*cluster_chain)[length++] = fat_index & 0xFFF;
            n -= 1;
        }

        fat_index += 1;
    }

    if (n > 0) {
        kfree(FAT);
        kfree(*cluster_chain);
        *cluster_chain = NULL;
        return -4; // Not enough memory
    }

    for (int i = 0; i < count-1; i++) {
        fat12_write(FAT, (*cluster_chain)[i], (*cluster_chain)[i + 1]);
    }

    fat12_write(FAT, (*cluster_chain)[count-1], 0xFFF); // EOF

    result = save_fat(volume, FAT);
    if (result != 0) {
        kfree(*cluster_chain);
        *cluster_chain = NULL;
        result = -1;
    }

    kfree(FAT);
    return 0;
}

int extend_cluster_chain(FAT12Volume *volume, u16 **cluster_chain, u32 *length, u32 additional_count) {
    BlockDevice *device = get_block_device(volume->block_device);

    // needs to take current cluster chain and add more clusters to it
    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * device->sector_size * sizeof(u8));

    int result = load_fat(volume, FAT);
    if (result != 0) {
        kfree(FAT);
        return -1;
    }

    u32 old_length = *length;
    u16 *old_chain = *cluster_chain;

    *length = old_length;
    *cluster_chain = krealloc(old_chain, (old_length + additional_count) * sizeof(u16));
    if (!(*cluster_chain)) {
        kfree(FAT);
        *cluster_chain = old_chain;
        return -1;
    }

    u32 fat_index = 0;
    u32 n = additional_count;
    while (n > 0 && fat_index < sector_to_cluster(volume, device->sector_count)) {
        u16 entry = fat12_read(FAT, fat_index);
        if (entry == 0x000) {
            (*cluster_chain)[(*length)++] = fat_index & 0xFFF;
            n -= 1;
        }

        fat_index += 1;
    }

    if (n > 0) {
        kfree(FAT);
        if (*cluster_chain != old_chain) kfree(*cluster_chain);
        *cluster_chain = old_chain;
        return -4; // Not enough disk space
    }

    for (int i = old_length-1; i < (*length)-1; i++) {
        fat12_write(FAT, (*cluster_chain)[i], (*cluster_chain)[i + 1]);
    }

    fat12_write(FAT, (*cluster_chain)[(*length)-1], 0xFFF); // EOF

    result = save_fat(volume, FAT);
    if (result != 0) {
        if (*cluster_chain != old_chain) kfree(*cluster_chain);
        *cluster_chain = old_chain;
        result = -1;
    }

    if (*cluster_chain != old_chain) kfree(old_chain);

    kfree(FAT);
    return result;
}

int free_cluster_chain(FAT12Volume *volume, u32 start_cluster) {
    BlockDevice *device = get_block_device(volume->block_device);

    u8 *FAT = kalloc(volume->metadata.sectors_per_fat * device->sector_size * sizeof(u8));

    int result = load_fat(volume, FAT);
    if (result != 0) {
        kfree(FAT);
        return -1;
    }

    u16 current = start_cluster;
    while (current != 0xFFF) {
        u16 next_cluster = fat12_read(FAT, current);
        fat12_write(FAT, current, 0);
        if (next_cluster == 0xFFF) break;
        
        current = next_cluster;
    }

    result = save_fat(volume, FAT);
    if (result != 0) result = -1;

    kfree(FAT);
    return result;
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

fat12_directory_t generate_entry(char name[8], char ext[3], u8 flags, u32 size) {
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
            .file_size = size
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

entry_get_t get_entry(FAT12Volume *volume, char name[8], char ext[3]) {
    BlockDevice *device = get_block_device(volume->block_device);

    if (root_dir_sector(volume, volume->cwd)) {
        u32 root_dir_sectors = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat;
        u32 root_dir_size = volume->metadata.root_entry_count * 32 / device->sector_size;

        u8 *root_dir = kalloc(device->sector_size * root_dir_size);

        device->read_sector(device, root_dir_sectors, root_dir_size, root_dir);

        for (u32 i = 0; i < root_dir_size * device->sector_size / 64; i++) {
            fat12_directory_t *dir_entry = &((fat12_directory_t *)root_dir)[i];

            if (memcmp(dir_entry->entry.filename, name, 8) == 0 && memcmp(dir_entry->entry.extension, ext, 3) == 0) {
                kfree(root_dir);
                return (entry_get_t){.valid = true, .cluster = ROOT_DIR_CLUSTER, .index = i};
            }
        }

        kfree(root_dir);
        return (entry_get_t){.valid = false};
    }

    u32 length;
    u16 *cluster_chain;

    get_cluster_chain(volume, &cluster_chain, &length, sector_to_cluster(volume, volume->cwd));

    u8 *cluster = kalloc(device->sector_size * volume->metadata.sectors_per_cluster);

    for (u16 i = 0; i < length; i++) {
        u32 sector = cluster_to_sector(volume, cluster_chain[i]);

        device->read_sector(device, sector, volume->metadata.sectors_per_cluster, cluster);
        for (u64 i = 0; i < device->sector_size * volume->metadata.sectors_per_cluster / 64; i++) {
            fat12_directory_t *entry = &((fat12_directory_t *)cluster)[i];

            if (memcmp(entry->entry.filename, name, 8) == 0 && memcmp(entry->entry.extension, ext, 3) == 0) {
                kfree(cluster);
                kfree(cluster_chain);
                return (entry_get_t){.valid = true, .cluster = cluster_chain[i], .index = i};
            }
        }
    }

    kfree(cluster);
    kfree(cluster_chain);

    return (entry_get_t){.valid = false};
}

int get_fat12_name(char *name, char fName[8], char ext[3]) {
    bool dot;
    u8 dot_idx = 0;
    u8 len = 0;
    while (name[len] != 0x0) {
        if (name[len] == '.') dot = true;

        if (!dot) dot_idx++;
        len++;
    }

    u8 copy_len = dot_idx > 8 ? 8 : dot_idx;
    memcpy(fName, name, copy_len);

    if (copy_len < 8) memset(fName + copy_len, 0x20, 8 - copy_len);

    copy_len = dot_idx + 4 > len ? len - dot_idx - 1: 3;
    memcpy(ext, name + dot_idx + 1, copy_len);

    if (copy_len < 3) memset(ext + copy_len, 0x20, 3 - copy_len);
}

// void API facing get functions
int fat12_mount(FAT12Volume *volume, id block_device) {
    BlockDevice *device = get_block_device(block_device);

    int result = 0;
    u8 *boot_sector = kalloc(device->sector_size * sizeof(u8));

    if (device->read_sector(device, 0, 1, boot_sector) != 0) {
        result = -1;
        goto cleanup;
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

    volume->block_device = block_device;

    memcpy(volume->path, "/", 2);
    volume->cwd = volume->metadata.reserved_sectors + volume->metadata.num_fats * volume->metadata.sectors_per_fat; // root directory

    cleanup:
    kfree(boot_sector);
    return result; // Successfully mounted
}

int fat12_get_entry(VolumeEntry *volume, char *name, void *entry) {
    // need to split name into the 8 char name and 3 char ext
    // take name: "file.txt", "kernel.bin", "test.elf", "banananana.bean"
    // find the the point and truncate to the chars
    // truncate from start

    char fName[8];
    char ext[3];

    get_fat12_name(name, fName, ext);

    FAT12Volume *fat12 = volume->volume_data;

    BlockDevice *device = get_block_device(fat12->block_device);

    int result = 0;
    entry_get_t entry_info = get_entry(fat12, name, ext);

    if (!entry_info.valid) return -2;

    if (entry_info.cluster == ROOT_DIR_CLUSTER) {
        u32 root_dir_sectors = fat12->metadata.reserved_sectors + fat12->metadata.num_fats * fat12->metadata.sectors_per_fat;
        u32 root_dir_size = fat12->metadata.root_entry_count * 32 / device->sector_size;

        u8 *root_dir = kalloc(device->sector_size * root_dir_size * sizeof(u8));
        if (!root_dir) return -1;

        result = device->read_sector(device, root_dir_sectors, root_dir_size, root_dir);
        if (result != 0) {
            kfree(root_dir);
            return -1;
        }

        memcpy((fat12_directory_t *)entry, &(root_dir[entry_info.index * 64]), sizeof(fat12_directory_t));

        kfree(root_dir);
        return 0;
    }

    u32 sector = cluster_to_sector(fat12, entry_info.cluster);
    u8 *cluster = kalloc(device->sector_size * fat12->metadata.sectors_per_cluster);
    if (!cluster) return -1;

    result = device->read_sector(device, sector, fat12->metadata.sectors_per_cluster, cluster);
    if (result != 0) {
        kfree(cluster);
        return -1;
    }

    memcpy((fat12_directory_t *)entry, &cluster[entry_info.index * 64], sizeof(fat12_directory_t));

    kfree(cluster);
    return 0;
}

int fat12_create_entry(VolumeEntry *volume, char *name, u8 flags, u64 size) {
    char fName[8];
    char ext[3];

    get_fat12_name(name, fName, ext);

    FAT12Volume *fat12 = volume->volume_data;

    BlockDevice *device = get_block_device(fat12->block_device);

    int result = 0;
    entry_get_t entry_info = get_entry(fat12, fName, ext);
    if (entry_info.valid == true) return -3;

    fat12_directory_t entry = generate_entry(fName, ext, flags, size);

    u32 length = size / (device->sector_size * fat12->metadata.sectors_per_cluster) + 1;
    u16 *cluster_chain;

    {
        // allocate cluster chain for new entry
        result = allocate_cluster_chain(fat12, &cluster_chain, length);
        if (result != 0) { // TODO ensure that failed cluster allocated leaves cluster_chain parameter to a nullptr
            if (cluster_chain != NULL) kfree(cluster_chain);
            return -1;
        }

        u32 start_cluster = cluster_chain[0];
        kfree(cluster_chain);

        entry.entry.first_cluster_low = start_cluster & 0xFFFF;
        entry.entry.first_cluster_high = (start_cluster >> 16) & 0xFFFF;
    }

    if (root_dir_sector(fat12, fat12->cwd)) {
        u32 root_dir_sectors = fat12->metadata.reserved_sectors + fat12->metadata.num_fats * fat12->metadata.sectors_per_fat;
        u32 root_dir_size = fat12->metadata.root_entry_count * 32 / device->sector_size;

        u8 *root_dir = kalloc(device->sector_size * root_dir_size);
        if (!root_dir) return -1;

        result = device->read_sector(device, root_dir_sectors, root_dir_size, root_dir);
        if (result != 0) {
            kfree(root_dir);
            return -1;
        }

        for (u32 i = 0; i < root_dir_size * device->sector_size / 64; i++) {
            fat12_directory_t *dir_entry = &((fat12_directory_t *)root_dir)[i];

            if (dir_entry->entry.filename[0] == 0 || dir_entry->entry.filename[0] == 0xE5) {
                memcpy(dir_entry, &entry, sizeof(entry));
                int result = device->write_sector(device, root_dir_sectors, root_dir_size, root_dir);
                kfree(root_dir);
                return result;
            }
        }

        kfree(root_dir);
        return -4;
    }

    get_cluster_chain(fat12, &cluster_chain, &length, sector_to_cluster(fat12, fat12->cwd));

    u8 *cluster = kalloc(device->sector_size * fat12->metadata.sectors_per_cluster);

    for (u16 i = 0; i < length; i++) {
        u32 sector = cluster_to_sector(fat12, cluster_chain[i]);

        device->read_sector(device, sector, fat12->metadata.sectors_per_cluster, cluster);
        for (int j = 0; j < device->sector_size * fat12->metadata.sectors_per_cluster / 64; j++) {
            if (cluster[j*64] == 0 || cluster[j*64] == 0xE5) {
                memcpy(&cluster[j*64], &entry, sizeof(entry));

                int result = device->write_sector(device, sector, fat12->metadata.sectors_per_cluster, cluster);
                
                if (result != 0) result = -1;
                
                kfree(cluster_chain);
                kfree(cluster);
                return result;
            }
        }
    }

    kfree(cluster);
    kfree(cluster_chain);
    return -4;
}

int fat12_delete_entry(VolumeEntry *volume, char *name) {
    char fName[8];
    char ext[3];

    get_fat12_name(name, fName, ext);

    FAT12Volume *fat12 = volume->volume_data;

    BlockDevice *device = get_block_device(fat12->block_device);

    int result = 0;
    entry_get_t entry_info = get_entry(fat12, fName, ext);

    if (!entry_info.valid) {
        return -2; // Entry not found
    }

    if (entry_info.cluster == ROOT_DIR_CLUSTER) {
        u32 root_dir_sectors = fat12->metadata.reserved_sectors + fat12->metadata.num_fats * fat12->metadata.sectors_per_fat;
        u32 root_dir_size = fat12->metadata.root_entry_count * 32 / device->sector_size;

        u8 *root_dir = kalloc(device->sector_size * root_dir_size);
        if (!root_dir) return -1;

        result = device->read_sector(device, root_dir_sectors, root_dir_size, root_dir);
        if (result != 0) {
            kfree(root_dir);
            return -1;
        }

        fat12_directory_t *entry = &((fat12_directory_t *)root_dir)[entry_info.index];

        result = free_cluster_chain(fat12, entry->entry.first_cluster_low | (entry->entry.first_cluster_high << 16));
        if (result != 0 ) {
            kfree(root_dir);
            return -1;
        }

        entry->entry.filename[0] = 0xE5; // Mark as deleted
        entry->long_name.order = 0xE5; // Mark long name entry as deleted

        result = device->write_sector(device, root_dir_sectors, root_dir_size, root_dir);
        if (result != 0) result = -1;

        kfree(root_dir);
        return result;
    }

    u8 *cluster = kalloc(device->sector_size * fat12->metadata.sectors_per_cluster);
    if (!cluster) return -1;

    u32 sector = cluster_to_sector(fat12, entry_info.cluster);

    result = device->read_sector(device, sector, fat12->metadata.sectors_per_cluster, cluster);
    if (result != 0) {
        kfree(cluster);
        return -1;
    }

    fat12_directory_t *entry = &((fat12_directory_t *)cluster)[entry_info.index];

    result = free_cluster_chain(fat12, entry->entry.first_cluster_low | (entry->entry.first_cluster_high << 16));
    if (result != 0) {
        kfree(cluster);
        return -1;
    }

    entry->entry.filename[0] = 0xE5; // Mark as deleted
    entry->long_name.order = 0xE5; // Mark long name entry as deleted

    result = device->write_sector(device, sector, fat12->metadata.sectors_per_cluster, cluster);
    if (result != 0) result = -1;

    kfree(cluster);
    return result;
}

// folders don't count as readable/writable but they are "readable"/"writable" through create and delete entry
int fat12_read_entry(VolumeEntry *volume, char *name, u8 **buffer, u64 *size) {
    char fName[8];
    char ext[3];

    get_fat12_name(name, fName, ext);

    FAT12Volume *fat12 = volume->volume_data;

    BlockDevice *device = get_block_device(fat12->block_device);

    int result = 0; // TODO return error if folder
    *buffer = NULL;

    entry_get_t entry_info = get_entry(fat12, fName, ext);

    if (!entry_info.valid) {
        return -2; // Entry not found
    }

    if (entry_info.cluster == ROOT_DIR_CLUSTER) {
        u32 root_dir_sectors = fat12->metadata.reserved_sectors + fat12->metadata.num_fats * fat12->metadata.sectors_per_fat;
        u32 root_dir_size = fat12->metadata.root_entry_count * 32 / device->sector_size;

        u8 *root_dir = kalloc(device->sector_size * root_dir_size);
        if (!root_dir) return -1;

        result = device->read_sector(device, root_dir_sectors, root_dir_size, root_dir);
        if (result != 0) {
            kfree(root_dir);
            return -1;
        }

        fat12_directory_t *entry = &((fat12_directory_t *)root_dir)[entry_info.index];

        u32 data_cluster = entry->entry.first_cluster_low;
        data_cluster |= entry->entry.first_cluster_high << 16;

        *size = entry->entry.file_size;
        u32 cluster_size = (*size / (device->sector_size * fat12->metadata.sectors_per_cluster) + 1);
        *buffer = kalloc(cluster_size * device->sector_size * fat12->metadata.sectors_per_cluster * sizeof(u8));
        if (!buffer) {
            kfree(root_dir);
            return -1;
        }

        kfree(root_dir);
        root_dir = NULL;

        u32 length;
        u16 *cluster_chain = NULL;

        result = get_cluster_chain(fat12, &cluster_chain, &length, data_cluster);
        if (result != 0) { // TODO check ts bro
            if (cluster_chain) kfree(cluster_chain);
            kfree(*buffer);
            *buffer = NULL;
            return -1;
        }

        u32 bytes_read = 0;

        for (u32 i = 0; i < length; i++) {
            u32 sector = cluster_to_sector(fat12, cluster_chain[i]);
            
            result = device->read_sector(device, sector, fat12->metadata.sectors_per_cluster, (void *)((*buffer) + bytes_read));
            if (result != 0) {
                kfree(cluster_chain);
                kfree(*buffer);
                *buffer = NULL;
                return -1;
            }

            bytes_read += device->sector_size * fat12->metadata.sectors_per_cluster;
        }

        kfree(cluster_chain);
        return 0;
    }

    u32 sector = cluster_to_sector(fat12, entry_info.cluster);
    u8 *cluster = kalloc(device->sector_size * fat12->metadata.sectors_per_cluster);
    if (!cluster) return -1;

    result = device->read_sector(device, sector, fat12->metadata.sectors_per_cluster, cluster);
    if (result != 0) {
        kfree(cluster);
        return -1;
    }

    fat12_directory_t *entry = &((fat12_directory_t *)cluster)[entry_info.index];

    u32 data_cluster = entry->entry.first_cluster_low;
    data_cluster |= entry->entry.first_cluster_high << 16;

    *size = entry->entry.file_size;
    u32 cluster_size = (*size / (device->sector_size * fat12->metadata.sectors_per_cluster) + 1);
    *buffer = kalloc(cluster_size * device->sector_size * fat12->metadata.sectors_per_cluster * sizeof(u8));
    if (!buffer) {
        kfree(cluster);
        return -1;
    }

    kfree(cluster);
    cluster = NULL;

    u32 length;
    u16 *cluster_chain = NULL;

    result = get_cluster_chain(fat12, &cluster_chain, &length, data_cluster);
    if (result != 0) {
        if (cluster_chain) kfree(cluster_chain);
        kfree(*buffer);
        *buffer = NULL;
        return -1;
    }

    u32 bytes_read = 0;

    for (u32 i = 0; i < length; i++) {
        u32 sector = cluster_to_sector(fat12, cluster_chain[i]);
        
        result = device->read_sector(device, sector, fat12->metadata.sectors_per_cluster, (void *)((*buffer) + bytes_read));
        if (result != 0) {
            kfree(cluster);
            return -1;
        }

        bytes_read += device->sector_size * fat12->metadata.sectors_per_cluster;
    }

    kfree(cluster_chain);
    return 0;
}

int fat12_write_entry(VolumeEntry *volume, char *name, const u8 *buffer, u64 size) {
    char fName[8];
    char ext[3];

    get_fat12_name(name, fName, ext);

    FAT12Volume *fat12 = volume->volume_data;

    BlockDevice *device = get_block_device(fat12->block_device);

    int result = 0; // TODO return error if folder
    entry_get_t entry_info = get_entry(fat12, fName, ext);

    if (!entry_info.valid) {
        return -2; // Entry not found
    }

    if (entry_info.cluster == ROOT_DIR_CLUSTER) {
        u32 root_dir_sectors = fat12->metadata.reserved_sectors + fat12->metadata.num_fats * fat12->metadata.sectors_per_fat;
        u32 root_dir_size = fat12->metadata.root_entry_count * 32 / device->sector_size;

        u8 *root_dir = kalloc(device->sector_size * root_dir_size * sizeof(u8));
        if (!root_dir) {
            return -1;
        }

        result = device->read_sector(device, root_dir_sectors, root_dir_size, root_dir);
        if (result != 0) {
            kfree(root_dir);
            return -1;
        }

        fat12_directory_t *entry = &((fat12_directory_t *)root_dir)[entry_info.index];

        u32 data_cluster = entry->entry.first_cluster_low;
        data_cluster |= entry->entry.first_cluster_high << 16;

        u32 length;
        u16 *cluster_chain = NULL;

        result = get_cluster_chain(fat12, &cluster_chain, &length, data_cluster);
        if (result != 0) {
            if (cluster_chain) kfree(cluster_chain);
            kfree(root_dir);
            return -1;
        }

        u32 old_size = entry->entry.file_size;
        
        kfree(root_dir);
        root_dir = NULL;

        u32 old_cluster_size = old_size / (device->sector_size * fat12->metadata.sectors_per_cluster) + 1;
        u32 cluster_size = size / (device->sector_size * fat12->metadata.sectors_per_cluster) + 1;

        // TODO add a shrinking function so that files don't take unecessary amount of space in storage
        if (cluster_size > old_cluster_size) {
            result = extend_cluster_chain(fat12, &cluster_chain, &length, cluster_size - old_cluster_size);
            if (result != 0) {
                kfree(cluster_chain);
                return -1;
            }
        }

        u32 bytes_read = 0;
        for (u32 i = 0; i < cluster_size; i++) {
            u32 sector = cluster_to_sector(fat12, cluster_chain[i]);

            result = device->write_sector(device, sector, fat12->metadata.sectors_per_cluster, (void *)(buffer + bytes_read));
            if (result != 0) {
                kfree(cluster_chain);
                return -1;
            }

            bytes_read += device->sector_size * fat12->metadata.sectors_per_cluster;
        }

        kfree(cluster_chain);
        return 0;
    }

    u32 sector = cluster_to_sector(fat12, entry_info.cluster);
    u8 *cluster = kalloc(device->sector_size * fat12->metadata.sectors_per_cluster);
    if (!cluster) return -1;

    result = device->read_sector(device, sector, fat12->metadata.sectors_per_cluster, cluster);
    if (result != 0) {
        kfree(cluster);
        return -1;
    }

    fat12_directory_t *entry = &((fat12_directory_t *)cluster)[entry_info.index];

    u32 data_cluster = entry->entry.first_cluster_low;
    data_cluster |= entry->entry.first_cluster_high << 16;

    u32 length;
    u16 *cluster_chain = NULL;

    result = get_cluster_chain(fat12, &cluster_chain, &length, data_cluster);
    if (result != 0) {
        if (cluster_chain) kfree(cluster_chain);    
        kfree(cluster);
        return -1;
    }

    u32 old_size = entry->entry.file_size;

    kfree(cluster);
    cluster = NULL;

    u32 old_cluster_size = old_size / (device->sector_size * fat12->metadata.sectors_per_cluster) + 1;
    u32 cluster_size = size / (device->sector_size * fat12->metadata.sectors_per_cluster) + 1;

    if (cluster_size > old_cluster_size) {
        result = extend_cluster_chain(fat12, &cluster_chain, &length, cluster_size - old_cluster_size);
        if (result != 0) {
            kfree(cluster_chain);    
            return -1;
        }
    }

    u32 bytes_read = 0;
    for (u32 i = 0; i < cluster_size; i++) {
        u32 sector = cluster_to_sector(fat12, cluster_chain[i]);

        result = device->write_sector(device, sector, fat12->metadata.sectors_per_cluster, (void *)(buffer + bytes_read));
        if (result != 0) {
            kfree(cluster_chain);    
            return -1;
        }

        bytes_read += device->sector_size * fat12->metadata.sectors_per_cluster;
    }

    kfree(cluster_chain);
    return 0;
}

// TODO
char **split_path(char *path) {
    // splits path into "/" (optional) + the name
    size_t length = 0;
    size_t capacity = 8;
    char **ret_val = kalloc(capacity * sizeof(char *));

    size_t i = 0;
    while (path[i] != 0x00 && i < MAX_PATH) {
        size_t start = i;
        size_t end;
        i++;

        while (1) {
            if (path[i] == '/') break;
            if (path[i] == '\0') break;
            if (i >= MAX_PATH) break;
            end = i;
            i++;
        }

        size_t size = end - start + 2;

        if (length >= capacity) {
            capacity *= 2;
            ret_val = krealloc(ret_val, capacity * sizeof(char *));
        }

        ret_val[length] = kalloc(size * sizeof(char));
        memcpy(ret_val[length], &path[start], size-1);
        ret_val[length][size-1] = '\0';
        length++;
    }

    return ret_val;
}

int fat12_traverse_path(VolumeEntry *volume, char *path) {
    char **test = split_path(path);
}