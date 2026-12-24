#pragma once
// A radio that switches on and hears nothing.
#include <Arduino.h>

#include "IPAddress.h"
#include "Network.h"
#include "WiFiClient.h"
#include "esp_wifi.h"
typedef enum {
  WL_NO_SHIELD = 255,
  WL_STOPPED = 254,
  WL_IDLE_STATUS = 0,
  WL_NO_SSID_AVAIL,
  WL_SCAN_COMPLETED,
  WL_CONNECTED,
  WL_CONNECT_FAILED,
  WL_CONNECTION_LOST,
  WL_DISCONNECTED
} wl_status_t;
#define WIFI_OFF WIFI_MODE_NULL
#define WIFI_STA WIFI_MODE_STA
#define WIFI_AP WIFI_MODE_AP
#define WIFI_AP_STA WIFI_MODE_APSTA
#define WIFI_SCAN_RUNNING (-1)
#define WIFI_SCAN_FAILED (-2)
typedef enum { WIFI_FAST_SCAN, WIFI_ALL_CHANNEL_SCAN } wifi_scan_method_t;
typedef enum { WIFI_CONNECT_AP_BY_SIGNAL, WIFI_CONNECT_AP_BY_SECURITY } wifi_sort_method_t;
typedef enum {
  ARDUINO_EVENT_NONE,
  ARDUINO_EVENT_WIFI_STA_START,
  ARDUINO_EVENT_WIFI_AP_START,
  ARDUINO_EVENT_MAX
} arduino_event_id_t;
struct arduino_event_info_t {};
typedef arduino_event_id_t WiFiEvent_t;
class WiFiClass {
 public:
  bool persistent(bool) { return true; }
  bool mode(wifi_mode_t m) {
    current = m;
    if (m == WIFI_MODE_NULL) joining = false;
    return true;
  }
  wifi_mode_t getMode() { return current; }
  wl_status_t begin(const char*, const char* = nullptr, int32_t = 0, const uint8_t* = nullptr, bool = true) {
    current = WIFI_STA;
    joining = true;
    return WL_DISCONNECTED;
  }
  bool disconnect(bool off = false, bool = false) {
    joining = false;
    if (off) current = WIFI_MODE_NULL;
    return true;
  }
  wl_status_t status() { return joining ? WL_NO_SSID_AVAIL : WL_DISCONNECTED; }
  bool setAutoReconnect(bool) { return true; }
  bool setSleep(bool) { return true; }
  bool setSleep(wifi_ps_type_t) { return true; }
  bool setHostname(const char* n) {
    host = n;
    return true;
  }
  const char* getHostname() { return host.c_str(); }
  void setScanMethod(wifi_scan_method_t) {}
  void setSortMethod(wifi_sort_method_t) {}
  // Two seconds, and nobody out there. An async scan runs beside the caller.
  int16_t scanNetworks(bool async = false, bool = false, bool = false, uint32_t = 300) {
    scanEndsAt_ = millis() + 2000;
    if (async) return WIFI_SCAN_RUNNING;
    delay(2000);
    return 0;
  }
  int16_t scanComplete() { return millis() < scanEndsAt_ ? WIFI_SCAN_RUNNING : 0; }
  void scanDelete() {}
  String SSID() const { return String(); }
  String SSID(uint8_t) const { return String(); }
  int32_t RSSI() { return 0; }
  int32_t RSSI(uint8_t) { return 0; }
  uint8_t* BSSID() { return bssid; }
  uint8_t* BSSID(uint8_t) { return bssid; }
  uint8_t* BSSID(uint8_t* out) { return static_cast<uint8_t*>(memcpy(out, bssid, sizeof(bssid))); }
  String BSSIDstr() { return String("00:00:00:00:00:00"); }
  int32_t channel() { return 1; }
  int32_t channel(uint8_t) { return 1; }
  wifi_auth_mode_t encryptionType(uint8_t) { return WIFI_AUTH_OPEN; }
  String macAddress() { return String("02:00:00:00:00:01"); }
  uint8_t* macAddress(uint8_t* mac) {
    const uint8_t m[6] = {2, 0, 0, 0, 0, 1};
    memcpy(mac, m, 6);
    return mac;
  }
  IPAddress localIP() { return {}; }
  bool softAP(const char*, const char* = nullptr, int = 1, int = 0, int = 4) {
    current = WIFI_AP;
    return true;
  }
  IPAddress softAPIP() { return {192, 168, 4, 1}; }
  bool softAPdisconnect(bool = false) { return true; }
  uint8_t softAPgetStationNum() { return 0; }
  template <typename F>
  int onEvent(F, arduino_event_id_t = ARDUINO_EVENT_MAX) {
    return 1;
  }

 private:
  uint32_t scanEndsAt_ = 0;
  wifi_mode_t current = WIFI_MODE_NULL;
  bool joining = false;
  String host = "lamplight";
  uint8_t bssid[6] = {};
};
extern WiFiClass WiFi;
