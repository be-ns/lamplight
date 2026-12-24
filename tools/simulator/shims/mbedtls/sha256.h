#pragma once
#include <cstddef>
#include <cstdint>
typedef struct {
  uint32_t state[8];
  uint64_t total;
  unsigned char pending[64];
} mbedtls_sha256_context;
void mbedtls_sha256_init(mbedtls_sha256_context*);
void mbedtls_sha256_free(mbedtls_sha256_context*);
int mbedtls_sha256_starts(mbedtls_sha256_context*, int is224);
int mbedtls_sha256_update(mbedtls_sha256_context*, const unsigned char* data, size_t n);
int mbedtls_sha256_finish(mbedtls_sha256_context*, unsigned char* out);
int mbedtls_sha256(const unsigned char* data, size_t n, unsigned char* out, int is224);
