#ifndef ENCRYPTION_H
#define ENCRYPTION_H

#include <Arduino.h>
#include <vector>
#include <ctype.h>
#include "mbedtls/aes.h"
extern bool isWQTTbroker_flag;

// =======================================================
// ---------- Nonce Handling ----------
// =======================================================
static String currentNonce = "0000000000000000";
static unsigned long nonceExpiry = 0;
static const unsigned long NONCE_VALID_MS = 65000; // default nonce validity duration

// Generate random nonce
inline String generateNonce(size_t length = 16) {
  String nonce; nonce.reserve(length);
  for (size_t i = 0; i < length; i++) {
    char c;
    do { c = (char)random(33, 126); } while (c == '|');
    nonce += c;
  }
  currentNonce = nonce;
  nonceExpiry = millis() + NONCE_VALID_MS;
  return nonce;
}

// =======================================================
// ---------- Helpers ----------
// =======================================================
inline uint8_t fromHexNibble(char c) {
  if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
  c = toupper(c);
  if (c >= 'A' && c <= 'F') return (uint8_t)(10 + (c - 'A'));
  return 0;
}

inline String hexEncode(const uint8_t* data, size_t len) {
  String out; out.reserve(len * 2);
  for (size_t i = 0; i < len; i++) {
    char b[3];
    sprintf(b, "%02X", data[i]);
    out += b;
  }
  return out;
}

inline bool hexDecode(const String& hex, std::vector<uint8_t>& out) {
  if (hex.length() % 2 != 0) return false;
  out.resize(hex.length() / 2);
  for (size_t i = 0; i < out.size(); i++) {
    uint8_t hi = fromHexNibble(hex[2*i]);
    uint8_t lo = fromHexNibble(hex[2*i+1]);
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return true;
}

inline String bytesToString(const uint8_t* data, size_t len) {
  String s; s.reserve(len);
  for (size_t i = 0; i < len; i++) s += (char)data[i];
  return s;
}

inline bool ivToBytes(const String& iv, uint8_t ivBuf[16]) {
  if (iv.length() == 16) {
    memcpy(ivBuf, iv.c_str(), 16);
    return true;
  }
  if (iv.length() == 32) {
    std::vector<uint8_t> tmp;
    if (!hexDecode(iv, tmp) || tmp.size() != 16) return false;
    memcpy(ivBuf, tmp.data(), 16);
    return true;
  }
  return false;
}

inline int keyBitsFromLen(size_t len) {
  if (len == 16) return 128;
  if (len == 24) return 192;
  if (len == 32) return 256;
  return (int)len * 8;
}

  
// =======================================================
// ---------- AES CBC w/ PKCS#7 ----------
// =======================================================
inline String aesEncrypt(const String &key, const String &iv, const String &input) {
  
  String msg = currentNonce + "|||" + input;  // full plaintext with nonce
  
  uint8_t ivBuf[16];
  if (!ivToBytes(iv, ivBuf)) return String("");

  const int keyBits = keyBitsFromLen(key.length());
  mbedtls_aes_context aes;
  mbedtls_aes_init(&aes);
  if (mbedtls_aes_setkey_enc(&aes, (const unsigned char*)key.c_str(), keyBits) != 0) {
    mbedtls_aes_free(&aes);
    return String("");
  }

  const size_t inLen = msg.length(); // use full message length
  const uint8_t pad = 16 - (inLen % 16);
  const size_t total = inLen + pad;

  std::vector<uint8_t> plain(total);
  memcpy(plain.data(), msg.c_str(), inLen);
  for (size_t i = inLen; i < total; i++) plain[i] = pad; // PKCS#7 padding

  std::vector<uint8_t> cipher(total);
  if (mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, total, ivBuf,
                            plain.data(), cipher.data()) != 0) {
    mbedtls_aes_free(&aes);
    return String("");
  }

  mbedtls_aes_free(&aes);
  return hexEncode(cipher.data(), cipher.size());
}

inline String aesDecrypt(const String &key, const String &iv, const String &inputHex) {
  std::vector<uint8_t> cipher;
  if (!hexDecode(inputHex, cipher) || cipher.empty() || (cipher.size() % 16) != 0) {
    return String("");
  }

  uint8_t ivBuf[16];
  if (!ivToBytes(iv, ivBuf)) return String("");
  
  const int keyBits = keyBitsFromLen(key.length());
  mbedtls_aes_context aes;
  mbedtls_aes_init(&aes);
  if (mbedtls_aes_setkey_dec(&aes, (const unsigned char*)key.c_str(), keyBits) != 0) {
    mbedtls_aes_free(&aes);
    return String("");
  }

  std::vector<uint8_t> out(cipher.size());
  if (mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, cipher.size(), ivBuf,
                            cipher.data(), out.data()) != 0) {
    mbedtls_aes_free(&aes);
    return String("");
  }
  mbedtls_aes_free(&aes);

  uint8_t pad = out.back();
  if (pad == 0 || pad > 16 || pad > out.size()) return String("");
  for (size_t i = 0; i < pad; i++) {
    if (out[out.size() - 1 - i] != pad) return String("");
  }
  const size_t realLen = out.size() - pad;

  String fullMsg = bytesToString(out.data(), realLen);

  // Extract nonce
  int nonce_index = fullMsg.indexOf("|||");
  if (nonce_index < 0) return String("MALFORMED");   // malformed. return.
  
  String extracted_nonce = fullMsg.substring(0, nonce_index);
  if(isWQTTbroker_flag){ if(extracted_nonce!=currentNonce) return String("INCORRECT_NONCE"); }
  else currentNonce = extracted_nonce;
  return fullMsg.substring(nonce_index + 3); // retrieve message by removing nonce and |||
}

#endif // ENCRYPTION_H
