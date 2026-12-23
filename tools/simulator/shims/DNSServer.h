#pragma once
#include "IPAddress.h"
enum class DNSReplyCode { NoError = 0, FormError = 1, ServerFailure = 2, NonExistentDomain = 3 };
class DNSServer {
 public:
  void setErrorReplyCode(DNSReplyCode) {}
  void setTTL(uint32_t) {}
  bool start(uint16_t, const String&, const IPAddress&) { return true; }
  void processNextRequest() {}
  void stop() {}
};
