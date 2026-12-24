#pragma once
// Accepts every route and never gets a request.
#include <Arduino.h>

#include <functional>

#include "FS.h"
#include "IPAddress.h"
#include "NetworkClient.h"
#include "WiFi.h"
enum http_method {
  HTTP_DELETE = 0,
  HTTP_GET,
  HTTP_HEAD,
  HTTP_POST,
  HTTP_PUT,
  HTTP_CONNECT,
  HTTP_OPTIONS,
  HTTP_TRACE,
  HTTP_COPY,
  HTTP_LOCK,
  HTTP_MKCOL,
  HTTP_MOVE,
  HTTP_PROPFIND,
  HTTP_PROPPATCH,
  HTTP_SEARCH,
  HTTP_UNLOCK,
  HTTP_PATCH = 28
};
typedef enum http_method HTTPMethod;
#define HTTP_ANY (HTTPMethod)(255)
#define HTTP_UPLOAD_BUFLEN 1436
#define HTTP_RAW_BUFLEN 1436
#define CONTENT_LENGTH_UNKNOWN ((size_t)-1)
#define CONTENT_LENGTH_NOT_SET ((size_t)-2)
enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
enum HTTPRawStatus { RAW_START, RAW_WRITE, RAW_END, RAW_ABORTED };
struct HTTPUpload {
  HTTPUploadStatus status;
  String filename, name, type;
  size_t totalSize = 0, currentSize = 0;
  uint8_t buf[HTTP_UPLOAD_BUFLEN];
};
struct HTTPRaw {
  HTTPRawStatus status;
  size_t totalSize = 0, currentSize = 0;
  uint8_t buf[HTTP_RAW_BUFLEN];
  void* data = nullptr;
};
class WebServer;
class RequestHandler {
 public:
  virtual ~RequestHandler() = default;
  virtual bool canHandle(HTTPMethod, const String&) { return false; }
  virtual bool canUpload(const String&) { return false; }
  virtual bool canRaw(const String&) { return false; }
  virtual bool canHandle(WebServer&, HTTPMethod, const String&) { return false; }
  virtual bool canUpload(WebServer&, const String&) { return false; }
  virtual bool canRaw(WebServer&, const String&) { return false; }
  virtual bool handle(WebServer&, HTTPMethod, const String&) { return false; }
  virtual void upload(WebServer&, const String&, HTTPUpload&) {}
  virtual void raw(WebServer&, const String&, HTTPRaw&) {}
};
class Middleware {
 public:
  typedef std::function<bool(void)> Callback;
  typedef std::function<bool(WebServer&, Callback)> Function;
};
class WebServer {
 public:
  typedef std::function<void(void)> THandlerFunction;
  explicit WebServer(int = 80) {}
  virtual ~WebServer() {
    for (RequestHandler* h : handlers) delete h;
  }
  void begin() {}
  void begin(uint16_t) {}
  void handleClient() {}
  void close() {}
  void stop() {}
  void addHandler(RequestHandler* h) { handlers.push_back(h); }
  void onNotFound(THandlerFunction) {}
  WebServer& addMiddleware(Middleware::Function) { return *this; }
  void collectHeaders(const char*[], size_t) {}
  template <typename... T>
  void collectHeaders(T...) {}
  void enableCORS(bool = true) {}
  void enableDelay(bool) {}
  String uri() const { return {}; }
  HTTPMethod method() const { return HTTP_GET; }
  NetworkClient& client() { return _currentClient; }
  HTTPUpload& upload() { return up; }
  HTTPRaw& raw() { return body; }
  String arg(const String&) const { return {}; }
  String arg(int) const { return {}; }
  String argName(int) const { return {}; }
  int args() const { return 0; }
  bool hasArg(const String&) const { return false; }
  String header(const String&) const { return {}; }
  bool hasHeader(const String&) const { return false; }
  int clientContentLength() const { return 0; }
  template <typename... T>
  void send(int, T&&...) {}
  template <typename... T>
  void send_P(int, T&&...) {}
  void setContentLength(size_t) {}
  void sendHeader(const String&, const String&, bool = false) {}
  void sendContent(const String&) {}
  void sendContent(const char*, size_t) {}
  void sendContent_P(const char*, size_t) {}
  static String urlDecode(const String& s) { return s; }

 protected:
  struct RequestArgument {
    String key, value;
  };
  virtual size_t _currentClientWrite(const char*, size_t n) { return n; }
  virtual size_t _currentClientWrite_P(PGM_P, size_t n) { return n; }
  RequestArgument* _currentArgs = nullptr;
  RequestArgument* _postArgs = nullptr;
  int _currentArgCount = 0, _postArgsLen = 0;
  NetworkClient _currentClient;

 private:
  std::vector<RequestHandler*> handlers;
  HTTPUpload up;
  HTTPRaw body;
};
