#ifndef IOTSTUDIO_H
#define IOTSTUDIO_H

#include <Arduino.h>

namespace iotstudio {

constexpr uint8_t MaxChannels = 8;
constexpr uint8_t MaxOutputs = 16;
constexpr uint16_t MaxCommandLine = 320;

enum class Kind : uint8_t { Number, Boolean, Text };

// Policy for Watchdog when the IoT Studio app disconnects (heartbeat lost).
enum class DisconnectMode : uint8_t {
  HoldLast,  // Default: keep current outputs & let local automation continue running.
  SafeOff    // Safety mode: invoke SafeStateCallback once on true disconnect.
};

struct Channel {
  const char* id;
  Kind kind;
  const char* unit;
};

class Reading {
 public:
  static Reading number(double value);
  static Reading boolean(bool value);
  static Reading text(const char* value);
 private:
  explicit Reading(Kind kind) : kind_(kind), value_() {}
  Kind kind_;
  union Value {
    double number;
    bool boolean;
    const char* text;
    Value() : number(0) {}
  } value_;
  friend class Telemetry;
};

// Metadata and text pointers must remain valid during use; metadata must not change.
// No heap allocations. Use a single caller, not an ISR or concurrent writers.
// 100% backward-compatible with IoT Studio SDK v0.1.0.
class Telemetry {
 public:
  Telemetry(Print& output, const char* deviceId, const char* name,
            const Channel* channels, uint8_t count);
  bool valid() const;
  bool manifest();
  bool send(const Reading* readings, uint8_t count);
  uint32_t sequence() const { return sequence_; }
 private:
  Print& out_;
  const char* id_;
  const char* name_;
  const Channel* channels_;
  uint8_t count_;
  uint32_t sequence_;
  bool writeOk_;
  bool ready_;
  void literal(const char* s);
  void byte(char c);
  void quoted(const char* s);
  void unsignedValue(uint32_t value);
  void decimal(double value);
  bool finish();
};

// ---------------- v0.2.0 Control & Watchdog API ----------------

struct OutputSpec {
  const char* id;     // Logical output ID (e.g. "led", "relay", "fan"), never a raw pin number.
  const char* label;  // Human-readable label shown in IoT Studio dashboard.
  Kind kind;          // Boolean, Number, or Text (e.g. RGB "#RRGGBB" or mode string).
  int32_t minValue;   // Used when kind == Kind::Number.
  int32_t maxValue;   // Used when kind == Kind::Number.
};

class CommandValue {
 public:
  CommandValue() : kind_(Kind::Boolean), boolVal_(false), numVal_(0), textVal_("") {}
  static CommandValue boolean(bool v);
  static CommandValue number(int32_t v);
  static CommandValue text(const char* v);

  Kind kind() const { return kind_; }
  bool asBool() const { return boolVal_; }
  int32_t asNumber() const { return numVal_; }
  const char* asText() const { return textVal_ ? textVal_ : ""; }

 private:
  Kind kind_;
  bool boolVal_;
  int32_t numVal_;
  const char* textVal_;
};

// Return true ONLY after the hardware state has been updated successfully.
using CommandCallback = bool (*)(const char* target, const CommandValue& value, void* context);
using SafeStateCallback = void (*)(void* context);

// Rollover-safe connection watchdog (safe across 49.7-day millis() wraparound).
// Only trips when no `command` or `ping` heartbeat arrives within `timeoutMs`.
class Watchdog {
 public:
  Watchdog(uint32_t timeoutMs,
           SafeStateCallback onTimeout,
           DisconnectMode mode = DisconnectMode::HoldLast,
           void* context = nullptr);
  void begin();
  void feed();
  // Returns true if the watchdog just tripped on disconnect.
  bool tick();
  bool tripped() const { return tripped_; }
  bool isConnected() const { return started_ && !tripped_; }
  DisconnectMode mode() const { return mode_; }
  void setMode(DisconnectMode mode);
  void setTimeout(uint32_t timeoutMs);
 private:
  uint32_t timeoutMs_;
  SafeStateCallback onTimeout_;
  DisconnectMode mode_;
  void* context_;
  uint32_t lastActivityMs_;
  bool started_;
  bool tripped_;
};

// Zero-heap, zero-dependency JSON command router for BOTH USB Serial and Wi-Fi HTTP.
class CommandRouter {
 public:
  CommandRouter(const char* deviceId,
                const OutputSpec* outputs,
                uint8_t count,
                CommandCallback callback,
                void* context = nullptr);

  bool valid() const;

  // Optional: set a pairing token or classroom PIN.
  // If unset (default nullptr), trusted direct mode auto-authorizes commands.
  void setAuthToken(const char* token);
  bool isAuthorized() const;
  void revokeAuth();

  // Optional: attach a watchdog so every valid `command` or `ping` feeds it.
  void attachWatchdog(Watchdog* watchdog);

  bool emitControlReady(Print& out) const;
  bool writeOutputsJson(Print& out) const;

  // USB Serial convenience: non-blocking line reader.
  // Handles `ping` (replies `{"type":"pong"}\n`), `control_auth`, and `command`.
  bool poll(Stream& stream, Print& out);
  bool poll(Stream& serial) { return poll(serial, serial); }

  // Wi-Fi / HTTP convenience.
  bool handleJson(const char* json, char* outBuf, size_t outSize);
  bool handleJson(const char* json, Print& out);

 private:
  const char* id_;
  const OutputSpec* outputs_;
  uint8_t count_;
  CommandCallback callback_;
  void* context_;
  const char* token_;
  bool authorized_;
  Watchdog* watchdog_;
  char line_[MaxCommandLine];
  uint16_t lineLen_;
  bool dropping_;
  const OutputSpec* findOutput(const char* target) const;
  bool constantTimeEquals(const char* a, const char* b) const;
};

}  // namespace iotstudio

#endif
