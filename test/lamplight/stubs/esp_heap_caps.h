#pragma once

#include <cstdlib>

constexpr int MALLOC_CAP_SPIRAM = 1;
constexpr int MALLOC_CAP_8BIT = 2;
inline void* heap_caps_malloc(const size_t size, int) { return malloc(size); }
inline void* heap_caps_realloc(void* block, const size_t size, int) { return realloc(block, size); }
inline void heap_caps_free(void* block) { free(block); }
