// Wi-Fi 
#include <WiFi.h>
const char* ssid = "Networking_Lab";
const char* password = "skylark3203";

// WQTT
#include "WQTT.h"
String WQTT_serverIP;

RTC_DATA_ATTR int clientID = 0;
RTC_DATA_ATTR unsigned long publishInterval = 0; 
RTC_DATA_ATTR int numCycles = 0;
RTC_DATA_ATTR int scenario = 0; // 1 , 2, 3, or 4
RTC_DATA_ATTR int sequenceNum = 1;
RTC_DATA_ATTR bool unsub_flag = false;
void setup() {
  Serial.begin(115200);
  delay(100);
  
  // Ask for client ID
  while (clientID == 0) {
    Serial.println("Please input client ID (1–255):");
    while (Serial.available() == 0) delay(100);
    String idStr = Serial.readStringUntil('\n');
    idStr.trim();
    int tempID = idStr.toInt();
    if (tempID >= 1 && tempID <= 255) {
      clientID = tempID;
      Serial.print("Client ID set to: ");
      Serial.println(clientID);
    } else {
      Serial.println("Invalid ID. Please enter a number between 1 and 255.");
    }
  }
  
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
  // Wi-Fi
  while (1) {
    WiFi.begin(ssid, password);
    Serial.print("Connecting to "); Serial.println(ssid);
    delay(5000);
    if (WiFi.status() == WL_CONNECTED) break;
  }
  Serial.println("Connected to Wi-Fi");

  // Set server IP
  IPAddress gateway = WiFi.gatewayIP();
  Serial.print("Gateway: ");
  Serial.println(gateway);
  IPAddress serverIP = gateway;
  serverIP[3] = 2;  // Set last octet to 2
  WQTT_serverIP = serverIP.toString();

  // Init WQTT
  reconnect_time = millis();
  WQTT_initClient_func(WQTT_serverIP.c_str());

  // Subscribe to topics
  
  if(clientID<=5){
    WQTT_clientSubscribeTopic_func("topic1");
    WQTT_clientSubscribeTopic_func("topic2");
    WQTT_clientSubscribeTopic_func("topic3");
    WQTT_clientSubscribeTopic_func("topic4");
    WQTT_clientSubscribeTopic_func("topic5");
  }
  else if(clientID>5){
    WQTT_clientSubscribeTopic_func("topic6");
    WQTT_clientSubscribeTopic_func("topic7");
    WQTT_clientSubscribeTopic_func("topic8");
    WQTT_clientSubscribeTopic_func("topic9");
    WQTT_clientSubscribeTopic_func("topic10");
  }

}

String pubMsg = "";

unsigned long timer = 0;
bool timerRunning = false;
unsigned long WQTT_process_ms_timer = 0;
void loop() {
  
  static int sequenceNum_local = 1;
  static unsigned long timer_prev = 0;
  static unsigned long nextSend = 0;
  static bool start_flag = false;
  static bool sent_flag = false;

  unsigned long timer_now = millis();

  // Process incoming message
  if(timer_now-WQTT_process_ms_timer>WQTT_process_ms){
    WQTT_process_ms_timer = timer_now;
    msgWQTT = WQTT_process_func();
  }

  if (msgWQTT.startsWith("PUB:topic0")) {
    // Start condition from topic0 message
    sequenceNum_local = 1;
    start_flag = true;
    timer_prev = timer_now;
    nextSend = random(0, publishInterval-4000);  // Set random interval
    sent_flag = false;
    Serial.println("=================================");
    Serial.println("Publishing cycle started...");
    Serial.print("Client ID: ");
    Serial.println(clientID);
    Serial.print("Number of Cycles: ");
    Serial.println(numCycles);
    Serial.print("Publish Interval (ms): ");
    Serial.println(publishInterval);
    Serial.println("=================================");
    Serial.println("<<<<<<<<<<<<<<<<<<<<<<<<<<< New cycle started >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>");
  }
  else if (msgWQTT.startsWith("RESTART")) {
    ESP.restart();
  }

  // Wait for publish interval (cycle window)
  if (start_flag && timer_now - timer_prev >= publishInterval && sequenceNum_local <= numCycles) {
    timer_prev = timer_now;
    nextSend = random(0, publishInterval-2000);  // Random time in this cycle
    sent_flag = false;
    Serial.println("<<<<<<<<<<<<<<<<<<<<<<<<<<< New cycle started >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>");
  }

  // Publish at random time within the interval
  if (start_flag && !sent_flag && timer_now - timer_prev >= nextSend && sequenceNum_local <= numCycles) {
    pubMsg = "PUB:topic" + String(clientID) + ":Hello from client " + String(clientID) + " msg " + String(sequenceNum++);
    sequenceNum_local++;
    WQTT_publish_func(pubMsg,true);
    sent_flag = true;
    Serial.println("Published: " + pubMsg);
  }

  if(scenario==4 && sequenceNum<numCycles*10 && sequenceNum_local==numCycles){
    timer = millis();
    timerRunning = true;
  }
  if(scenario==4 && timerRunning && millis() - timer >= 5000) {
    Serial.println("Restarting ESP...");
    delay(100);
    esp_sleep_enable_timer_wakeup(1 * 1000000ULL);
    esp_deep_sleep_start();
  }

  
  if(scenario==2 && millis()>20000 && unsub_flag==false){ // unsubscription test
    unsub_flag = true;
    Serial.println("Unsubscription");
    for (int i = 1; i <= 10; i++) {
      if (i != clientID) {
        String topic = "topic" + String(i);
        WQTT_clientUnSubscribeTopic_func(topic);
      }
    }
  }
  delay(10);
}
