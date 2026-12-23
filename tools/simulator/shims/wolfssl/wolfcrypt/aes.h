#pragma once
// No cipher: every call fails, so protected books stay locked.
#include <cstdint>
using byte = uint8_t;
using word32 = uint32_t;
struct Aes {};
constexpr int INVALID_DEVID = -2, AES_ENCRYPTION = 0, AES_DECRYPTION = 1, AES_BLOCK_SIZE = 16;
constexpr int SIM_NO_CIPHER = -1;
inline int wc_AesInit(Aes*, void*, int) { return SIM_NO_CIPHER; }
inline void wc_AesFree(Aes*) {}
inline int wc_AesSetKey(Aes*, const byte*, word32, const byte*, int) { return SIM_NO_CIPHER; }
inline int wc_AesCbcEncrypt(Aes*, byte*, const byte*, word32) { return SIM_NO_CIPHER; }
inline int wc_AesGcmSetKey(Aes*, const byte*, word32) { return SIM_NO_CIPHER; }
inline int wc_AesGcmEncrypt(Aes*, byte*, const byte*, word32, const byte*, word32, byte*, word32, const byte*, word32) {
  return SIM_NO_CIPHER;
}
inline int wc_AesGcmDecrypt(Aes*, byte*, const byte*, word32, const byte*, word32, const byte*, word32, const byte*,
                            word32) {
  return SIM_NO_CIPHER;
}
