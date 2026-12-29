// IoT Studio SDK v0.2.0 — Easy USB Relay + LED + Smart Disconnect Policy
// ZERO ArduinoJson, ZERO secrets.h!
#include <IoTStudio.h>

using namespace iotstudio;

const int RELAY_PIN = 8;
const int LED_PIN = 3;

const Channel channels[] = {
  {"uptime", Kind::Number, "s"},
  {"relay",  Kind::Boolean, nullptr},
  {"led",    Kind::Number, nullptr},
};

const OutputSpec outputs[] = {
  {"relay", "Main Relay", Kind::Boolean, 0, 1},
  {"led",   "Dimmer LED", Kind::Number,  0, 255},
};

bool relayState = false;
int32_t ledBrightness = 0;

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

Telemetry telemetry(Serial, "uno-starter-01", "Uno Relay & LED", channels, 3);
CommandRouter router("uno-starter-01", outputs, 2, onCommand);

// Default: DisconnectMode::HoldLast -> outputs STAY in their current state & local
// automation keeps running even if app disconnects or stays idle.
// To auto-turn OFF outputs on TRUE disconnect (heartbeat lost for 15s), change to DisconnectMode::SafeOff.
Watchdog watchdog(15000, onSafeState, DisconnectMode::HoldLast);

unsigned long lastTelemetry = 0;
unsigned long lastManifest = 0;

void setup() {
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  onSafeState(nullptr);

  Serial.begin(9600);
  router.attachWatchdog(&watchdog);
  watchdog.begin();

  telemetry.manifest();
  router.emitControlReady(Serial);
  lastManifest = millis();
}

void loop() {
  router.poll(Serial);
  watchdog.tick();

  unsigned long now = millis();

  // Send manifest + control_ready only every 5s (keeps 9600 baud super responsive!)
  if (now - lastManifest >= 5000) {
    lastManifest = now;
    telemetry.manifest();
    router.emitControlReady(Serial);
  }

  // Send lightweight telemetry every 1s
  if (now - lastTelemetry >= 1000) {
    lastTelemetry = now;
    const Reading readings[] = {
      Reading::number(now / 1000.0),
      Reading::boolean(relayState),
      Reading::number(ledBrightness),
    };
    telemetry.send(readings, 3);
  }
}
