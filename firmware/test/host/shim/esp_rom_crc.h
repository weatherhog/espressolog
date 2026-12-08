#pragma once
#include <stddef.h>
#include <stdint.h>

// The ROM routine is the reflected CRC-32 (polynomial 0xEDB88320) with the
// register inverted on the way in and out, so a call with 0 gives the
// IEEE checksum zlib and Go's crc32.ChecksumIEEE give, and passing a result
// back in continues it. The evidence that the ROM does this: the two
// shot-fw040 fixtures in server/internal/record/testdata were written on
// the board by two chained calls, and the server verifies them with
// ChecksumIEEE over the whole record. spool_test checks this copy against
// the standard check value.
inline uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* buf, uint32_t len) {
  crc = ~crc;
  for (uint32_t i = 0; i < len; i++) {
    crc ^= buf[i];
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
