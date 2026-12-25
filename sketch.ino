#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// OLED Setup
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// Pins
const int gpsPotPin = 34;
const int hospAPin = 32;
const int hospBPin = 33;
const int buzzerPin = 15;

// Traffic LEDs (Lane 1 = Ambulance, Lane 2 = Cross Traffic)
const int L1_R = 25, L1_Y = 26, L1_G = 27;
const int L2_R = 14, L2_Y = 12, L2_G = 13;

// Wi-Fi & MQTT (Change topic name to something unique for your team!)
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.emqx.io";
const char* mqtt_topic = "smart_ambulance/madurai_demo_01";

WiFiClient espClient;
PubSubClient client(espClient);

unsigned long prevSignalMillis = 0;
unsigned long prevPublishMillis = 0;
int signalState = 0;

void setup() {
  Serial.begin(115200);
  
  pinMode(hospAPin, INPUT);
  pinMode(hospBPin, INPUT);
  pinMode(buzzerPin, OUTPUT);
  
  int leds[] = {L1_R, L1_Y, L1_G, L2_R, L2_Y, L2_G};
  for (int i = 0; i < 6; i++) pinMode(leds[i], OUTPUT);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED failed");
    while (true);
  }
  
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 10);
  display.println("Connecting WiFi...");
  display.display();

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
  }
  
  client.setServer(mqtt_server, 1883);
}

void reconnectMQTT() {
  while (!client.connected()) {
    String clientId = "ESP32-Amb-" + String(random(0xffff), HEX);
    if (!client.connect(clientId.c_str())) {
      delay(1000);
    }
  }
}

void setLights(int r1, int y1, int g1, int r2, int y2, int g2) {
  digitalWrite(L1_R, r1); digitalWrite(L1_Y, y1); digitalWrite(L1_G, g1);
  digitalWrite(L2_R, r2); digitalWrite(L2_Y, y2); digitalWrite(L2_G, g2);
}

void loop() {
  if (!client.connected()) reconnectMQTT();
  client.loop();

  // 1. Read Simulated GPS Position (1000m down to 0m from signal)
  int potVal = analogRead(gpsPotPin);
  int distance = map(potVal, 0, 4095, 1000, 0);
  
  // Simulated GPS Coordinates moving toward intersection (e.g., Madurai route)
  float lat = 9.9252 + (distance * 0.00001);
  float lng = 78.1198 + (distance * 0.00001);

  // 2. Check Hospital ICU Bed Availability
  bool hospA = digitalRead(hospAPin);
  bool hospB = digitalRead(hospBPin);
  String assignedHospital = "NO ICU BEDS";
  if (hospA) assignedHospital = "Apollo Hospital (2.1 km)";
  else if (hospB) assignedHospital = "Meenakshi Mission (4.5 km)";

  // 3. Traffic Signal Preemption Logic (< 300m triggers Green Corridor)
  bool preempt = (distance <= 300);
  if (preempt) {
    setLights(LOW, LOW, HIGH, HIGH, LOW, LOW); // Lane 1 GREEN, Lane 2 RED
    tone(buzzerPin, 1200, 100);
  } else {
    noTone(buzzerPin);
    if (millis() - prevSignalMillis >= 2000) {
      prevSignalMillis = millis();
      signalState = (signalState + 1) % 4;
    }
    if (signalState == 0) setLights(LOW, LOW, HIGH, HIGH, LOW, LOW);
    else if (signalState == 1) setLights(LOW, HIGH, LOW, HIGH, LOW, LOW);
    else if (signalState == 2) setLights(HIGH, LOW, LOW, LOW, LOW, HIGH);
    else if (signalState == 3) setLights(HIGH, LOW, LOW, LOW, HIGH, LOW);
  }

  // 4. Update Driver OLED Display
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("SMART AMBULANCE UNIT");
  display.drawLine(0, 10, 128, 10, WHITE);
  display.setCursor(0, 16);
  display.print("Dist to Sig: "); display.print(distance); display.println("m");
  display.setCursor(0, 28);
  display.print("Signal: "); display.println(preempt ? "GREEN CORRIDOR" : "NORMAL");
  display.setCursor(0, 40);
  display.println("Assigned Hospital:");
  display.setCursor(0, 52);
  display.println(assignedHospital);
  display.display();

  // 5. Publish Telemetry to Web Dashboard every 1 second
  if (millis() - prevPublishMillis >= 1000) {
    prevPublishMillis = millis();
    String payload = "{";
    payload += "\"lat\":" + String(lat, 5) + ",";
    payload += "\"lng\":" + String(lng, 5) + ",";
    payload += "\"dist\":" + String(distance) + ",";
    payload += "\"preempt\":" + String(preempt ? "true" : "false") + ",";
    payload += "\"hospA\":" + String(hospA ? "true" : "false") + ",";
    payload += "\"hospB\":" + String(hospB ? "true" : "false") + ",";
    payload += "\"dest\":\"" + assignedHospital + "\"";
    payload += "}";
    client.publish(mqtt_topic, payload.c_str());
  }
}
