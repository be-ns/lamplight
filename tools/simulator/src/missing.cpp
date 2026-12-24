// The firmware declares this object but never defines it, which works as long
// as the compiler leaves no trace of it. The sanitizers do.
#include <Logging.h>

size_t MySerialImpl::write(uint8_t b) { return logSerial.write(b); }
size_t MySerialImpl::write(const uint8_t* data, size_t n) { return logSerial.write(data, n); }
void MySerialImpl::flush() {}
MySerialImpl MySerialImpl::instance;
