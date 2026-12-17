#ifndef IOTSTUDIO_H
#define IOTSTUDIO_H
#include <Arduino.h>
namespace iotstudio {
constexpr uint8_t MaxChannels = 8;
enum class Kind : uint8_t { Number, Boolean, Text };
struct Channel { const char* id; Kind kind; const char* unit; };
class Reading {
 public:
  static Reading number(double value);
  static Reading boolean(bool value);
  static Reading text(const char* value);
 private:
  explicit Reading(Kind kind) : kind_(kind), value_() {}
  Kind kind_;
  union Value { double number; bool boolean; const char* text; Value():number(0){} } value_;
  friend class Telemetry;
};
// Metadata and text pointers must remain valid during use; metadata must not change.
// No heap allocations. Use a single caller, not an ISR or concurrent writers.
class Telemetry {
 public:
  Telemetry(Print& output, const char* deviceId, const char* name,
            const Channel* channels, uint8_t count);
  bool valid() const;
  bool manifest();
  // One value for each declared channel, in declaration order.
  // Returns false on invalid input or a detected write failure; never a delivery ACK.
  bool send(const Reading* readings, uint8_t count);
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
}
#endif
