/*
 * pic_store.c - pictures in the EEPROM. See pic_store.h.
 */
#include "pic_store.h"
#include "eeprom_24lc.h"
#include "crc16.h"
#include "matrix.h"
#include "log.h"
#include <string.h>

#define PIC_MAGIC0 'B'
#define PIC_MAGIC1 'P'

/* slot header as stored (32 bytes) */
typedef struct __attribute__((packed)) {
  uint8_t  magic[2];            /* "BP" = picture starts here */
  uint8_t  version;             /* 1 */
  uint8_t  w, h;
  uint8_t  slots;               /* 1 or 2 */
  uint16_t colours;
  uint16_t crc;                 /* CRC-16 of palette + pixels */
  char     name[PIC_NAME_MAX + 1];
  uint8_t  spare[2];
} PicHeader;

_Static_assert(sizeof(PicHeader) == PIC_HEADER, "picture header must be 32 bytes");

static PicInfo pics[PIC_MAX];
static int slot_count;
static uint8_t slot_used[PIC_MAX];       /* 1 = part of a stored picture */

/* upload in progress */
static int up_id;                        /* 0 = none */
static PicHeader up_hdr;
static uint32_t up_size;                 /* palette + pixel bytes expected */

static uint16_t P_SlotAddr(int slot) { return (uint16_t)(PIC_BASE + (uint32_t)slot * PIC_SLOT_SIZE); }
static uint32_t P_DataSize(uint8_t w, uint8_t h, uint16_t colours) { return colours * 3u + (uint32_t)w * h; }

void Pic_Init(void)
{
  uint32_t size = Eeprom24_Size(EE24_ADDR_0);
  slot_count = (size > PIC_BASE) ? (int)((size - PIC_BASE) / PIC_SLOT_SIZE) : 0;
  if (slot_count > PIC_MAX) slot_count = PIC_MAX;
  memset(pics, 0, sizeof pics);
  memset(slot_used, 0, sizeof slot_used);
  for (int s = 0; s < slot_count; s++)
  {
    PicHeader h;
    if (Eeprom24_Read(EE24_ADDR_0, P_SlotAddr(s), &h, sizeof h) != 0) continue;
    if (h.magic[0] != PIC_MAGIC0 || h.magic[1] != PIC_MAGIC1 || h.version != 1u) continue;
    if (h.w != 128u || (h.h != 32u && h.h != 64u) || h.colours == 0u || h.colours > 256u) continue;
    if (h.slots != (h.h == 64u ? 2u : 1u) || s + h.slots > slot_count) continue;
    PicInfo *p = &pics[s];
    p->id = (uint8_t)(s + 1);
    p->w = h.w;
    p->h = h.h;
    p->colours = h.colours;
    p->crc = h.crc;
    memcpy(p->name, h.name, PIC_NAME_MAX);
    p->name[PIC_NAME_MAX] = '\0';
    for (int k = 0; k < h.slots; k++) slot_used[s + k] = 1;
    s += h.slots - 1;
  }
  if (slot_count > 0) LOG_I("Pictures: %d stored, %d of %d slots free", Pic_Count(), Pic_FreeSlots(), slot_count);
}

int Pic_Slots(void) { return slot_count; }

int Pic_FreeSlots(void)
{
  int n = 0;
  for (int s = 0; s < slot_count; s++) n += !slot_used[s];
  return n;
}

int Pic_Count(void)
{
  int n = 0;
  for (int s = 0; s < slot_count; s++) n += pics[s].id != 0u;
  return n;
}

const PicInfo *Pic_Get(int id)
{
  return (id >= 1 && id <= slot_count && pics[id - 1].id != 0u) ? &pics[id - 1] : NULL;
}

const PicInfo *Pic_At(int index)
{
  for (int s = 0; s < slot_count; s++)
  {
    if (pics[s].id != 0u && index-- == 0) return &pics[s];
  }
  return NULL;
}

int Pic_New(uint8_t w, uint8_t h, uint16_t colours, const char *name)
{
  if (w != 128u || (h != 32u && h != 64u) || colours == 0u || colours > 256u) return -1;
  int need = (h == 64u) ? 2 : 1;
  int slot = -1;
  for (int s = 0; s + need <= slot_count && slot < 0; s++)
  {
    if (!slot_used[s] && (need == 1 || !slot_used[s + 1])) slot = s;
  }
  if (slot < 0) return -3;                                  /* full */
  memset(&up_hdr, 0, sizeof up_hdr);
  up_hdr.version = 1;
  up_hdr.w = w;
  up_hdr.h = h;
  up_hdr.slots = (uint8_t)need;
  up_hdr.colours = colours;
  strncpy(up_hdr.name, name ? name : "", PIC_NAME_MAX);
  /* mark the slot as not a picture until the upload ends */
  static const uint8_t blank[2] = { 0, 0 };
  if (Eeprom24_Write(EE24_ADDR_0, P_SlotAddr(slot), blank, sizeof blank) != 0) return -4;
  up_id = slot + 1;
  up_size = P_DataSize(w, h, colours);
  return up_id;
}

int Pic_Data(uint32_t offset, const uint8_t *data, size_t len)
{
  if (up_id == 0) return -1;
  if (offset + len > up_size) return -2;
  uint32_t addr = P_SlotAddr(up_id - 1) + PIC_HEADER + offset;
  return Eeprom24_Write(EE24_ADDR_0, (uint16_t)addr, data, (uint16_t)len) == 0 ? 0 : -4;
}

/* CRC of the stored palette + pixels of a slot */
static int P_Crc(int slot, uint32_t size, uint16_t *crc)
{
  static uint8_t buf[256];
  uint32_t addr = P_SlotAddr(slot) + PIC_HEADER;
  uint16_t c = 0xFFFFu;
  for (uint32_t done = 0; done < size;)
  {
    uint32_t n = size - done > sizeof buf ? sizeof buf : size - done;
    if (Eeprom24_Read(EE24_ADDR_0, (uint16_t)(addr + done), buf, (uint16_t)n) != 0) return -1;
    c = Crc16Update(c, buf, n);
    done += n;
  }
  *crc = c;
  return 0;
}

int Pic_End(uint16_t crc)
{
  if (up_id == 0) return -1;
  int slot = up_id - 1;
  uint16_t got;
  if (P_Crc(slot, up_size, &got) != 0) return -4;
  if (got != crc)
  {
    LOG_W("Picture upload: CRC %04X, expected %04X", got, crc);
    return -2;
  }
  up_hdr.magic[0] = PIC_MAGIC0;
  up_hdr.magic[1] = PIC_MAGIC1;
  up_hdr.crc = crc;
  if (Eeprom24_Write(EE24_ADDR_0, P_SlotAddr(slot), &up_hdr, sizeof up_hdr) != 0) return -4;
  up_id = 0;
  Pic_Init();
  LOG_I("Picture %d stored: %s (128x%u, %u colours)", slot + 1, up_hdr.name, up_hdr.h, up_hdr.colours);
  return 0;
}

int Pic_Delete(int id)
{
  if (Pic_Get(id) == NULL) return -1;
  static const uint8_t blank[2] = { 0, 0 };
  if (Eeprom24_Write(EE24_ADDR_0, P_SlotAddr(id - 1), blank, sizeof blank) != 0) return -4;
  Pic_Init();
  return 0;
}

int Pic_Draw(int id, int32_t y0, int32_t h)
{
  const PicInfo *p = Pic_Get(id);
  if (p == NULL) return -1;
  static uint8_t pal[256 * 3];
  static uint8_t row[128];
  uint32_t base = P_SlotAddr(id - 1) + PIC_HEADER;
  if (Eeprom24_Read(EE24_ADDR_0, (uint16_t)base, pal, (uint16_t)(p->colours * 3u)) != 0) return -1;
  uint32_t pixels = base + p->colours * 3u;
  /* picture rows to window rows: crop the middle (64 into 32) or centre (32 in 64) */
  int32_t src0 = (p->h > h) ? (p->h - h) / 2 : 0;
  int32_t dst0 = (p->h < h) ? (h - p->h) / 2 : 0;
  int32_t rows = (p->h < h) ? p->h : h;
  for (int32_t y = y0; y < y0 + h; y++) memset(image[y], 0, sizeof image[y]);
  for (int32_t r = 0; r < rows; r++)
  {
    if (Eeprom24_Read(EE24_ADDR_0, (uint16_t)(pixels + (uint32_t)(src0 + r) * p->w), row, p->w) != 0) return -1;
    struct color *out = image[y0 + dst0 + r];
    for (uint32_t x = 0; x < p->w && x < WIDTH; x++)
    {
      uint32_t i = row[x];
      if (i >= p->colours) i = 0;
      out[x].R = pal[i * 3u];
      out[x].G = pal[i * 3u + 1u];
      out[x].B = pal[i * 3u + 2u];
    }
  }
  matrix_dirty = 1;
  return 0;
}
