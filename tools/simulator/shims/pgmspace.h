#pragma once
#include <cstdint>
#include <cstring>
#define pgm_read_byte(p) (*reinterpret_cast<const uint8_t*>(p))
#define pgm_read_word(p) (*reinterpret_cast<const uint16_t*>(p))
#define pgm_read_dword(p) (*reinterpret_cast<const uint32_t*>(p))
#define pgm_read_ptr(p) (*reinterpret_cast<const void* const*>(p))
#define memcpy_P memcpy
#define strlen_P strlen
#define strcpy_P strcpy
#define strcmp_P strcmp
#define snprintf_P snprintf
