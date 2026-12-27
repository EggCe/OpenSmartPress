/*
 * pruefsumme.h - CRC-32 (settings in flash) and CRC-8 (USB binary frames)
 */
#pragma once

#include <stddef.h>
#include <stdint.h>   // no Arduino dependency: also compiles in tests/host

uint32_t crc32(const uint8_t *data, size_t length);
// piecewise: c = CRC32_START; c = crc32Update(c, ...); ...; result = c ^ CRC32_START
constexpr uint32_t CRC32_START = 0xFFFFFFFFUL;
uint32_t crc32Update(uint32_t c, const uint8_t *data, size_t length);

// CRC-8, polynomial 0x07, initial value 0x00, not reflected (CRC-8/SMBUS).
// Call crc8Init() once in setup() before using crc8().
void    crc8Init();
uint8_t crc8(const uint8_t *data, size_t length);
