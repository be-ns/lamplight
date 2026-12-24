#pragma once
#include <mbedtls/sha256.h>
inline int wc_Sha256Hash(const unsigned char* data, unsigned int n, unsigned char* out) {
  return mbedtls_sha256(data, n, out, 0);
}
