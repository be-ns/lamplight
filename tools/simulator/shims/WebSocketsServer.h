#pragma once
#include <Arduino.h>

#include <functional>

#include "IPAddress.h"
typedef enum {
  WStype_ERROR,
  WStype_DISCONNECTED,
  WStype_CONNECTED,
  WStype_TEXT,
  WStype_BIN,
  WStype_FRAGMENT_TEXT_START,
  WStype_FRAGMENT_BIN_START,
  WStype_FRAGMENT,
  WStype_FRAGMENT_FIN,
  WStype_PING,
  WStype_PONG
} WStype_t;
class WebSocketsServer {
 public:
  typedef std::function<void(uint8_t, WStype_t, uint8_t*, size_t)> WebSocketServerEvent;
  explicit WebSocketsServer(uint16_t, const String& = "", const String& = "arduino") {}
  void begin() {}
  void close() {}
  void loop() {}
  void onEvent(WebSocketServerEvent) {}
  bool sendTXT(uint8_t, const char*) { return false; }
  bool sendTXT(uint8_t, const String&) { return false; }
  bool sendTXT(uint8_t, const char*, size_t) { return false; }
  void disconnect(uint8_t) {}
  bool clientIsConnected(uint8_t) { return false; }
  void enableHeartbeat(uint32_t, uint32_t, uint8_t) {}
};
