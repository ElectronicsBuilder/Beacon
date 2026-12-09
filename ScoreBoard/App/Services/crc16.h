/*
 * crc16.h - CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF), for stored records.
 */
#ifndef APP_CRC16_H
#define APP_CRC16_H

#include <stdint.h>
#include <stddef.h>

uint16_t Crc16(const void *data, size_t len);
/* in pieces: crc = 0xFFFF, then crc = Crc16Update(crc, piece, n) for each piece */
uint16_t Crc16Update(uint16_t crc, const void *data, size_t len);

#endif
