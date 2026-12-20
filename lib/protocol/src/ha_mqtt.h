// SoulStride — Home Assistant MQTT discovery and state payloads (pure logic).
// Read-only: Home Assistant sees the treadmill state, it cannot move the belt.
// Every function writes into a caller buffer and returns the length written,
// or 0 if the buffer is too small (nothing is ever truncated silently).
#pragma once

#include <cstddef>
#include <cstdint>

namespace soulstride {
namespace ha {

struct DeviceInfo {
  const char* id;    // unique per board, e.g. "soulstride_a1b2c3"
  const char* name;  // "SoulStride"
  const char* sw;    // firmware version
  const char* base;  // topic prefix, e.g. "soulstride"
};

enum class Entity : uint8_t {
  Speed, Incline, Distance, Elapsed, Running, Treadmill, Watch, Count
};
constexpr size_t kEntityCount = size_t(Entity::Count);

// homeassistant/<component>/<id>/<key>/config
size_t discoveryTopic(Entity e, const DeviceInfo& d, char* out, size_t n);
// Retained JSON config (state topic, value template, unit, device block,
// availability on <base>/status).
size_t discoveryPayload(Entity e, const DeviceInfo& d, char* out, size_t n);
// <base>/state and <base>/status
size_t stateTopic(const DeviceInfo& d, char* out, size_t n);
size_t statusTopic(const DeviceInfo& d, char* out, size_t n);

struct Snapshot {
  bool treadmill = false;
  bool watch = false;
  bool running = false;
  float speed_kmh = 0;
  float incline_pct = 0;
  uint32_t distance_m = 0;
  uint32_t elapsed_s = 0;
};

// {"spd":8.50,"inc":2.0,"dist":1234,"el":600,"run":"ON","tm":"ON","watch":"OFF"}
size_t statePayload(const Snapshot& s, char* out, size_t n);

// When to publish the state: every second while the belt runs, every 30 s
// when idle, at once when a flag flips or the speed / incline changes.
class PublishPacer {
 public:
  static constexpr uint32_t kRunningPeriodMs = 1000;
  static constexpr uint32_t kIdlePeriodMs = 30000;

  bool due(uint32_t now_ms, const Snapshot& s) const;
  void published(uint32_t now_ms, const Snapshot& s);
  void reset() { has_last_ = false; }  // after a (re)connection

 private:
  bool has_last_ = false;
  uint32_t last_ms_ = 0;
  Snapshot last_;
};

}  // namespace ha
}  // namespace soulstride
