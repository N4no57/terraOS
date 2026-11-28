#ifndef FDC_H
#define FDC_H

int fdc_init();
int fdc_reset();

void fdc_drive_motor(u8 drive);
void fdc_drive_select(u8 drive);

void fdc_read_sector(u32 lba, u8 *buffer);
void fdc_write_sector(u32 lba, u8 *buffer);

#endif