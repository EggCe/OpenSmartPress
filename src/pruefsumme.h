/*
 * pruefsumme.h - CRC-32 (Einstellungen im Flash) und CRC-8 (USB-Binärrahmen)
 */
#pragma once

#include <stddef.h>
#include <stdint.h>   // ohne Arduino-Abhängigkeit: auch in tests/host übersetzbar

uint32_t crc32(const uint8_t *data, size_t length);
// stückweise: c = CRC32_START; c = crc32Update(c, ...); ...; Ergebnis = c ^ CRC32_START
constexpr uint32_t CRC32_START = 0xFFFFFFFFUL;
uint32_t crc32Update(uint32_t c, const uint8_t *data, size_t length);

// CRC-8, Polynom 0x07, Startwert 0x00, nicht reflektiert (CRC-8/SMBUS).
// crc8Init() einmal in setup() aufrufen, bevor crc8() benutzt wird.
void    crc8Init();
uint8_t crc8(const uint8_t *data, size_t length);
