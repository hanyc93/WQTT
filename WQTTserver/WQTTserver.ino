// Wi-Fi 
#include <WiFi.h>
const char* ssid = "Networking_Lab";
const char* password = "skylark3203";

// WQTT
#include "WQTT.h"

RTC_DATA_ATTR int scenario = 0; // 1 , 2, 3, or 4
RTC_DATA_ATTR unsigned long publishInterval = 0; 
RTC_DATA_ATTR int numCycles = 0;
unsigned long timer = 0;
bool timerRunning = false;
RTC_DATA_ATTR int cycleCount = 0;
RTC_DATA_ATTR bool autoResendMode = false;

// RAM (Optional)
#include "esp_system.h"
unsigned logRAM_timer = 0;
void logRAM() {
    uint32_t freeHeap = ESP.getFreeHeap();
    uint32_t minHeap = ESP.getMinFreeHeap();
    Serial.print("Free Heap: ");
    Serial.print(freeHeap);
    Serial.print(" bytes | Min Heap: ");
    Serial.println(minHeap);
    logRAM_timer = millis();
}

void setup() {
  Serial.begin(115200);
  delay(100);
  
  // ======== Get scenario ========
  if (scenario == 0) {
    while (Serial.available() == 0) {
      Serial.println("Please input scenario (1, 2, 3, or 4):");
      delay(1000);
    }
    String inputStr = Serial.readStringUntil('\n');
    inputStr.trim();
    int tempScenario = inputStr.toInt();
    if (tempScenario >= 1 && tempScenario <= 4) {
      scenario = tempScenario;
      Serial.print("Scenario set to: ");
      Serial.println(scenario);
    } else {
      Serial.println("Invalid scenario. Using default 1.");
      scenario = 1;
    }
  }
  // ======== Get publish interval ========
  if(publishInterval==0){
    while (Serial.available() == 0) {
      Serial.println("Please input publishInterval (ms), e.g. 10000");
      delay(1000);
    }
    String inputStr = Serial.readStringUntil('\n');
    inputStr.trim(); // remove whitespace
    unsigned long tempInterval = inputStr.toInt();
    if (tempInterval > 0) {
      publishInterval = tempInterval;
      Serial.print("Publish interval set to: ");
      Serial.println(publishInterval);
    } else {
      Serial.println("Invalid input. Using default 10000 ms.");
    }
  }
  // ======== Get number of cycles ========
  if(numCycles==0){
    while (Serial.available() == 0) {
      Serial.println("Please input number of cycles, e.g. 100");
      delay(1000);
    }
    String cycleStr = Serial.readStringUntil('\n');
    cycleStr.trim();
    int tempCycles = cycleStr.toInt();
    if (tempCycles > 0) {
      numCycles = tempCycles;
      Serial.print("Number of cycles set to: ");
      Serial.println(numCycles);
    } else {
      Serial.println("Invalid input. Using default 100 cycles.");
    }
  }
  
  while (1) {
    WiFi.begin(ssid, password);
    Serial.print("Connecting to "); Serial.println(ssid);
    delay(5000);
    if (WiFi.status() == WL_CONNECTED) break;
  }
  IPAddress gateway = WiFi.gatewayIP();
  IPAddress subnet = WiFi.subnetMask();
  IPAddress staticIP = gateway;
  staticIP[3] = 2;
  WiFi.disconnect(true); 
  delay(1000);
  WiFi.config(staticIP, gateway, subnet);
  WiFi.begin(ssid, password);
  Serial.println("Connected to Wi-Fi");

  Serial.println("=================================");
  Serial.println("Server started...");
  Serial.print("Server IP address: "); Serial.println(WiFi.localIP());
  Serial.println("=================================");
  reconnect_time = millis();
  WQTT_initBroker_func();
  timer = millis();

  cycleCount++;
}

unsigned long WQTT_process_ms_timer = 0;
void loop() {
  if(millis()-WQTT_process_ms_timer>WQTT_process_ms){
    WQTT_process_ms_timer = millis();
    msgWQTT = WQTT_process_func();
  }
  
  if (Serial.available() > 0 || (autoResendMode && millis()-timer>60000)) {
    autoResendMode = false;
    char receivedChar = Serial.read();  // Read the incoming character (optional)
    String pubMsg = "PUB:topic0:hi";
    WQTT_publish_func(pubMsg,true); // client sends to broker method. if use by bbroker, is broadcast.
    
    timer = millis();
    timerRunning = true;
  }

  // === Reset scenario every numCycles+1 elapsed ===
  if ( scenario>=3 && cycleCount<10 && timerRunning && millis() - timer >= publishInterval*(numCycles+1)) {
    Serial.println(String(numCycles) +"+1 cycles elapsed");
    autoResendMode = true;
    delay(100);
    if(scenario==3){
      Serial.println("Deep sleep for 1s");
      esp_sleep_enable_timer_wakeup(1 * 1000000ULL); 
      esp_deep_sleep_start();
    }
    timerRunning = false;
    timer = millis();
  }

  if(millis()-logRAM_timer>5000 && millis()-timer<60000) logRAM();
}
