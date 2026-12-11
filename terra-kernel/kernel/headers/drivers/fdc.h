#ifndef FDC_H
#define FDC_H

#include <stdbool.h>

#include "filesystem/block_device.h"

typedef struct FDCDriverData {
    u8 drive_num;
} FDCDriverData;

void fdc_irq_handler();

int fdc_init();
int fdc_reset();

void fdc_drive_motor_toggle();
void fdc_drive_select(u8 drive);

int fdc_read_sector(BlockDevice *device, u32 lba, u32 count, void *buffer);
int fdc_write_sector(BlockDevice *device, u32 lba, u32 count, void *buffer);

#endif