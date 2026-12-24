#pragma once
#include <esp_err.h>

#include <cstddef>
// A chip whose serial number was never burned in.
struct esp_efuse_desc_t {};
inline const esp_efuse_desc_t* ESP_EFUSE_USER_DATA[] = {nullptr};
inline esp_err_t esp_efuse_read_field_blob(const esp_efuse_desc_t**, void*, size_t) { return ESP_FAIL; }
