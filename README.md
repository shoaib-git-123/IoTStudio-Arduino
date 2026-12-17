# IoTStudio Arduino SDK 0.1.0 — development preview
Designed for IoT Studio draft protocol 0.1 (Mohammad Shoaib). Read-only telemetry; no physical commands, networking or authentication. Host C++ tests passed; Arduino core compilation and hardware tests are pending. No third-party dependencies. Not yet published in Arduino Library Manager; licensing for public redistribution remains to be selected by the project owner.

## Installation
In Arduino IDE: Sketch > Include Library > Add .ZIP Library, select IoTStudio-0.1.0.zip. File > Examples > IoTStudio > TelemetryDemo or TypedTelemetry. Select your installed board core and click Verify. Hardware is not needed for Verify. For later bench testing use only a USB-connected board, no external wiring, and close the Serial Monitor before opening IoT Studio. Set USB Serial to 9600 baud, add a session and select the board's port. Inspect for declared firmware identity and live simulated readings.

## API
Include `<IoTStudio.h>`; types are in namespace `iotstudio`.
- `Channel { id, Kind::Number/Boolean/Text, unit }`: immutable declaration array, optional unit (`nullptr`).
- `Telemetry(Print& output, const char* deviceId, const char* name, const Channel* channels, uint8_t count)`: metadata pointers must stay valid and unchanged; use global/static declarations. One caller, no concurrent writers or interrupt use.
- `valid()`: validates metadata without writing.
- `manifest()`: sends a manifest, required before `send()`. Repeat approximately every five seconds to support discovery. A leading LF resynchronizes after a partial write; the receiver ignores an empty line.
- `Reading::number(double)`, `Reading::boolean(bool)`, `Reading::text(const char*)`: construct typed values. Text pointer must stay valid through `send()`.
- `send(const Reading* readings, uint8_t count)`: full sample in declaration order; validates all fields before writing and emits a sequenced telemetry frame. Returns false for invalid input or detected write failure. True does not guarantee receiver delivery. After a write failure, resend the manifest before further telemetry. If using serial, write exclusively through this encoder (avoid interleaving log lines).

## Limits
8 channels (SDK-specific; app supports 64), printable ASCII metadata/text, IDs up to 64 chars, names 80, units 16, values 128 chars; quotes and backslashes escaped. Finite numeric values within ±1e9, rounded to three decimal places subject to board floating-point precision. No allocation by the library; Arduino output implementation may allocate. 32-bit sequence wraps naturally. All supported packets fit the application 8192-byte limit. `architectures=*` describes the generic API, not verified board support. This SDK does not open serial ports itself; the examples call `Serial.begin(9600)`.

## AI integration
Attach this README, `IoTStudio.h`, and the protocol guide/schema to your AI assistant. Ask for a draft using these exact declarations and functions; do not invent methods. Use simulated data first. Do not use this read-only library for hardware output control.
