// IoT Studio SDK v0.2.0 — Easy Local Wi-Fi (ESP32 + ESP8266/NodeMCU)
// ZERO ArduinoJson, ZERO manual PEM certs! Uses IoTStudio CommandRouter + Watchdog.
// Keep pairing PIN private before sharing your sketch.

#include <IoTStudio.h>
#include <WiFiUdp.h>

#ifdef ESP8266
  #include <ESP8266WiFi.h>
  #include <ESP8266WebServer.h>
  ESP8266WebServer server(8080);
#elif defined(ESP32)
  #include <WiFi.h>
  #include <WebServer.h>
  WebServer server(8080);
#else
  #error Select an ESP32 or ESP8266 / NodeMCU board
#endif

using namespace iotstudio;

// ---------------- 1. EASY USER SETTINGS ----------------
const char* WIFI_SSID     = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* PAIRING_CODE  = "123456";  // Change this to your own PIN/token

const uint16_t HTTP_PORT      = 8080;
const uint16_t DISCOVERY_PORT = 38443;

// Pins (adjust for your board; NodeMCU D8 = GPIO15, D3 = GPIO0, LED_BUILTIN = active-low)
#ifdef ESP8266
  const int RELAY_PIN = 15;  // D8 on NodeMCU
  const int LED_PIN   = 0;   // D3 on NodeMCU
#else
  const int RELAY_PIN = 26;
  const int LED_PIN   = 2;   // Built-in LED on many ESP32 dev boards
#endif

// ---------------- 2. DECLARE CHANNELS & OUTPUTS ----------------
const OutputSpec outputs[] = {
  {"relay", "Main Relay", Kind::Boolean, 0, 1},
  {"led",   "Dimmer LED", Kind::Number,  0, 255},
};

bool relayState = false;
int32_t ledBrightness = 0;
char deviceId[32] = "esp-iot-01";
WiFiUDP discoveryUdp;

bool onCommand(const char* target, const CommandValue& value, void*) {
  if (strcmp(target, "relay") == 0) {
    relayState = value.asBool();
    digitalWrite(RELAY_PIN, relayState ? HIGH : LOW);
    return true;
  }
  if (strcmp(target, "led") == 0) {
    ledBrightness = value.asNumber();
    analogWrite(LED_PIN, ledBrightness);
    return true;
  }
  return false;
}

void onSafeState(void*) {
  relayState = false;
  ledBrightness = 0;
  digitalWrite(RELAY_PIN, LOW);
  analogWrite(LED_PIN, 0);
}

CommandRouter router(deviceId, outputs, 2, onCommand);

// Default: HoldLast -> outputs stay as set even if app closes/disconnects.
// Change to DisconnectMode::SafeOff for motors/heaters that must turn OFF on lost heartbeat.
Watchdog watchdog(15000, onSafeState, DisconnectMode::HoldLast);

// Helper to write into a fixed char buffer using Arduino Print interface
class BufWriter : public Print {
 public:
  BufWriter(char* b, size_t cap) : b_(b), cap_(cap), pos_(0) {
    if (cap_ > 0) b_[0] = '\0';
  }
  size_t write(uint8_t c) override {
    if (pos_ + 1 >= cap_) return 0;
    b_[pos_++] = static_cast<char>(c);
    b_[pos_] = '\0';
    return 1;
  }
  size_t length() const { return pos_; }
 private:
  char* b_;
  size_t cap_;
  size_t pos_;
};

// Constant-time pairing code check against "Authorization: Bearer <PAIRING_CODE>"
bool checkAuth() {
  if (!server.hasHeader("Authorization")) return false;
  String hdr = server.header("Authorization");
  String expected = String("Bearer ") + PAIRING_CODE;
  if (hdr.length() != expected.length()) return false;
  unsigned char diff = 0;
  for (size_t i = 0; i < expected.length(); ++i) {
    diff |= static_cast<unsigned char>(hdr[i] ^ expected[i]);
  }
  return diff == 0;
}

void handleStatus() {
  if (!checkAuth()) {
    server.send(401, "application/json", "{\"error\":\"unauthorized\"}");
    return;
  }
  watchdog.feed();

  char outsJson[256];
  BufWriter ob(outsJson, sizeof(outsJson));
  router.writeOutputsJson(ob);

  char body[640];
  snprintf(body, sizeof(body),
           "{\"protocol\":\"iotstudio-lan-1\","
           "\"manifest\":{\"type\":\"manifest\",\"protocol_version\":\"0.1\",\"device_id\":\"%s\",\"name\":\"ESP Wi-Fi Controller\","
           "\"channels\":[{\"id\":\"uptime\",\"type\":\"number\",\"unit\":\"s\"},{\"id\":\"relay\",\"type\":\"boolean\"},{\"id\":\"led\",\"type\":\"number\"}]},"
           "\"telemetry\":{\"type\":\"telemetry\",\"device_id\":\"%s\",\"data\":{\"uptime\":%lu,\"relay\":%s,\"led\":%ld}},"
           "\"outputs\":%s}",
           deviceId, deviceId,
           static_cast<unsigned long>(millis() / 1000),
           relayState ? "true" : "false",
           static_cast<long>(ledBrightness),
           outsJson);

  server.send(200, "application/json", body);
}

void handleCommand() {
  if (!checkAuth()) {
    server.send(401, "application/json", "{\"error\":\"unauthorized\"}");
    return;
  }
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"missing body\"}");
    return;
  }
  String req = server.arg("plain");
  char resp[256];
  if (router.handleJson(req.c_str(), resp, sizeof(resp))) {
    server.send(200, "application/json", resp);
  } else {
    server.send(400, "application/json", "{\"error\":\"rejected\"}");
  }
}

void handleDiscovery() {
  static unsigned long last = 0;
  int n = discoveryUdp.parsePacket();
  if (n <= 0) return;
  char query[64];
  int got = discoveryUdp.read(query, sizeof(query) - 1);
  while (discoveryUdp.available()) discoveryUdp.read();
  const char prefix[] = "iotstudio-discover-v1 ";
  const size_t plen = sizeof(prefix) - 1;
  if (n != static_cast<int>(plen + 32) || got != n || memcmp(query, prefix, plen) != 0 || millis() - last < 100) return;

  IPAddress peer = discoveryUdp.remoteIP();
  if (!(peer[0] == 10 || (peer[0] == 172 && peer[1] >= 16 && peer[1] <= 31) || (peer[0] == 192 && peer[1] == 168))) return;

  if (discoveryUdp.beginPacket(peer, discoveryUdp.remotePort())) {
    discoveryUdp.print("iotstudio-discovery-v1 ");
    discoveryUdp.write(reinterpret_cast<const uint8_t*>(query + plen), 32);
    discoveryUdp.print(" ");
    discoveryUdp.print(HTTP_PORT);
    discoveryUdp.endPacket();
    last = millis();
  }
}

void setup() {
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  onSafeState(nullptr);

  Serial.begin(115200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
  }

  String mac = WiFi.macAddress();
  mac.replace(":", "");
  snprintf(deviceId, sizeof(deviceId), "esp-%s", mac.c_str());

  // Authorization is checked at HTTP Bearer header level (PAIRING_CODE),
  // so router accepts verified requests directly.
  router.attachWatchdog(&watchdog);
  watchdog.begin();

  const char* headerKeys[] = {"Authorization"};
  server.collectHeaders(headerKeys, 1);
  server.on("/v1/status", HTTP_GET, handleStatus);
  server.on("/v1/command", HTTP_POST, handleCommand);
  server.begin();
  discoveryUdp.begin(DISCOVERY_PORT);

  Serial.println();
  Serial.print("IoT Studio Ready! IP: ");
  Serial.print(WiFi.localIP());
  Serial.print(" Port: ");
  Serial.println(HTTP_PORT);
  Serial.print("Device ID: ");
  Serial.println(deviceId);
}

void loop() {
  server.handleClient();
  watchdog.tick();
  if (WiFi.status() == WL_CONNECTED) {
    handleDiscovery();
  }
}
