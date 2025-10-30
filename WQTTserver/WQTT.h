#ifndef WQTT_H
#define WQTT_H
#define WQTT_PORT   8080

#include <WebSocketsClient_Generic.h>
#include <WebSocketsServer_Generic.h>
#include <vector>
#include <algorithm>
#include "Encryption.h"

// ================== Globals ==================
static bool Serial_flag = true;               // enable serial prints
static WebSocketsClient wsClient;             // for client
static WebSocketsServer wsBroker(WQTT_PORT);  // for broker
static String msgWQTT = "";                   // last payload
bool isWQTTbroker_flag = false;               // used on client and broker
static bool WSconnected_flag = false;         // used on client side
static bool encryption_flag = true;           // must match on both sides
int malformedCount = 0;                       // used on client only

String secretKey = "1234567890abcdef";        // 16 bytes for AES-128
String iv = "abcdef1234567890";               // 16 bytes IV

struct topicListWQTT_struct {
    uint8_t clientNum;       // used on broker side only
    uint16_t resend_count;   // retransmission count
    bool subscribed_flag;    // used on client side only
    char topicMsg[64];       // last PUB message
    char topic[16];          // topic name (was String)
};
static std::vector<topicListWQTT_struct> topicListWQTT;

int resend_slowdown = 200;
unsigned long tic = 0; // for RTT measurement only

// ================== Helpers ==================
inline void charCopy(char *dest, const String &src, size_t destSize) {
    if (destSize == 0) return;
    strncpy(dest, src.c_str(), destSize - 1);
    dest[destSize - 1] = '\0';
}

// ================== Common functions ==================
inline void WQTT_publish_func(String msg, uint8_t clientNum = 255) {
    if (!isWQTTbroker_flag && !WSconnected_flag) return; // if this is a client and disconnected, return
  
    String msg_ori = msg;
    if(msg.startsWith("PUB:")){ // set client/broker PUB unacknowledged
      int firstColon = msg.indexOf(':', 4);
      if (firstColon > 0) {
          String pubTopic = msg.substring(4, firstColon);
          String pubMsg = msg.substring(firstColon + 1);
          for (auto &t : topicListWQTT) if (strcmp(t.topic, pubTopic.c_str()) == 0){
            charCopy(t.topicMsg, msg, sizeof(t.topicMsg));
            if(t.resend_count==0) t.resend_count=resend_slowdown*16-1; // resend_count 16 times. multiply X to skip X everytime (like a timeout/slowdown mechanism)
          }
      }
    }

    if (encryption_flag) msg = aesEncrypt(secretKey, iv, msg);

    if (isWQTTbroker_flag) {
        if (clientNum != 255) {
            wsBroker.sendTXT(clientNum, msg);
            if (Serial_flag) Serial.println("[To client " + String(clientNum) + "] " + msg_ori);
        } else {
            wsBroker.broadcastTXT(msg);
            if (Serial_flag) Serial.println("[To all clients] " + msg_ori);
        }
    } else {
        tic = millis();
        wsClient.sendTXT(msg);
        if (Serial_flag) Serial.println("[To WQTT broker] " + msg_ori);
    }
}

inline String WQTT_process_func() {
    msgWQTT = "";
    if (isWQTTbroker_flag) {
        if (encryption_flag && (millis() > nonceExpiry || currentNonce == "")) generateNonce();
        for (auto &t : topicListWQTT) {
            if (strncmp(t.topicMsg, "PUB:", 4) == 0 && t.resend_count > 0 && t.resend_count % resend_slowdown == 0) {
                WQTT_publish_func(String(t.topicMsg),t.clientNum);
                t.resend_count--;
            }
        }
        wsBroker.loop();
    } else {
        if (WSconnected_flag) {
            for (auto &t : topicListWQTT) {
                if (t.resend_count > 0){
                    if(t.resend_count % resend_slowdown == 0) {
                      if (!t.subscribed_flag) 
                          if (strcmp(t.topicMsg, "UNSUB") == 0)   WQTT_publish_func("UNSUB:" + String(t.topic));
                          else                                    WQTT_publish_func("SUB:" + String(t.topic));
                      if (strncmp(t.topicMsg, "PUB:", 4) == 0)    WQTT_publish_func(String(t.topicMsg));
                    }
                    t.resend_count--;
                }
            }
        }
        wsClient.loop();
    }
    return msgWQTT;
}

// ================== Topic Helpers ==================
inline void WQTT_clientSubscribeTopic_func(const String &topic) {
    for (auto &t : topicListWQTT)
        if (strcmp(t.topic, topic.c_str()) == 0) return;

    topicListWQTT_struct tmp{};
    tmp.clientNum = 0;
    tmp.resend_count = resend_slowdown * 16;
    tmp.subscribed_flag = false;
    tmp.topicMsg[0] = '\0';
    charCopy(tmp.topic, topic, sizeof(tmp.topic));
    topicListWQTT.push_back(tmp);
}

inline void WQTT_clientUnSubscribeTopic_func(const String &topic) {
    if (!isWQTTbroker_flag) {
        for (auto &t : topicListWQTT) {
            if (strcmp(t.topic, topic.c_str()) == 0) {
                t.subscribed_flag = false;
                t.resend_count = resend_slowdown * 16;
                charCopy(t.topicMsg, "UNSUB", sizeof(t.topicMsg));
                if (Serial_flag) Serial.println("[Marked for UNSUB] " + topic);
                return;
            }
        }
    }
}

inline String WQTT_clientGetLastMessage_func(const String &topic) {
    for (auto &t : topicListWQTT)
        if (strcmp(t.topic, topic.c_str()) == 0) return String(t.topicMsg);
    return "";
}

// ================== Broker ==================
inline void WQTT_brokerHandleMessage_func(uint8_t num, String msg) {
    if (Serial_flag) Serial.printf("[Received from client %u] %s\n", num, msg.c_str());

    if (msg.startsWith("SUB:")) {
        String subTopic = msg.substring(4);
        bool found = false;
        for (auto &t : topicListWQTT)
            if (t.clientNum == num && strcmp(t.topic, subTopic.c_str()) == 0) { found = true; break; }
        if (!found) {
            topicListWQTT_struct tmp{};
            tmp.clientNum = num;
            tmp.resend_count = 0;
            tmp.subscribed_flag = true;
            tmp.topicMsg[0] = '\0';
            charCopy(tmp.topic, subTopic, sizeof(tmp.topic));
            for (auto &t2 : topicListWQTT) { // Check for existing topic messages to forward
                if (strcmp(t2.topic, subTopic.c_str()) == 0 && strlen(t2.topicMsg) > 0) { 
                    Serial.print(t2.topicMsg); Serial.println("<<<< copied");
                    charCopy(tmp.topicMsg, t2.topicMsg, sizeof(tmp.topicMsg)); // copy message
                    tmp.resend_count=resend_slowdown*16; // enable send
                    break;
                }
            }
            topicListWQTT.push_back(tmp);
        }
        WQTT_publish_func("SUBACK:" + subTopic, num);
    }
    else if (msg.startsWith("UNSUB:")) {
        String unsubTopic = msg.substring(6);
        topicListWQTT.erase(std::remove_if(topicListWQTT.begin(), topicListWQTT.end(),
            [&](const topicListWQTT_struct &t) {
                return t.clientNum == num && strcmp(t.topic, unsubTopic.c_str()) == 0;
            }), topicListWQTT.end());
        WQTT_publish_func("UNSUBACK:" + unsubTopic, num);
    }
    else if (msg.startsWith("PUB:")) {
        int firstColon = msg.indexOf(':', 4);
        if (firstColon > 0) {
            String topic = msg.substring(4, firstColon);
            String message = msg.substring(firstColon + 1);
            WQTT_publish_func("PUBACK:" + topic, num);
            for (auto &t : topicListWQTT) {
                if (strcmp(t.topic, topic.c_str()) == 0) {
                    WQTT_publish_func(msg, t.clientNum);
                }
            }
        }
    }
    else if (msg.startsWith("PUBACK:")) {
        String topic = msg.substring(7);
        for (auto &t : topicListWQTT) {
            if (t.clientNum == num && strcmp(t.topic, topic.c_str()) == 0) { 
                t.resend_count = 0; 
            }
        }
    }
    else if (msg == "INCORRECT_NONCE") {
        WQTT_publish_func("NACK", num);
    }
}

inline void WQTT_brokerEventHandler_func(uint8_t num, WStype_t type, uint8_t *payload, size_t length) {
    switch (type) {
        case WStype_DISCONNECTED:
            if (Serial_flag) Serial.printf("[Client %u] Disconnected\n", num);
            for (auto &t : topicListWQTT) {
                if (t.clientNum == num) { // Clear sensitive data
                    memset(t.topicMsg, 0, sizeof(t.topicMsg));
                    memset(t.topic, 0, sizeof(t.topic));
                    t.subscribed_flag = false;
                    t.resend_count = 0;
                }
            }
            topicListWQTT.erase(std::remove_if(topicListWQTT.begin(), topicListWQTT.end(),
                [num](const topicListWQTT_struct &t) { return t.clientNum == num; }),
                topicListWQTT.end());
            topicListWQTT.shrink_to_fit();
            break;

        case WStype_CONNECTED: {
            IPAddress ip = wsBroker.remoteIP(num);
            if (Serial_flag) Serial.printf("[Client %u] Connected from %s\n", num, ip.toString().c_str());
        } break;

        case WStype_TEXT: {
            String msg = String((char*)payload);
            if (encryption_flag) msg = aesDecrypt(secretKey, iv, msg);
            msgWQTT = msg;
            WQTT_brokerHandleMessage_func(num, msg);
        } break;

        default: break;
    }
}

inline void WQTT_initBroker_func() {
    wsBroker.begin();
    wsBroker.onEvent([](uint8_t num, WStype_t type, uint8_t *payload, size_t length) {
        WQTT_brokerEventHandler_func(num, type, payload, length);
    });
    wsBroker.enableHeartbeat(5000, 5000, 2);
    if (Serial_flag) Serial.printf("WebSocket broker started on port %d\n", WQTT_PORT);
    isWQTTbroker_flag = true;
}

// ================== Client ==================
String WQTT_serverIP_record = "";

inline void WQTT_clientEventHandler_func(WStype_t type, uint8_t *payload, size_t length);
inline void WQTT_initClient_func(const char *broker);

unsigned long lastNackHandled = 0;  
const unsigned long nackInterval = 60000; // 1 minute in ms
inline void WQTT_clientEventHandler_func(WStype_t type, uint8_t *payload, size_t length) {
    switch (type) {
        case WStype_DISCONNECTED:
            if (Serial_flag) Serial.println("Disconnected from WQTT broker");
            for (auto &t : topicListWQTT) { t.subscribed_flag = false; t.resend_count = resend_slowdown * 16; }
            WSconnected_flag = false;
            break;

        case WStype_CONNECTED:
            if (Serial_flag) Serial.println("Connected to WQTT broker");
            WSconnected_flag = true;
            break;

        case WStype_TEXT: {
            String msg = String((char*)payload);
            if (encryption_flag) msg = aesDecrypt(secretKey, iv, msg);
            msgWQTT = msg;
            if (Serial_flag) Serial.println("[From WQTT broker] " + msg);

            if (msg.startsWith("SUBACK:")) {
                malformedCount = 0;
                String topic = msg.substring(7);
                for (auto &t : topicListWQTT) if (strcmp(t.topic, topic.c_str()) == 0){
                  t.subscribed_flag = true;
                  t.resend_count = 0;
                }
            }
            else if (msg.startsWith("UNSUBACK:")) {
                malformedCount = 0;
                String topic = msg.substring(9);
                topicListWQTT.erase(std::remove_if(topicListWQTT.begin(), topicListWQTT.end(),
                    [&](const topicListWQTT_struct &t) { return strcmp(t.topic, topic.c_str()) == 0; }),
                    topicListWQTT.end());
            }
            else if (msg.startsWith("PUB:")) {
                malformedCount = 0;
                int colon_index = msg.indexOf(':', 4);
                if (colon_index > 0) {
                    String topic = msg.substring(4, colon_index);
                    WQTT_publish_func("PUBACK:" + topic);
                }
            }
            else if (msg.startsWith("PUBACK:")) {
                malformedCount = 0;
                if (tic != 0) Serial.println("Elapsed:" + String(millis() - tic));
                tic = 0;
                String topic = msg.substring(7);
                for (auto &t : topicListWQTT) if (strcmp(t.topic, topic.c_str()) == 0) t.resend_count = 0;
            }
            else if (msg=="NACK") {
                malformedCount = 0;
                for (auto &t : topicListWQTT) if (t.resend_count > 0) {
                  int remainder = t.resend_count % resend_slowdown;
                  // Check if it's NOT within ±2 of a multiple of resend_slowdown to avoid multiple NACK sent too fast
                  if (remainder > 2 && remainder < (resend_slowdown - 2)) {
                    t.resend_count -= remainder;  // trigger immediate resend
                  }
                }
            }
        } break;

        default: break;
    }
}

inline void WQTT_initClient_func(const char *broker) {
    if (Serial_flag) Serial.println("Connecting to server " + String(broker));
    wsClient.begin(broker, WQTT_PORT, "/");
    wsClient.onEvent([](WStype_t type, uint8_t *payload, size_t length) {
        WQTT_clientEventHandler_func(type, payload, length);
    });
    wsClient.setReconnectInterval(2000 + (esp_random() % 2000));
    wsClient.enableHeartbeat(5000, 5000, 2);
    isWQTTbroker_flag = false;
    WQTT_serverIP_record = String(broker);
}

#endif // WQTT_H
