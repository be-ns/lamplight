#pragma once
#include <sys/time.h>

#include <ctime>
typedef enum { SNTP_SYNC_STATUS_RESET, SNTP_SYNC_STATUS_COMPLETED, SNTP_SYNC_STATUS_IN_PROGRESS } sntp_sync_status_t;
typedef void (*sntp_sync_time_cb_t)(struct timeval*);
inline sntp_sync_status_t sntp_get_sync_status() { return SNTP_SYNC_STATUS_RESET; }
inline void sntp_set_time_sync_notification_cb(sntp_sync_time_cb_t) {}
inline bool esp_sntp_enabled() { return false; }
inline void esp_sntp_stop() {}
