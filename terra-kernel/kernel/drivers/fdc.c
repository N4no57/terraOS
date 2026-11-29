#include "../headers/utils.h"
#include "../headers/fdc.h"

#define FLOPPY_144_SECTORS_PER_TRACK 18 // TODO do NOT trust this long term; placeholder until we can read it from the drive...

typedef enum {
    STATUS_REGISTER_A                = 0x3F0, // read-only
    STATUS_REGISTER_B                = 0x3F1, // read-only
    DIGITAL_OUTPUT_REGISTER          = 0x3F2,
    TAPE_DRIVE_REGISTER              = 0x3F3,
    MAIN_STATUS_REGISTER             = 0x3F4, // read-only
    DATARATE_SELECT_REGISTER         = 0x3F4, // write-only
    DATA_FIFO                        = 0x3F5,
    DIGITAL_INPUT_REGISTER           = 0x3F7, // read-onlyz
    CONFIGURATION_CONTROL_REGISTER   = 0x3F7  // write-only
} FloppyRegisters;

typedef enum {
	DOR_MASK_DRIVE0			=	0,	//00000000	= here for completeness sake
	DOR_MASK_DRIVE1			=	1,	//00000001
	DOR_MASK_DRIVE2			=	2,	//00000010
	DOR_MASK_DRIVE3			=	3,	//00000011
	DOR_MASK_RESET			=	4,	//00000100
	DOR_MASK_DMA			=	8,	//00001000      - is for both DMA and IRQs
	DOR_MASK_DRIVE0_MOTOR		=	16,	//00010000
	DOR_MASK_DRIVE1_MOTOR		=	32,	//00100000
	DOR_MASK_DRIVE2_MOTOR		=	64,	//01000000
	DOR_MASK_DRIVE3_MOTOR		=	128	//10000000
} DOR_MASK;

typedef enum {
	MSR_MASK_DRIVE1_POS_MODE	=	1,	//00000001
	MSR_MASK_DRIVE2_POS_MODE	=	2,	//00000010
	MSR_MASK_DRIVE3_POS_MODE	=	4,	//00000100
	MSR_MASK_DRIVE4_POS_MODE	=	8,	//00001000
	MSR_MASK_BUSY			    =	16,	//00010000
	MSR_MASK_DMA			    =	32,	//00100000
	MSR_MASK_DATAIO			    =	64, //01000000
	MSR_MASK_DATAREG		    =	128	//10000000
} MSR_MASK;

typedef enum {
   READ_TRACK =                 2,	    // generates IRQ6
   SPECIFY =                    3,      // * set drive parameters
   SENSE_DRIVE_STATUS =         4,
   WRITE_DATA =                 5,      // * write to the disk
   READ_DATA =                  6,      // * read from the disk
   RECALIBRATE =                7,      // * seek to cylinder 0
   SENSE_INTERRUPT =            8,      // * ack IRQ6, get status of last command
   WRITE_DELETED_DATA =         9,
   READ_ID =                    10,	    // generates IRQ6
   READ_DELETED_DATA =          12,
   FORMAT_TRACK =               13,     // *
   DUMPREG =                    14,
   SEEK =                       15,     // * seek both heads to cylinder X
   VERSION =                    16,	    // * used during initialization, once
   SCAN_EQUAL =                 17,
   PERPENDICULAR_MODE =         18,	    // * used during initialization, once, maybe
   CONFIGURE =                  19,     // * set controller parameters
   UNLOCK =                     20,
   VERIFY =                     22,
   SCAN_LOW_OR_EQUAL =          25,
   SCAN_HIGH_OR_EQUAL =         29,
   LOCK =                       0x94    // * protect controller params from a reset
} FloppyCommands;

void lba_2_chs(u32 lba, u16 *cyl, u16 *head, u16 *sector) {
    *cyl    = lba / (2 * FLOPPY_144_SECTORS_PER_TRACK);
    *head   = ((lba % (2 * FLOPPY_144_SECTORS_PER_TRACK)) / FLOPPY_144_SECTORS_PER_TRACK);
    *sector = ((lba % (2 * FLOPPY_144_SECTORS_PER_TRACK)) % FLOPPY_144_SECTORS_PER_TRACK + 1);
}

u8 fdc_check_status() {
    return inb(MAIN_STATUS_REGISTER);
}

// TODO implement ISA DMA for fdc

void fdc_send_command(FloppyCommands command) {
    for (int i = 0; i < 500; i++) {
        if (fdc_check_status() & MSR_MASK_DATAREG) { // check if the controller is ready to accept a command
            outb(DATA_FIFO, command);
            return;
        }
    }
}

void fdc_send_data(u8 byte) {
    for (int i = 0; i < 500; i++) {
        if (fdc_check_status() & MSR_MASK_DATAREG) { // check if the controller is ready to accept data
            outb(DATA_FIFO, byte);
            return;
        }
    }
}

i16 fdc_read_data() {
    for (int i = 0; i < 500; i++) {
        if (fdc_check_status() & MSR_MASK_DATAREG) {
            return inb(DATA_FIFO);
        }
    }
    return -1; // return smth if no data
}

int fdc_configure() {
    fdc_send_command(UNLOCK); // unlock

    if ((fdc_read_data() & 0x10)) {
        return 1;
    }
    
    // drive polling mode on, FIFO on, threshold = 8, implied seek on, precompensation 0.
    u8 configure_byte = (1 << 6) | 8;

    fdc_send_command(CONFIGURE);
    fdc_send_data(0);
    fdc_send_data(configure_byte);
    fdc_send_data(0);

    // lock because I don't want these settings to change unless explicitly using this function
    fdc_send_command(LOCK);

    if (!(fdc_read_data() & 0x10)) {
        return 1;
    }

    return 0;
}

void fdc_drive_motor_toggle() {
    u8 dor = inb(DIGITAL_OUTPUT_REGISTER);

    u8 drive = dor & 0x3;
    u8 motor_status = (dor & (1 << (4 + drive))) >> (3 + drive);

    dor |= (!motor_status & 0x1) << (4 + drive);

    outb(DIGITAL_OUTPUT_REGISTER, dor);
}

void fdc_drive_select(u8 drive) {
    outb(CONFIGURATION_CONTROL_REGISTER, 0x00); // 500Kbps for 1.44M floppy

    u8 steprate = 0xD2;
    u8 headload = 0x1F;

    fdc_send_command(SPECIFY);
    fdc_send_data(steprate);
    fdc_send_data(headload);

    outb(DIGITAL_OUTPUT_REGISTER, drive & 0x02);
}

int fdc_init() {
    fdc_send_command(VERSION);

    if (fdc_read_data() != 0x90) {
        // Handle error: FDC not present or not responding correctly
        return -1;
    }

    if (fdc_configure() != 0) {
        return -1;
    }

    if (fdc_reset() != 0) {
        return -1;
    }

    for (int i = 0; i < 4; i++) {
        fdc_send_command(RECALIBRATE);
        fdc_send_data(i);

        fdc_send_command(SENSE_INTERRUPT);

        u8 status;
        do {
            status = inb(MAIN_STATUS_REGISTER);
        } while (!(status & 0x80));

        u8 st0 = fdc_read_data();
        fdc_read_data();

        if (!(st0 & 0x20)) return -1;
    }

    return 0;
}

int fdc_reset() {
    // Enter, then exit reset mode.
    outb(DIGITAL_OUTPUT_REGISTER, 0x00);
    outb(DIGITAL_OUTPUT_REGISTER, 0x0C);

    // sense interrupt -- 4 of them typically required after a reset
    for (int i = 0; i < 4; i++) {
        fdc_send_command(SENSE_INTERRUPT);

        u8 status;
        do {
            status = inb(MAIN_STATUS_REGISTER);
        } while (!(status & 0x80));

        u8 st0 = fdc_read_data();
        fdc_read_data();

        if ((st0 & 0xF0) != 0xC0) return -1;
    }

    fdc_drive_select(0);

    return 0;
}

int fdc_seek(u16 cyl, u16 head) {
    fdc_send_command(SEEK);

    u8 dor = inb(DIGITAL_OUTPUT_REGISTER);
    u8 drive = dor * 0x3;

    fdc_send_data((head << 2) | drive);
    fdc_send_data(cyl);

    fdc_send_command(SENSE_INTERRUPT);

    u8 status;
    do {
        status = inb(MAIN_STATUS_REGISTER);
    } while (!(status & 0x80));

    u8 st0 = fdc_read_data();
    fdc_read_data();

    if ((st0 & 0xF0) != 0x20) return -1;

    return 0;
}

// note: try and implement some multihead read bs or sum idk
int fdc_read_sector(BlockDevice *device, u32 lba, u32 count, void *buffer) {
    if (count == 0) return 1;
    if (lba >= device->sector_count) return 2;
    if (count > device->sector_count - lba) return 3;

    FDCDriverData *data = device->driver_data;

    fdc_drive_select(data->drive_num);
    fdc_drive_motor_toggle();

    u16 lba_end = lba + count - 1;

    u16 cyl, head, sector;
    u16 cyl_end, head_end, sector_end;
    lba_2_chs(lba, &cyl, &head, &sector);
    lba_2_chs(lba_end, &cyl_end, &head_end, &sector_end);

    int next_i = 0;

    for (u16 c = cyl; c <= cyl_end; c++) {
        u16 head_s = c == cyl ? head : 0;
        u16 head_e = c == cyl_end ? head_end : 1;

        for (u16 h = head_s; h <= head_e; h++) {
            fdc_send_command((0 << 7) | (1 << 6) | READ_DATA);

            u16 sector_s = (c == cyl && h == head) ? sector : 1;
            u16 sector_e = (c == cyl_end && h == head_end) ? sector_end : 18;

            fdc_send_data((h << 2) | data->drive_num);
            fdc_send_data(c);
            fdc_send_data(h);
            fdc_send_data(sector_s);
            fdc_send_data(2); // all floppies use 512 bytes per sector
            fdc_send_data(sector_e); // what sector to stop reading
            fdc_send_data(0x1B); // GAP1 default size
            fdc_send_data(0xff); // all floppies use 512 bytes per sector

            u32 bytes = 512 * (sector_e - sector_s + 1);

            for (int i = next_i; i < next_i + bytes; i++) {
                while ((inb(MAIN_STATUS_REGISTER) & 0xE0) != 0xE0) {}

                ((u8 *)buffer)[i] = fdc_read_data();
            }

            next_i += bytes;

            fdc_read_data(); // st0
            fdc_read_data(); // st1
            fdc_read_data(); // st2
            fdc_read_data(); // cylinder number
            fdc_read_data(); // ending head number
            fdc_read_data(); // ending sector
            fdc_read_data(); // sector size which will always be 2
        }
    }

    fdc_drive_motor_toggle();

    return 0;
}

int fdc_write_sector(BlockDevice *device, u32 lba, u32 count, void *buffer) {
    if (count == 0) return 1;
    if (lba >= device->sector_count) return 2;
    if (count > device->sector_count - lba) return 3;

    FDCDriverData *data = device->driver_data;

    fdc_drive_select(data->drive_num);
    fdc_drive_motor_toggle();

    u16 lba_end = lba + count - 1;

    u16 cyl, head, sector;
    u16 cyl_end, head_end, sector_end;
    lba_2_chs(lba, &cyl, &head, &sector);
    lba_2_chs(lba_end, &cyl_end, &head_end, &sector_end);

    int next_i = 0;

    for (u16 c = cyl; c <= cyl_end; c++) {
        u16 head_s = c == cyl ? head : 0;
        u16 head_e = c == cyl_end ? head_end : 1;

        for (u16 h = head_s; h <= head_e; h++) {
            fdc_send_command((0 << 7) | (1 << 6) | WRITE_DATA);

            u16 sector_s = (c == cyl && h == head) ? sector : 1;
            u16 sector_e = (c == cyl_end && h == head_end) ? sector_end : 18;

            fdc_send_data((h << 2) | data->drive_num);
            fdc_send_data(c);
            fdc_send_data(h);
            fdc_send_data(sector_s);
            fdc_send_data(2); // all floppies use 512 bytes per sector
            fdc_send_data(sector_e); // what sector to stop reading
            fdc_send_data(0x1B); // GAP1 default size
            fdc_send_data(0xff); // all floppies use 512 bytes per sector

            u32 bytes = 512 * (sector_e - sector_s + 1);

            for (int i = next_i; i < next_i + bytes; i++) {
                while ((inb(MAIN_STATUS_REGISTER) & 0xE0) != 0xA0) {}

                fdc_send_data(((u8 *)buffer)[i]);
            }

            next_i += bytes;

            fdc_read_data(); // st0
            fdc_read_data(); // st1
            fdc_read_data(); // st2
            fdc_read_data(); // cylinder number
            fdc_read_data(); // ending head number
            fdc_read_data(); // ending sector
            fdc_read_data(); // sector size which will always be 2
        }
    }

    fdc_drive_motor_toggle();

    return 0;
}