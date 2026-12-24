#pragma once
#include <cstdint>
// The panic hook only walks a stack the chip gave it; there is none here.
inline bool esp_stack_ptr_is_sane(uint32_t) { return false; }
inline bool esp_ptr_in_dram(const void*) { return false; }
