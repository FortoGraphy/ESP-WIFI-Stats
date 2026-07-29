#include <Arduino.h>
#include <Wire.h>
#include <Servo.h>
#include <WiFiManager.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>

// === Piny (NodeMCU v2) ===
#define OLED_SDA 4    // D2
#define OLED_SCL 5    // D1
#define ENC_CLK 14   // D5
#define ENC_DT 12    // D6
#define ENC_SW 13    // D7
#define SERVO_PIN 15 // D8 - signal pro 180° 9g servo (napajeni z externi baterky!)
#define OLED_ADDR 0x3C
#define SCREEN_W 128
#define SCREEN_H 64

// === Konstanty ===
#define RSSI_SAMPLES 80
#define RSSI_SAMPLE_MS 2000
#define PING_INTERVAL_MS 10000
#define RSSI_MIN -100
#define RSSI_MAX -50
#define LONG_PRESS_MS 2000

// === Objekty ===
Adafruit_SH1106G display(SCREEN_W, SCREEN_H, &Wire, -1);
WiFiManager wm;
Servo servo;

// === Stav ===
int rssiHistory[RSSI_SAMPLES];
int rssiIndex = 0;
bool rssiFilled = false;
unsigned long lastRssiSample = 0;
unsigned long lastPing = 0;
unsigned long pingMs = 0;
int displayMode = 0;  // 0=SSID+RSSI+Up+Ping, 1=IP+GW, 2=Up+Ping
unsigned long lastSwPress = 0;
unsigned long swPressStart = 0;
bool lastSwState = HIGH;
bool startConfigPortalRequested = false;
int lastEncState = 0;  // pro enkoder CLK+DT, inicializuje se v setup()
float servoAngle = 90;   // aktualni uhel pro plynuly pohyb
float smoothedRssi = -70; // vyhlazeny RSSI pro servo

void addRssiSample(int rssi) {
  rssiHistory[rssiIndex] = rssi;
  rssiIndex = (rssiIndex + 1) % RSSI_SAMPLES;
  if (rssiIndex == 0) rssiFilled = true;
}

void resetOnDisconnect() {
  rssiIndex = 0;
  rssiFilled = false;
  for (int i = 0; i < RSSI_SAMPLES; i++) rssiHistory[i] = RSSI_MIN;
  pingMs = -1;
  servoAngle = 0;
  smoothedRssi = RSSI_MIN;
}

int rssiToHeight(int rssi, int maxH) {
  if (rssi > RSSI_MAX) rssi = RSSI_MAX;
  if (rssi < RSSI_MIN) rssi = RSSI_MIN;
  return map(rssi, RSSI_MIN, RSSI_MAX, 0, maxH);
}

void measurePing() {
  WiFiClient client;
  HTTPClient http;
  http.begin(client, F("http://connectivitycheck.gstatic.com/generate_204"));
  http.setTimeout(2000);
  unsigned long start = millis();
  int code = http.GET();
  unsigned long elapsed = millis() - start;
  http.end();
  yield();
  pingMs = (code == 204 || code == 200) ? (int)elapsed : -1;
}

void configModeCallback(WiFiManager* wm) {
  display.clearDisplay();
  display.setCursor(0, 0);
  display.print(F("Connect to"));
  display.setCursor(0, 12);
  display.print(F("Server State"));
  display.setCursor(0, 28);
  display.print(F("192.168.4.1"));
  display.display();
}

String formatUptime(unsigned long ms) {
  unsigned long sec = ms / 1000;
  unsigned long min = sec / 60;
  unsigned long hr = min / 60;
  sec %= 60;
  min %= 60;
  if (hr > 0) {
    return String(hr) + "h " + String(min) + "m";
  } else if (min > 0) {
    return String(min) + "m " + String(sec) + "s";
  } else {
    return String(sec) + "s";
  }
}

void drawDisplay() {
  display.clearDisplay();
  display.setTextColor(SH110X_WHITE);

  // Graf RSSI (horni cast)
  int graphH = 36;
  int graphY = 2;
  int samples = rssiFilled ? RSSI_SAMPLES : rssiIndex;
  if (samples > 0) {
    int startIdx = rssiFilled ? rssiIndex : 0;
    for (int i = 0; i < SCREEN_W && i < samples; i++) {
      int idx = (startIdx + samples - 1 - i) % RSSI_SAMPLES;
      int h = rssiToHeight(rssiHistory[idx], graphH);
      int x = SCREEN_W - 1 - i;
      display.drawFastVLine(x, graphY + graphH - h, h, SH110X_WHITE);
    }
  }
  display.drawRect(0, graphY, SCREEN_W, graphH, SH110X_WHITE);

  // Spodni cast - podle displayMode (otacky enkoderu), kazdy rezim na vlastni radky = zadne prekryvani
  display.setTextSize(1);
  int row = 40;
  if (WiFi.status() == WL_CONNECTED) {
    if (displayMode == 0) {
      // Rezim 0: SSID + RSSI (zkraceno)
      String ssid = WiFi.SSID();
      if (ssid.length() > 14) ssid = ssid.substring(0, 11) + "...";
      display.setCursor(0, row);
      display.print(ssid);
      display.print(F(" "));
      display.print(WiFi.RSSI());
      display.print(F("dBm"));
      row += 8;
      // Uptime + Ping
      display.setCursor(0, row);
      display.print(F("Up:"));
      display.print(formatUptime(millis()));
      display.print(F(" Ping:"));
      if (pingMs >= 0) {
        display.print(pingMs);
        display.print(F("ms"));
      } else {
        display.print(F("--"));
      }
    } else if (displayMode == 1) {
      // Rezim 1: IP a GW na samostatnych radcich
      display.setCursor(0, row);
      display.print(F("IP:"));
      display.print(WiFi.localIP().toString());
      row += 8;
      display.setCursor(0, row);
      display.print(F("GW:"));
      display.print(WiFi.gatewayIP().toString());
    } else {
      // Rezim 2: Uptime + Ping na jednom radku, RSSI na druhem
      display.setCursor(0, row);
      display.print(F("Up:"));
      display.print(formatUptime(millis()));
      display.print(F(" Ping:"));
      if (pingMs >= 0) {
        display.print(pingMs);
        display.print(F("ms"));
      } else {
        display.print(F("--"));
      }
      row += 8;
      display.setCursor(0, row);
      display.print(F("RSSI:"));
      display.print(WiFi.RSSI());
      display.print(F("dBm"));
    }
  }

  display.display();
}

void setup() {
  Serial.begin(115200);

  // Inicializace OLED
  Wire.begin(OLED_SDA, OLED_SCL);
  if (!display.begin(OLED_ADDR)) {
    Serial.println(F("OLED not found!"));
  } else {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    display.setCursor(0, 0);
    display.print(F("Starting..."));
    display.display();
  }

  // Inicializace enkoderu (CLK, DT = otacky rezim, SW = kratky prepinac / dlouhy config)
  pinMode(ENC_CLK, INPUT_PULLUP);
  pinMode(ENC_DT, INPUT_PULLUP);
  pinMode(ENC_SW, INPUT_PULLUP);
  lastSwState = digitalRead(ENC_SW);
  lastEncState = (digitalRead(ENC_CLK) << 1) | digitalRead(ENC_DT);

  // WiFi - reset on every boot, always config portal (no saved credentials)
  wm.resetSettings();
  display.clearDisplay();
  display.setCursor(0, 0);
  display.print(F("Go to Server State"));
  display.setCursor(0, 12);
  display.print(F("192.168.4.1"));
  display.display();

  wm.setAPCallback(configModeCallback);
  wm.setShowPassword(true);  // zobrazit ulozene heslo ve formulari
  wm.setConfigPortalTimeout(180);
  if (!wm.autoConnect("Server State")) {
    Serial.println(F("Config portal timeout - restart"));
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print(F("Timeout. Restart."));
    display.display();
    delay(3000);
    ESP.restart();
  }

  display.clearDisplay();
  display.setCursor(0, 0);
  display.print(F("Connected!"));
  display.display();

  // Cekat na stabilni pripojeni
  int waitCount = 0;
  while (WiFi.status() != WL_CONNECTED && waitCount < 50) {
    delay(100);
    waitCount++;
  }

  // Naplnit historii prvnim vzorkem
  for (int i = 0; i < RSSI_SAMPLES; i++) {
    rssiHistory[i] = RSSI_MIN;
  }
  addRssiSample(WiFi.RSSI());
  lastRssiSample = millis();
  lastPing = millis();

  // Servo - pripojit na D8 (signal), napajeni z externi baterky
  servo.attach(SERVO_PIN);
  servo.write(0);  // vychozi pozice pri startu
  servoAngle = 0;
}

void loop() {
  unsigned long now = millis();

  // Enkoder - otacky = prepnuti rezimu displeje (0,1,2)
  int clk = digitalRead(ENC_CLK);
  int dt = digitalRead(ENC_DT);
  int encState = (clk << 1) | dt;
  if (lastEncState >= 0 && encState != lastEncState) {
    // Kvadratura: CW = 00->10->11->01->00, CCW = 00->01->11->10->00
    bool cw = (lastEncState == 0 && encState == 2) || (lastEncState == 2 && encState == 3) ||
              (lastEncState == 3 && encState == 1) || (lastEncState == 1 && encState == 0);
    bool ccw = (lastEncState == 0 && encState == 1) || (lastEncState == 1 && encState == 3) ||
               (lastEncState == 3 && encState == 2) || (lastEncState == 2 && encState == 0);
    if (cw) displayMode = (displayMode + 1) % 3;
    else if (ccw) displayMode = (displayMode + 2) % 3;
  }
  lastEncState = encState;

  // Enkoder SW - kratky stisk = prepnuti rezimu, dlouhy podrz = odpoj a nova WiFi
  bool swState = digitalRead(ENC_SW);
  if (swState == LOW && lastSwState == HIGH) {
    swPressStart = now;
  }
  if (swState == HIGH && lastSwState == LOW) {
    unsigned long duration = now - swPressStart;
    if (duration >= LONG_PRESS_MS) {
      startConfigPortalRequested = true;
    } else if (duration > 100) {
      displayMode = (displayMode + 1) % 3;
    }
  }
  lastSwState = swState;

  // Dlouhy stisk - odpoj a spust config portal pro novou WiFi
  if (startConfigPortalRequested) {
    startConfigPortalRequested = false;
    resetOnDisconnect();
    if (servo.attached()) servo.write(0);
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print(F("Disconnecting..."));
    display.setCursor(0, 12);
    display.print(F("Hold 2s = new WiFi"));
    display.display();
    WiFi.disconnect(true);
    delay(500);
    wm.resetSettings();
    if (!wm.startConfigPortal("Server State")) {
      display.clearDisplay();
      display.setCursor(0, 0);
      display.print(F("Timeout"));
      display.display();
      delay(2000);
    }
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print(F("Connecting..."));
    display.display();
    int waitCount = 0;
    while (WiFi.status() != WL_CONNECTED && waitCount < 100) {
      delay(100);
      waitCount++;
    }
    lastRssiSample = millis();
    lastPing = millis();
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    resetOnDisconnect();
    if (servo.attached()) servo.write(0);  // slabý signál = 0°
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print(F("Disconnected"));
    display.setCursor(0, 12);
    display.print(F("Go to Server State"));
    display.setCursor(0, 28);
    display.print(F("192.168.4.1"));
    display.display();
    WiFi.disconnect(true);
    wm.resetSettings();
    if (!wm.startConfigPortal("Server State")) {
      display.clearDisplay();
      display.setCursor(0, 0);
      display.print(F("Timeout"));
      display.display();
      delay(2000);
    }
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print(F("Connecting..."));
    display.display();
    int waitCount = 0;
    while (WiFi.status() != WL_CONNECTED && waitCount < 100) {
      delay(100);
      waitCount++;
    }
    lastRssiSample = millis();
    lastPing = millis();
    return;
  }

  // Periodicky vzorek RSSI
  if (now - lastRssiSample >= RSSI_SAMPLE_MS) {
    addRssiSample(WiFi.RSSI());
    lastRssiSample = now;
  }

  // Periodicky ping
  if (now - lastPing >= PING_INTERVAL_MS) {
    measurePing();
    lastPing = now;
  }

  // Servo TEST - furt ze strany na stranu (0-180-0)
  static int servoPos = 0;
  static int servoDir = 1;
  servoPos += servoDir * 2;
  if (servoPos >= 180) { servoPos = 180; servoDir = -1; }
  if (servoPos <= 0)   { servoPos = 0;   servoDir = 1;  }
  servo.write(servoPos);

  drawDisplay();
  yield();
}
