/*
 * pic_store.h - pictures in the EEPROM, for the Show (slideshow) mode.
 *
 * Pictures are 128 pixels wide and 64 (full screen) or 32 (half screen)
 * high, with up to 256 colours: a palette of RGB bytes and one palette
 * index per pixel. The PC app converts and uploads them.
 *
 * Storage: slots of PIC_SLOT_SIZE bytes from PIC_BASE (0x2000) to the end of
 * the EEPROM: 11 slots on a 64 KB EEPROM. A half-screen picture uses one
 * slot, a full-screen picture two slots next to each other. Picture ids are
 * 1..n (the first slot of the picture). Each slot starts with a header; the
 * palette and pixels follow. A CRC over palette + pixels is checked when the
 * upload ends and before drawing.
 *
 * Upload (console, any port):
 *   pic new <w> <h> <colours> "name"   -> id=N (free slots chosen)
 *   pic data <offset> <hex>            palette (colours x 3) then pixels, 64 bytes a line
 *   pic end <crc16 hex>                check and keep it
 */
#ifndef APP_PIC_STORE_H
#define APP_PIC_STORE_H

#include <stdint.h>
#include <stddef.h>

#define PIC_BASE        0x2000u
#define PIC_HEADER      32u
#define PIC_SLOT_SIZE   (PIC_HEADER + 256u * 3u + 128u * 32u)   /* 4896: one half-screen picture */
#define PIC_MAX         16
#define PIC_NAME_MAX    19

typedef struct {
  uint8_t  id;                  /* 1..; 0 = free entry */
  uint8_t  w, h;                /* 128 x 32 or 128 x 64 */
  uint16_t colours;             /* palette entries, 1..256 */
  uint16_t crc;
  char     name[PIC_NAME_MAX + 1];
} PicInfo;

void Pic_Init(void);                       /* at boot: read the slot headers */
int  Pic_Slots(void);                      /* slots on this EEPROM (0 = too small) */
int  Pic_FreeSlots(void);
int  Pic_Count(void);
const PicInfo *Pic_Get(int id);            /* NULL = no such picture */
const PicInfo *Pic_At(int index);          /* 0..Pic_Count()-1, in id order */

/* upload; each returns 0 or a negative error */
int  Pic_New(uint8_t w, uint8_t h, uint16_t colours, const char *name);   /* > 0 = new id */
int  Pic_Data(uint32_t offset, const uint8_t *data, size_t len);
int  Pic_End(uint16_t crc);                /* 0 = stored, -2 = CRC mismatch */
int  Pic_Delete(int id);

/* draw picture id into image rows y0 .. y0+h-1 (centred / cropped vertically).
 * Returns 0, or -1 if it is missing or damaged. */
int  Pic_Draw(int id, int32_t y0, int32_t h);

#endif
