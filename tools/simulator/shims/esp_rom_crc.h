#pragma once
#include <cstdint>
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t* data, uint32_t n);
