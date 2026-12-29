# IoTStudio Arduino SDK 0.2.0

Designed for IoT Studio protocol 0.1 / iotstudio-lan-1 (Mohammad Shoaib). Zero-heap, zero-dependency library for typed telemetry, real hardware command routing over USB Serial and Local Wi-Fi, and rollover-safe disconnect watchdogs. 100% backward-compatible with v0.1.0. No third-party dependencies (`<Arduino.h>` only). Licensed under the MIT License.

## Installation
In Arduino Library Manager: search `IoTStudio` and install `0.2.0` (`0.1.0` stays available in the version dropdown). Or in Arduino IDE: Sketch > Include Library > Add .ZIP Library, select `IoTStudio-0.2.0.zip`.

Included examples (`File > Examples > IoTStudio`):
- `EasyUSBControl` — Arduino Uno/Nano/Mega USB Relay (D8) + PWM LED (D3) + HoldLast watchdog. Zero ArduinoJson, zero `secrets.h`.
- `EasyLocalWifi` — ESP32 & ESP8266/NodeMCU local Wi-Fi controller on port 8080, UDP discovery on port 38443, simple `PAIRING_CODE` Bearer auth, HoldLast watchdog. Zero ArduinoJson, zero PEM certificates.
- Legacy v0.1.0 examples preserved: `TelemetryDemo`, `TypedTelemetry`, `LocalWifi`, `USBControl`.

## API
Include `<IoTStudio.h>`; types are in namespace `iotstudio`.

### Telemetry (v0.1.0 compatible)
- `Channel { id, Kind::Number/Boolean/Text, unit }`: immutable declaration array, optional unit (`nullptr`).
- `Telemetry(Print& output, const char* deviceId, const char* name, const Channel* channels, uint8_t count)`: metadata pointers must stay valid and unchanged. One caller; no concurrent writers or ISR use.
- `valid()`: validates metadata without writing.
- `manifest()`: sends a manifest (required before `send()`). Repeat roughly every 5 seconds for discovery.
- `Reading::number(double)`, `Reading::boolean(bool)`, `Reading::text(const char*)`: construct typed values.
- `send(const Reading* readings, uint8_t count)`: emits a sequenced telemetry frame.
- `sequence()`: returns the current 32-bit sequence count.

### Command Routing (v0.2.0 — USB & Wi-Fi)
- `OutputSpec { id, label, Kind::Boolean/Number/Text, minValue, maxValue }`: declares logical controllable outputs (never raw GPIO pin numbers).
- `CommandValue`: `.kind()`, `.asBool()`, `.asNumber()`, `.asText()`.
- `CommandCallback`: `bool (*)(const char* target, const CommandValue& value, void* context)` — return `true` only after hardware state updates.
- `CommandRouter(const char* deviceId, const OutputSpec* outputs, uint8_t count, CommandCallback callback, void* context = nullptr)`:
  - `setAuthToken(const char* token)`: optional PIN/token; unset = Direct USB auto-authorize.
  - `isAuthorized()` / `revokeAuth()`
  - `attachWatchdog(Watchdog* watchdog)`
  - `emitControlReady(Print& out)` / `writeOutputsJson(Print& out)`
  - `poll(Stream& stream, Print& out)` / `poll(Stream& serial)` — non-blocking USB reader; handles `ping` (replies `pong`), `control_auth`, and `command`.
  - `handleJson(const char* json, char* outBuf, size_t outSize)` — Wi-Fi HTTP/WebSocket command handler.

### Watchdog & Disconnect Policy (v0.2.0)
- `DisconnectMode::HoldLast` (default): keeps current outputs & lets local automation run if disconnected or idle.
- `DisconnectMode::SafeOff` (opt-in): invokes `SafeStateCallback` once when no `command` or `ping` heartbeat arrives within `timeoutMs`.
- `Watchdog(uint32_t timeoutMs, SafeStateCallback onTimeout, DisconnectMode mode = DisconnectMode::HoldLast, void* context = nullptr)`: `begin()`, `feed()`, `tick()`, `isConnected()`, `tripped()`, `mode()`, `setMode()`, `setTimeout()`.

## Limits
Up to 8 telemetry channels and 16 controllable outputs. Max incoming command line 320 bytes. Printable ASCII metadata/text; IDs up to 64 chars, names 80, output labels 64, units 16, telemetry text 128, command text 64. Numeric telemetry within ±1e9 (3 decimal places). Zero heap allocation in the core library. Keep `PAIRING_CODE` private before sharing sketches.

## AI integration
Attach this README and `src/IoTStudio.h` to your AI assistant. Ask for a sketch using only these exact classes and methods (`Telemetry`, `CommandRouter`, `OutputSpec`, `CommandValue`, `Watchdog`, `DisconnectMode`). Do not invent methods. Test with onboard LED / low-voltage indicators first before connecting high-power loads.
