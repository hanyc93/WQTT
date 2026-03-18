#ifndef ENCRYPTION_H
#define ENCRYPTION_H

#define NONCE_ACCEPT_WINDOW 50

#include <Arduino.h>
#include <vector>
#include <ctype.h>
#include <string.h>
#include "mbedtls/gcm.h"
#include <WiFi.h>

extern bool isWQTTbroker_flag;

// =======================================================
// ---------- Nonce Handling (AEAD requires uniqueness)
// =======================================================
static const size_t GCM_NONCE_SIZE = 12;
static const size_t GCM_TAG_SIZE = 16;

// ---------- Device & Counter ----------
static uint32_t getDeviceId() {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    uint32_t id = ((uint32_t)mac[0] << 24) | ((uint32_t)mac[1] << 16) |
                  ((uint32_t)mac[2] << 8)  | ((uint32_t)mac[3]);
    id ^= ((uint32_t)mac[4] << 8) | ((uint32_t)mac[5]);
    return id;
}
static uint32_t deviceId = getDeviceId();
static uint64_t messageCounter = 0;          // local counter for outgoing messages & counter for replay prevention

inline void initNonceSystem() {
    if (deviceId == 0) {
        uint64_t mac = ESP.getEfuseMac();
        deviceId = (uint32_t)(mac & 0xFFFFFFFF);
    }
}

// ---------- Generate 12-byte nonce ----------
inline String generateNonce() {
    initNonceSystem();
    messageCounter++;
    uint8_t nonce[GCM_NONCE_SIZE];
    memcpy(nonce, &deviceId, 4);
    memcpy(nonce + 4, &messageCounter, 8);
    String nonceStr;
    for (size_t i = 0; i < GCM_NONCE_SIZE; i++) nonceStr += (char)nonce[i];
    return nonceStr;
}

// =======================================================
// ---------- Helpers ----------
inline uint8_t fromHexNibble(char c) {
    if (c >= '0' && c <= '9') return (uint8_t)(c - '0');
    c = toupper(c);
    if (c >= 'A' && c <= 'F') return (uint8_t)(10 + (c - 'A'));
    return 0;
}

inline String hexEncode(const uint8_t* data, size_t len) {
    String out; out.reserve(len*2);
    for (size_t i = 0; i < len; i++) {
        char b[3]; sprintf(b,"%02X",data[i]); out += b;
    }
    return out;
}

inline bool hexDecode(const String& hex, std::vector<uint8_t>& out) {
    if (hex.length()%2!=0) return false;
    out.resize(hex.length()/2);
    for (size_t i=0;i<out.size();i++) {
        out[i] = (fromHexNibble(hex[2*i]) << 4) | fromHexNibble(hex[2*i+1]);
    }
    return true;
}

inline String bytesToString(const uint8_t* data, size_t len) {
    String s; s.reserve(len);
    for (size_t i=0;i<len;i++) s += (char)data[i];
    return s;
}

inline int keyBitsFromLen(size_t len) {
    if (len==16) return 128;
    if (len==24) return 192;
    if (len==32) return 256;
    return (int)len*8;
}

// ---------- Convert nonce string to bytes ----------
inline bool nonceToBytes(const String& nonceStr, uint8_t nonce[GCM_NONCE_SIZE]) {
    if (nonceStr.length()==GCM_NONCE_SIZE) {
        memcpy(nonce, nonceStr.c_str(), GCM_NONCE_SIZE);
        return true;
    }
    if (nonceStr.length()==GCM_NONCE_SIZE*2) {
        std::vector<uint8_t> tmp;
        if (!hexDecode(nonceStr,tmp)) return false;
        if (tmp.size()!=GCM_NONCE_SIZE) return false;
        memcpy(nonce,tmp.data(),GCM_NONCE_SIZE);
        return true;
    }
    return false;
}

// =======================================================
// ---------- AES-GCM Encryption ----------
inline String aesEncrypt(const String &key, const String &nonceStr, const String &input) {
    uint8_t nonce[GCM_NONCE_SIZE];
    if(!nonceToBytes(nonceStr,nonce)) return "";

    mbedtls_gcm_context gcm; mbedtls_gcm_init(&gcm);
    int keyBits = keyBitsFromLen(key.length());
    if(mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, (const unsigned char*)key.c_str(), keyBits)!=0){
        mbedtls_gcm_free(&gcm); return "";
    }

    size_t len = input.length();
    std::vector<uint8_t> cipher(len);
    uint8_t tag[GCM_TAG_SIZE];

    if(mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, nonce, GCM_NONCE_SIZE,
        NULL,0,(const unsigned char*)input.c_str(), cipher.data(), GCM_TAG_SIZE, tag)!=0){
        mbedtls_gcm_free(&gcm); return "";
    }

    mbedtls_gcm_free(&gcm);
    String out; out.reserve((GCM_NONCE_SIZE+len+GCM_TAG_SIZE)*2);
    out += hexEncode(nonce,GCM_NONCE_SIZE);
    out += hexEncode(cipher.data(),cipher.size());
    out += hexEncode(tag,GCM_TAG_SIZE);
    return out;
}

// =======================================================
// ---------- AES-GCM Decryption with monotonic counter ----------
inline bool extractCounterFromNonce(const uint8_t nonce[GCM_NONCE_SIZE], uint64_t &counterOut){
    memcpy(&counterOut, nonce+4, 8);
    return true;
}

inline String aesDecrypt(const String &key, const String &iv_unused, const String &inputHex) {
    std::vector<uint8_t> data;
    if(!hexDecode(inputHex,data)) return "";
    if(data.size() < (GCM_NONCE_SIZE+GCM_TAG_SIZE)) return "";

    uint8_t *nonce = data.data();
    uint8_t *tag   = data.data() + data.size() - GCM_TAG_SIZE;
    uint8_t *cipher= data.data() + GCM_NONCE_SIZE;
    size_t cipherLen = data.size() - GCM_NONCE_SIZE - GCM_TAG_SIZE;

    mbedtls_gcm_context gcm; mbedtls_gcm_init(&gcm);
    int keyBits = keyBitsFromLen(key.length());
    if(mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES,(const unsigned char*)key.c_str(), keyBits)!=0){
        mbedtls_gcm_free(&gcm); return "";
    }

    std::vector<uint8_t> plain(cipherLen);
    int result = mbedtls_gcm_auth_decrypt(&gcm,cipherLen,nonce,GCM_NONCE_SIZE,NULL,0,tag,GCM_TAG_SIZE,cipher,plain.data());
    mbedtls_gcm_free(&gcm);
    if(result!=0) return "AUTH_FAILED";

    // ---------- Replay Prevention ----------
    uint64_t messageCounter_rx = 0;
    extractCounterFromNonce(nonce, messageCounter_rx);
    
    if(messageCounter_rx+NONCE_ACCEPT_WINDOW >= messageCounter) messageCounter = messageCounter_rx;  // update local counter using received message
    else                                                        return "REPLAY";                     // counter lower than expected -> replay

    return bytesToString(plain.data(), cipherLen);
}

#endif