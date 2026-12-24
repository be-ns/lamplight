#pragma once
#define CONFIG_IDF_TARGET "esp32s3"
#ifndef LAMPSIM_SCALAR  // the vector routines are Xtensa assembly
#define CONFIG_IDF_TARGET_ESP32S3 1
#endif
#define CONFIG_FREERTOS_HZ 1000
#define CONFIG_ESP_TASK_WDT_TIMEOUT_S 5
