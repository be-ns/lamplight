#pragma once
#include <cstdint>

#include "esp_attr.h"
int esp_rom_printf(const char* format, ...) __attribute__((format(printf, 1, 2)));
void esp_rom_delay_us(uint32_t us);
