#include "IoTStudio.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>

namespace iotstudio {

namespace {

bool letter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool digit(char c) {
  return c >= '0' && c <= '9';
}

bool identifier(const char* s, bool device) {
  if (!s || !(letter(*s) || (device ? digit(*s) : *s == '_'))) return false;
  for (size_t i = 0; s[i]; ++i) {
    char c = s[i];
    if (i >= 64 || !(letter(c) || digit(c) || c == '_' || c == '.' || c == '-')) return false;
  }
  return true;
}

bool printable(const char* s, size_t limit, bool nonblank = false) {
  if (!s) return false;
  bool content = false;
  for (size_t i = 0; s[i]; ++i) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (i >= limit || c < 32 || c > 126) return false;
    if (c != ' ') content = true;
  }
  return !nonblank || content;
}

bool reserved(const char* s) {
  const char* keys[] = {"type", "device_id", "seq", "timestamp", "protocol_version",
                        "__proto__", "constructor", "prototype"};
  for (auto key : keys) {
    if (!strcmp(s, key)) return true;
  }
  return false;
}

const char* kindName(Kind k) {
  switch (k) {
    case Kind::Number: return "number";
    case Kind::Boolean: return "boolean";
    case Kind::Text: return "string";
  }
  return nullptr;
}

class BufferPrint : public Print {
 public:
  BufferPrint(char* buf, size_t cap) : buf_(buf), cap_(cap), pos_(0), ok_(cap > 0) {
    if (buf_ && cap_ > 0) buf_[0] = '\0';
  }
  size_t write(uint8_t c) override {
    if (!ok_ || pos_ + 1 >= cap_) {
      ok_ = false;
      return 0;
    }
    buf_[pos_++] = static_cast<char>(c);
    buf_[pos_] = '\0';
    return 1;
  }
  bool ok() const { return ok_; }
 private:
  char* buf_;
  size_t cap_;
  size_t pos_;
  bool ok_;
};

void writeEscaped(Print& out, const char* s, bool& ok) {
  if (!ok) return;
  if (out.write('"') != 1) { ok = false; return; }
  while (*s && ok) {
    char c = *s++;
    if (c == '"' || c == '\\') {
      if (out.write('\\') != 1) { ok = false; return; }
    }
    if (out.write(static_cast<uint8_t>(c)) != 1) { ok = false; return; }
  }
  if (ok && out.write('"') != 1) ok = false;
}

void writeLiteral(Print& out, const char* s, bool& ok) {
  while (*s && ok) {
    if (out.write(static_cast<uint8_t>(*s++)) != 1) ok = false;
  }
}

void writeSigned(Print& out, int32_t value, bool& ok) {
  if (!ok) return;
  uint32_t mag;
  if (value < 0) {
    if (out.write('-') != 1) { ok = false; return; }
    mag = static_cast<uint32_t>(-(value + 1)) + 1u;
  } else {
    mag = static_cast<uint32_t>(value);
  }
  char buf[11];
  uint8_t i = 0;
  do {
    buf[i++] = static_cast<char>('0' + (mag % 10));
    mag /= 10;
  } while (mag);
  while (i && ok) {
    if (out.write(static_cast<uint8_t>(buf[--i])) != 1) ok = false;
  }
}

const char* skipWs(const char* p) {
  while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
  return p;
}

const char* findJsonKey(const char* json, const char* key) {
  if (!json || !key) return nullptr;
  const char* p = skipWs(json);
  if (*p != '{') return nullptr;
  ++p;
  size_t klen = strlen(key);
  while (*p) {
    p = skipWs(p);
    if (*p == '}') return nullptr;
    if (*p != '"') return nullptr;
    ++p;
    const char* keyStart = p;
    while (*p && *p != '"') {
      if (*p == '\\' && p[1]) ++p;
      ++p;
    }
    if (*p != '"') return nullptr;
    size_t len = static_cast<size_t>(p - keyStart);
    ++p;
    p = skipWs(p);
    if (*p != ':') return nullptr;
    ++p;
    p = skipWs(p);
    if (len == klen && strncmp(keyStart, key, klen) == 0) {
      return p;
    }
    if (*p == '"') {
      ++p;
      while (*p && *p != '"') {
        if (*p == '\\' && p[1]) ++p;
        ++p;
      }
      if (*p == '"') ++p;
    } else if (*p == '{' || *p == '[') {
      char open = *p, close = (open == '{') ? '}' : ']';
      int depth = 1;
      ++p;
      while (*p && depth > 0) {
        if (*p == '"') {
          ++p;
          while (*p && *p != '"') {
            if (*p == '\\' && p[1]) ++p;
            ++p;
          }
          if (*p == '"') ++p;
          continue;
        }
        if (*p == open) ++depth;
        else if (*p == close) --depth;
        ++p;
      }
    } else {
      while (*p && *p != ',' && *p != '}') ++p;
    }
    p = skipWs(p);
    if (*p == ',') ++p;
  }
  return nullptr;
}

bool readJsonString(const char* p, char* out, size_t cap) {
  if (!p || !out || cap == 0 || *p != '"') return false;
  ++p;
  size_t i = 0;
  while (*p && *p != '"') {
    char c = *p++;
    if (c == '\\') {
      if (!*p) return false;
      char esc = *p++;
      if (esc == '"' || esc == '\\' || esc == '/') c = esc;
      else return false;
    }
    if (static_cast<unsigned char>(c) < 32 || static_cast<unsigned char>(c) > 126) return false;
    if (i + 1 >= cap) return false;
    out[i++] = c;
  }
  if (*p != '"') return false;
  out[i] = '\0';
  return true;
}

bool readJsonBool(const char* p, bool& outVal) {
  if (!p) return false;
  if (strncmp(p, "true", 4) == 0) {
    char next = p[4];
    if (next == '\0' || next == ',' || next == '}' || next == ' ' || next == '\t' || next == '\r' || next == '\n') {
      outVal = true;
      return true;
    }
  }
  if (strncmp(p, "false", 5) == 0) {
    char next = p[5];
    if (next == '\0' || next == ',' || next == '}' || next == ' ' || next == '\t' || next == '\r' || next == '\n') {
      outVal = false;
      return true;
    }
  }
  return false;
}

bool readJsonInt(const char* p, int32_t& outVal) {
  if (!p || (!digit(*p) && *p != '-')) return false;
  char* end = nullptr;
  long v = strtol(p, &end, 10);
  if (end == p) return false;
  if (*end != '\0' && *end != ',' && *end != '}' && *end != ' ' && *end != '\t' && *end != '\r' && *end != '\n') {
    return false;
  }
  outVal = static_cast<int32_t>(v);
  return true;
}

}  // namespace

// ---------------- Telemetry (v0.1.0 compatible) ----------------

Reading Reading::number(double v) { Reading r(Kind::Number); r.value_.number = v; return r; }
Reading Reading::boolean(bool v) { Reading r(Kind::Boolean); r.value_.boolean = v; return r; }
Reading Reading::text(const char* v) { Reading r(Kind::Text); r.value_.text = v; return r; }

Telemetry::Telemetry(Print& out, const char* id, const char* name, const Channel* channels, uint8_t count)
    : out_(out), id_(id), name_(name), channels_(channels), count_(count),
      sequence_(0), writeOk_(true), ready_(false) {}

bool Telemetry::valid() const {
  if (!identifier(id_, true) || !printable(name_, 80, true) || !channels_ || count_ < 1 || count_ > MaxChannels) return false;
  for (uint8_t i = 0; i < count_; ++i) {
    const Channel& c = channels_[i];
    if (!identifier(c.id, false) || reserved(c.id) || !kindName(c.kind) || (c.unit && !printable(c.unit, 16))) return false;
    for (uint8_t j = 0; j < i; ++j) {
      if (!strcmp(c.id, channels_[j].id)) return false;
    }
  }
  return true;
}

void Telemetry::byte(char c) {
  if (writeOk_ && out_.write(static_cast<uint8_t>(c)) != 1) writeOk_ = false;
}

void Telemetry::literal(const char* s) {
  while (*s && writeOk_) byte(*s++);
}

void Telemetry::quoted(const char* s) {
  byte('"');
  while (*s && writeOk_) {
    if (*s == '"' || *s == '\\') byte('\\');
    byte(*s++);
  }
  byte('"');
}

void Telemetry::unsignedValue(uint32_t value) {
  char buffer[10];
  uint8_t i = 0;
  do {
    buffer[i++] = static_cast<char>('0' + value % 10);
    value /= 10;
  } while (value);
  while (i) byte(buffer[--i]);
}

void Telemetry::decimal(double v) {
  if (v < 0) { byte('-'); v = -v; }
  uint32_t whole = static_cast<uint32_t>(v);
  uint32_t fraction = static_cast<uint32_t>((v - double(whole)) * 1000.0 + 0.5);
  if (fraction >= 1000) { ++whole; fraction = 0; }
  unsignedValue(whole);
  byte('.');
  byte(static_cast<char>('0' + fraction / 100));
  byte(static_cast<char>('0' + fraction / 10 % 10));
  byte(static_cast<char>('0' + fraction % 10));
}

bool Telemetry::finish() {
  byte('\n');
  if (!writeOk_) ready_ = false;
  return writeOk_;
}

bool Telemetry::manifest() {
  if (!valid()) { ready_ = false; return false; }
  writeOk_ = true;
  byte('\n');
  literal("{\"type\":\"manifest\",\"protocol_version\":\"0.1\",\"device_id\":");
  quoted(id_);
  literal(",\"name\":");
  quoted(name_);
  literal(",\"channels\":[");
  for (uint8_t i = 0; i < count_; ++i) {
    const Channel& c = channels_[i];
    if (i) byte(',');
    literal("{\"id\":");
    quoted(c.id);
    literal(",\"type\":");
    quoted(kindName(c.kind));
    if (c.unit) {
      literal(",\"unit\":");
      quoted(c.unit);
    }
    byte('}');
  }
  literal("]}");
  ready_ = finish();
  return ready_;
}

bool Telemetry::send(const Reading* readings, uint8_t count) {
  if (!ready_ || !valid() || !readings || count != count_) return false;
  for (uint8_t i = 0; i < count; ++i) {
    const Reading& r = readings[i];
    if (r.kind_ != channels_[i].kind) return false;
    if (r.kind_ == Kind::Number && (!isfinite(r.value_.number) || r.value_.number > 1e9 || r.value_.number < -1e9)) return false;
    if (r.kind_ == Kind::Text && !printable(r.value_.text, 128)) return false;
  }
  writeOk_ = true;
  literal("{\"type\":\"telemetry\",\"protocol_version\":\"0.1\",\"device_id\":");
  quoted(id_);
  literal(",\"seq\":");
  unsignedValue(sequence_ + uint32_t(1));
  literal(",\"data\":{");
  for (uint8_t i = 0; i < count; ++i) {
    const Reading& r = readings[i];
    if (i) byte(',');
    quoted(channels_[i].id);
    byte(':');
    switch (r.kind_) {
      case Kind::Number: decimal(r.value_.number); break;
      case Kind::Boolean: literal(r.value_.boolean ? "true" : "false"); break;
      case Kind::Text: quoted(r.value_.text); break;
    }
  }
  literal("}}");
  if (!finish()) return false;
  ++sequence_;
  return true;
}

// ---------------- CommandValue ----------------

CommandValue CommandValue::boolean(bool v) {
  CommandValue cv;
  cv.kind_ = Kind::Boolean;
  cv.boolVal_ = v;
  return cv;
}

CommandValue CommandValue::number(int32_t v) {
  CommandValue cv;
  cv.kind_ = Kind::Number;
  cv.numVal_ = v;
  return cv;
}

CommandValue CommandValue::text(const char* v) {
  CommandValue cv;
  cv.kind_ = Kind::Text;
  cv.textVal_ = v ? v : "";
  return cv;
}

// ---------------- Watchdog ----------------

Watchdog::Watchdog(uint32_t timeoutMs,
                   SafeStateCallback onTimeout,
                   DisconnectMode mode,
                   void* context)
    : timeoutMs_(timeoutMs), onTimeout_(onTimeout), mode_(mode), context_(context),
      lastActivityMs_(0), started_(false), tripped_(false) {}

void Watchdog::begin() {
  lastActivityMs_ = millis();
  started_ = true;
  tripped_ = false;
}

void Watchdog::feed() {
  lastActivityMs_ = millis();
  started_ = true;
  tripped_ = false;
}

void Watchdog::setMode(DisconnectMode mode) {
  mode_ = mode;
}

void Watchdog::setTimeout(uint32_t timeoutMs) {
  timeoutMs_ = timeoutMs;
}

bool Watchdog::tick() {
  if (!started_ || timeoutMs_ == 0 || tripped_) return false;
  if (static_cast<uint32_t>(millis() - lastActivityMs_) >= timeoutMs_) {
    tripped_ = true;
    if (mode_ == DisconnectMode::SafeOff && onTimeout_) {
      onTimeout_(context_);
    }
    return true;
  }
  return false;
}

// ---------------- CommandRouter ----------------

CommandRouter::CommandRouter(const char* deviceId,
                             const OutputSpec* outputs,
                             uint8_t count,
                             CommandCallback callback,
                             void* context)
    : id_(deviceId), outputs_(outputs), count_(count),
      callback_(callback), context_(context),
      token_(nullptr), authorized_(true), watchdog_(nullptr),
      lineLen_(0), dropping_(false) {
  line_[0] = '\0';
}

bool CommandRouter::valid() const {
  if (!identifier(id_, true) || !outputs_ || count_ < 1 || count_ > MaxOutputs || !callback_) return false;
  for (uint8_t i = 0; i < count_; ++i) {
    const OutputSpec& o = outputs_[i];
    if (!identifier(o.id, false) || reserved(o.id) || !printable(o.label, 64, true) || !kindName(o.kind)) return false;
    if (o.kind == Kind::Number && o.maxValue <= o.minValue) return false;
    for (uint8_t j = 0; j < i; ++j) {
      if (!strcmp(o.id, outputs_[j].id)) return false;
    }
  }
  return true;
}

void CommandRouter::setAuthToken(const char* token) {
  if (token && token[0] != '\0') {
    token_ = token;
    authorized_ = false;
  } else {
    token_ = nullptr;
    authorized_ = true;
  }
}

bool CommandRouter::isAuthorized() const {
  return token_ == nullptr ? true : authorized_;
}

void CommandRouter::revokeAuth() {
  if (token_ != nullptr) authorized_ = false;
}

void CommandRouter::attachWatchdog(Watchdog* watchdog) {
  watchdog_ = watchdog;
}

const OutputSpec* CommandRouter::findOutput(const char* target) const {
  if (!target) return nullptr;
  for (uint8_t i = 0; i < count_; ++i) {
    if (strcmp(outputs_[i].id, target) == 0) return &outputs_[i];
  }
  return nullptr;
}

bool CommandRouter::constantTimeEquals(const char* a, const char* b) const {
  if (!a || !b) return false;
  size_t la = strlen(a), lb = strlen(b);
  if (la != lb) return false;
  unsigned char diff = 0;
  for (size_t i = 0; i < la; ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
  return diff == 0;
}

bool CommandRouter::writeOutputsJson(Print& out) const {
  if (!valid()) return false;
  bool ok = true;
  writeLiteral(out, "[", ok);
  for (uint8_t i = 0; i < count_; ++i) {
    const OutputSpec& o = outputs_[i];
    if (i) writeLiteral(out, ",", ok);
    writeLiteral(out, "{\"id\":", ok);
    writeEscaped(out, o.id, ok);
    writeLiteral(out, ",\"label\":", ok);
    writeEscaped(out, o.label, ok);
    writeLiteral(out, ",\"type\":", ok);
    writeEscaped(out, kindName(o.kind), ok);
    if (o.kind == Kind::Number) {
      writeLiteral(out, ",\"min\":", ok);
      writeSigned(out, o.minValue, ok);
      writeLiteral(out, ",\"max\":", ok);
      writeSigned(out, o.maxValue, ok);
    }
    writeLiteral(out, "}", ok);
  }
  writeLiteral(out, "]", ok);
  return ok;
}

bool CommandRouter::emitControlReady(Print& out) const {
  if (!valid()) return false;
  bool ok = true;
  writeLiteral(out, "{\"type\":\"control_ready\",\"device_id\":", ok);
  writeEscaped(out, id_, ok);
  writeLiteral(out, ",\"outputs\":", ok);
  if (!ok || !writeOutputsJson(out)) return false;
  writeLiteral(out, "}\n", ok);
  return ok;
}

bool CommandRouter::handleJson(const char* json, char* outBuf, size_t outSize) {
  BufferPrint bp(outBuf, outSize);
  return handleJson(json, bp) && bp.ok();
}

bool CommandRouter::handleJson(const char* json, Print& out) {
  if (!valid() || !json) return false;
  char type[24];
  const char* pType = findJsonKey(json, "type");
  if (!readJsonString(pType, type, sizeof(type))) return false;

  // App heartbeat: keeps watchdog alive without toggling hardware.
  if (strcmp(type, "ping") == 0) {
    if (watchdog_) watchdog_->feed();
    bool ok = true;
    writeLiteral(out, "{\"type\":\"pong\",\"device_id\":", ok);
    writeEscaped(out, id_, ok);
    writeLiteral(out, "}\n", ok);
    return ok;
  }

  if (strcmp(type, "control_auth") == 0) {
    if (token_ == nullptr) {
      authorized_ = true;
      if (watchdog_) watchdog_->feed();
      return emitControlReady(out);
    }
    char provided[129];
    const char* pTok = findJsonKey(json, "token");
    if (!readJsonString(pTok, provided, sizeof(provided))) return false;
    if (constantTimeEquals(provided, token_)) {
      authorized_ = true;
      if (watchdog_) watchdog_->feed();
      return emitControlReady(out);
    }
    authorized_ = false;
    return false;
  }

  if (strcmp(type, "command") != 0) return false;
  if (!isAuthorized()) return false;

  char deviceId[65];
  char target[33];
  char requestId[129];
  if (!readJsonString(findJsonKey(json, "device_id"), deviceId, sizeof(deviceId))) return false;
  if (strcmp(deviceId, id_) != 0) return false;
  if (!readJsonString(findJsonKey(json, "target"), target, sizeof(target))) return false;
  if (!readJsonString(findJsonKey(json, "request_id"), requestId, sizeof(requestId)) || requestId[0] == '\0') return false;

  const OutputSpec* spec = findOutput(target);
  if (!spec) return false;

  const char* pVal = findJsonKey(json, "value");
  if (!pVal) return false;

  CommandValue cv;
  char textBuf[65];
  if (spec->kind == Kind::Boolean) {
    bool b = false;
    if (!readJsonBool(pVal, b)) return false;
    cv = CommandValue::boolean(b);
  } else if (spec->kind == Kind::Number) {
    int32_t n = 0;
    if (!readJsonInt(pVal, n)) return false;
    if (n < spec->minValue || n > spec->maxValue) return false;
    cv = CommandValue::number(n);
  } else {
    if (!readJsonString(pVal, textBuf, sizeof(textBuf))) return false;
    cv = CommandValue::text(textBuf);
  }

  if (!callback_(target, cv, context_)) return false;
  if (watchdog_) watchdog_->feed();

  bool ok = true;
  writeLiteral(out, "{\"type\":\"ack\",\"status\":\"ok\",\"request_id\":", ok);
  writeEscaped(out, requestId, ok);
  writeLiteral(out, ",\"device_id\":", ok);
  writeEscaped(out, id_, ok);
  writeLiteral(out, ",\"target\":", ok);
  writeEscaped(out, target, ok);
  writeLiteral(out, ",\"value\":", ok);
  if (spec->kind == Kind::Boolean) {
    writeLiteral(out, cv.asBool() ? "true" : "false", ok);
  } else if (spec->kind == Kind::Number) {
    writeSigned(out, cv.asNumber(), ok);
  } else {
    writeEscaped(out, cv.asText(), ok);
  }
  writeLiteral(out, "}\n", ok);
  return ok;
}

bool CommandRouter::poll(Stream& stream, Print& out) {
  bool executed = false;
  while (stream.available() > 0) {
    int ch = stream.read();
    if (ch < 0) break;
    char c = static_cast<char>(ch);
    if (c == '\n') {
      if (!dropping_ && lineLen_ > 0) {
        line_[lineLen_] = '\0';
        if (handleJson(line_, out)) executed = true;
      }
      lineLen_ = 0;
      dropping_ = false;
    } else if (c != '\r') {
      if (lineLen_ < MaxCommandLine - 1 && !dropping_) {
        line_[lineLen_++] = c;
      } else {
        dropping_ = true;
      }
    }
  }
  return executed;
}

}  // namespace iotstudio
