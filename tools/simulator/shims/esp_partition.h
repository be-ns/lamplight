#pragma once
#include <cstddef>
#include <cstdint>

#include "esp_err.h"
#include "spi_flash_mmap.h"
typedef enum {
  ESP_PARTITION_TYPE_APP = 0,
  ESP_PARTITION_TYPE_DATA = 1,
  ESP_PARTITION_TYPE_ANY = 0xff
} esp_partition_type_t;
typedef enum {
  ESP_PARTITION_SUBTYPE_APP_OTA_0 = 0x10,
  ESP_PARTITION_SUBTYPE_APP_OTA_1 = 0x11,
  ESP_PARTITION_SUBTYPE_DATA_OTA = 0x00,
  ESP_PARTITION_SUBTYPE_DATA_NVS = 0x02,
  ESP_PARTITION_SUBTYPE_DATA_COREDUMP = 0x03,
  ESP_PARTITION_SUBTYPE_DATA_SPIFFS = 0x82,
  ESP_PARTITION_SUBTYPE_ANY = 0xff
} esp_partition_subtype_t;
typedef enum { ESP_PARTITION_MMAP_DATA, ESP_PARTITION_MMAP_INST } esp_partition_mmap_memory_t;
typedef uint32_t esp_partition_mmap_handle_t;
typedef struct {
  esp_partition_type_t type;
  esp_partition_subtype_t subtype;
  uint32_t address, size, erase_size;
  char label[17];
  bool encrypted;
} esp_partition_t;
const esp_partition_t* esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char* label);
esp_err_t esp_partition_read(const esp_partition_t*, size_t offset, void* out, size_t n);
esp_err_t esp_partition_write(const esp_partition_t*, size_t offset, const void* in, size_t n);
esp_err_t esp_partition_erase_range(const esp_partition_t*, size_t offset, size_t n);
esp_err_t esp_partition_mmap(const esp_partition_t*, size_t offset, size_t n, esp_partition_mmap_memory_t,
                             const void** out, esp_partition_mmap_handle_t* handle);
void esp_partition_munmap(esp_partition_mmap_handle_t);
