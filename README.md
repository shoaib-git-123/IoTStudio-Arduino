IoTStudio Arduino SDK 0.2.0
​Designed for IoT Studio protocol 0.1 / iotstudio-lan-1 (Mohammad Shoaib). Zero-heap, zero-dependency library for typed telemetry, real hardware command routing over both USB Serial and Local Wi-Fi, and rollover-safe disconnect watchdogs.
​100% backward-compatible with v0.1.0 read-only Telemetry sketches.
​Zero third-party dependencies (<Arduino.h> only — no ArduinoJson, no String heap allocation in the core library, no manual PEM certificate setup required for Easy Local Wi-Fi).
​Verified: Host C++17 unit tests passed (g++ -Wall -Wextra -Werror, including 32-bit millis() rollover, HoldLast / SafeOff, ping/pong, bounds checks, and RGB text commands). Arduino Uno hardware smoke test verified manifest, control_ready, telemetry, relay ON/OFF, and LED PWM control.
​License: MIT License.
​Installation
​Arduino Library Manager: Search IoTStudio and install version 0.2.0 (older 0.1.0 remains available in the version dropdown).
​Manual ZIP: In Arduino IDE → Sketch → Include Library → Add .ZIP Library, select IoTStudio-0.2.0.zip.
​Included Examples (File → Examples → IoTStudio)
​1. EasyUSBControl — Arduino Uno / Nano / Mega USB Relay (D8) + PWM LED (D3) + DisconnectMode::HoldLast watchdog. Zero ArduinoJson, zero secrets.h.
​2. EasyLocalWifi — ESP32 & ESP8266/NodeMCU local Wi-Fi controller on port 8080, UDP discovery on port 38443, simple PAIRING_CODE Bearer auth, HoldLast watchdog. Zero ArduinoJson, zero PEM certificates.
​3. Legacy v0.1.0 examples preserved: TelemetryDemo, TypedTelemetry, LocalWifi, USBControl.
​API (#include <IoTStudio.h>, namespace iotstudio)
​1. Telemetry (v0.1.0 Compatible)
​Channel { id, Kind::Number/Boolean/Text, unit }: immutable declaration array; unit is optional (nullptr).
​Telemetry(Print& output, const char* deviceId, const char* name, const Channel* channels, uint8_t count): metadata pointers must stay valid and unchanged (use global/static declarations). One caller; no concurrent writers or ISR use.
​valid(): validates metadata without writing.
​manifest(): emits a manifest frame (required before send()). Repeat roughly every 5 seconds for discovery and clean 9600-baud headroom. Leading LF resynchronizes after a partial write.
​Reading::number(double), Reading::boolean(bool), Reading::text(const char*): construct typed readings.
​send(const Reading* readings, uint8_t count): validates all fields in declaration order and emits a sequenced telemetry frame. Returns false on invalid input or write failure.
​sequence(): returns the current 32-bit telemetry sequence count.
​2. Command Routing (v0.2.0 — USB & Wi-Fi)
​OutputSpec { id, label, Kind::Boolean/Number/Text, minValue, maxValue }: declares logical controllable outputs (never raw GPIO pin numbers).
​Kind::Boolean — Relays, LEDs, switches (true / false).
​Kind::Number — Signed integer ranges (minValue..maxValue, e.g., PWM 0..255, servo 0..180).
​Kind::Text — RGB hex ("#RRGGBB") or mode strings ("auto", "manual").
​CommandValue: passed to your callback with .kind(), .asBool(), .asNumber(), .asText().
​CommandCallback: bool (*)(const char* target, const CommandValue& value, void* context) — return true only after hardware state updates successfully (so the app never receives a fake ack).
​CommandRouter(const char* deviceId, const OutputSpec* outputs, uint8_t count, CommandCallback callback, void* context = nullptr):
​setAuthToken(const char* token): optional PIN/token. When unset (nullptr), Direct USB mode auto-authorizes commands. When set, validates control_auth using constant-time compare.
​isAuthorized() / revokeAuth(): inspect or reset authorization state.
​attachWatchdog(Watchdog* watchdog): valid command and ping frames automatically feed the watchdog.
​emitControlReady(Print& out): sends {"type":"control_ready","device_id":"...","outputs":[...]}\n.
​writeOutputsJson(Print& out): writes only the JSON outputs array (for HTTP /v1/status).
​poll(Stream& stream, Print& out) / poll(Stream& serial): non-blocking USB serial line reader; handles ping (replies {"type":"pong","device_id":"..."}), control_auth, and command, and recovers from oversized garbage lines.
​handleJson(const char* json, char* outBuf, size_t outSize) / handleJson(const char* json, Print& out): handles a single JSON command string (for Wi-Fi HTTP/WebSocket handlers) with zero heap allocation.
​3. Connection Watchdog & Disconnect Policy (v0.2.0)
​DisconnectMode::HoldLast (default): keeps current output states and lets local automation continue running even if the app disconnects or stays idle.
​DisconnectMode::SafeOff (opt-in): invokes SafeStateCallback once when no command or ping heartbeat arrives within timeoutMs.
​Watchdog(uint32_t timeoutMs, SafeStateCallback onTimeout, DisconnectMode mode = DisconnectMode::HoldLast, void* context = nullptr):
​begin(), feed(), tick() (32-bit millis() rollover-safe).
​isConnected(), tripped(), mode(), setMode(DisconnectMode), setTimeout(uint32_t).
​Limits
​Up to 8 telemetry channels (MaxChannels) and 16 controllable outputs (MaxOutputs).
​Max incoming command line length: 320 bytes (MaxCommandLine).
​Printable ASCII metadata/text; IDs up to 64 chars, names 80, output labels 64, units 16, telemetry text values 128, command text values 64.
​Finite numeric telemetry within ±1e9 (rounded to 3 decimal places).
​Core library performs zero heap allocation (<Arduino.h> only). architectures=* describes the generic C++ API; check pin numbers and logic levels for your specific board.
​Keep PAIRING_CODE / tokens private before sharing sketches publicly.
​AI Integration
​Attach this README.md and src/IoTStudio.h to your AI assistant. Ask it to write a sketch using only these exact classes and methods (Telemetry, CommandRouter, OutputSpec, CommandValue, Watchdog, DisconnectMode)—do not invent methods or add ArduinoJson unless needed by your networking stack. Test with onboard LED / low-voltage indicators first before connecting high-power loads.
