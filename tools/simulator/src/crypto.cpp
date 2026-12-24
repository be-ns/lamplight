// Content protection without its ciphers: protected books say they cannot be opened.
#include <WolfsslCrypto.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>

#include <cstring>

namespace freeink::content {
WolfsslCrypto::WolfsslCrypto() { lastError = "no ciphers in the simulator"; }
WolfsslCrypto::~WolfsslCrypto() = default;
int32_t WolfsslCrypto::rsaPrivateRaw(const uint8_t*, size_t, const uint8_t*, size_t, uint8_t*, size_t) { return -1; }
bool WolfsslCrypto::aes128CbcDecrypt(const uint8_t*, const uint8_t*, const uint8_t*, size_t, uint8_t*) { return false; }
bool WolfsslCrypto::aes256CbcDecrypt(const uint8_t*, const uint8_t*, const uint8_t*, size_t, uint8_t*) { return false; }
bool WolfsslCrypto::x25519MakeKey(uint8_t*, uint8_t*) { return false; }
bool WolfsslCrypto::x25519SharedSecret(const uint8_t*, const uint8_t*, uint8_t*) { return false; }
bool WolfsslCrypto::hkdfSha256(const uint8_t*, size_t, const uint8_t*, size_t, uint8_t*, size_t) { return false; }
bool WolfsslCrypto::aes256GcmDecrypt(const uint8_t*, const uint8_t*, const uint8_t*, size_t, const uint8_t*, uint8_t*) {
  return false;
}
void WolfsslCrypto::sha1(const uint8_t*, size_t, uint8_t* out) { memset(out, 0, 20); }
void WolfsslCrypto::sha256(const uint8_t* data, size_t n, uint8_t* out) { mbedtls_sha256(data, n, out, 0); }
bool WolfsslCrypto::rsaGenerate(RsaKeyPairDer*) { return false; }
bool WolfsslCrypto::rsaPublicEncrypt(const uint8_t*, size_t, const uint8_t*, size_t, uint8_t*, size_t, size_t*) {
  return false;
}
bool WolfsslCrypto::rsaPrivateSignRaw(const uint8_t*, size_t, const uint8_t*, uint8_t*) { return false; }
bool WolfsslCrypto::aes128CbcEncrypt(const uint8_t*, const uint8_t*, const uint8_t*, size_t, uint8_t*) { return false; }
bool WolfsslCrypto::pkcs12Extract(const uint8_t*, size_t, const std::string&, std::vector<uint8_t>*,
                                  std::vector<uint8_t>*) {
  return false;
}
void WolfsslCrypto::randomBytes(uint8_t* out, size_t n) { esp_fill_random(out, n); }
}  // namespace freeink::content
