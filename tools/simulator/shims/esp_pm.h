#pragma once
#include "esp_err.h"
typedef struct sim_pm_lock* esp_pm_lock_handle_t;
typedef enum { ESP_PM_CPU_FREQ_MAX, ESP_PM_APB_FREQ_MAX, ESP_PM_NO_LIGHT_SLEEP } esp_pm_lock_type_t;
inline esp_err_t esp_pm_lock_create(esp_pm_lock_type_t, int, const char*, esp_pm_lock_handle_t*) {
  return ESP_ERR_NOT_SUPPORTED;
}
inline esp_err_t esp_pm_lock_acquire(esp_pm_lock_handle_t) { return ESP_ERR_NOT_SUPPORTED; }
inline esp_err_t esp_pm_lock_release(esp_pm_lock_handle_t) { return ESP_ERR_NOT_SUPPORTED; }
inline esp_err_t esp_pm_lock_delete(esp_pm_lock_handle_t) { return ESP_ERR_NOT_SUPPORTED; }
