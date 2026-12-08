#pragma once
#include <stddef.h>
#include <stdint.h>

// The ROM routine is the reflected CRC-32 (polynomial 0xEDB88320) with the
// register inverted on the way in and out, so a call with 0 gives the
// IEEE checksum zlib and Go's crc32.ChecksumIEEE give, and passing a result
// back in continues it. spool_test checks this copy against the standard
// check value and against the Go decoder, through the two golden records.
inline uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* buf, uint32_t len) {
  crc = ~crc;
  for (uint32_t i = 0; i < len; i++) {
    crc ^= buf[i];
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
