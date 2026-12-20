#include "ha_mqtt.h"

#include <cmath>
#include <cstdio>

namespace soulstride {
namespace ha {

namespace {

struct EntityDef {
  const char* component;  // sensor / binary_sensor
  const char* key;        // unique id suffix and topic segment
  const char* name;       // shown in Home Assistant (French)
  const char* value_tpl;  // Jinja template on the state JSON
  const char* unit;       // nullptr = none
  const char* dev_class;  // nullptr = none
  const char* state_class;
  const char* icon;
};

const EntityDef kDefs[kEntityCount] = {
    {"sensor", "speed", "Vitesse", "{{ value_json.spd }}", "km/h", "speed", "measurement", "mdi:speedometer"},
    {"sensor", "incline", "Inclinaison", "{{ value_json.inc }}", "%", nullptr, "measurement", "mdi:slope-uphill"},
    {"sensor", "distance", "Distance", "{{ value_json.dist }}", "m", "distance", "total_increasing", "mdi:map-marker-distance"},
    {"sensor", "elapsed", "Temps", "{{ value_json.el }}", "s", "duration", "measurement", "mdi:timer-outline"},
    {"binary_sensor", "running", "Courroie en marche", "{{ value_json.run }}", nullptr, "running", nullptr, "mdi:run"},
    {"binary_sensor", "treadmill", "Tapis connecté", "{{ value_json.tm }}", nullptr, "connectivity", nullptr, "mdi:treadmill"},
    {"binary_sensor", "watch", "Montre connectée", "{{ value_json.watch }}", nullptr, "connectivity", nullptr, "mdi:watch"},
};

size_t fit(int written, size_t n) {
  return (written < 0 || size_t(written) >= n) ? 0 : size_t(written);
}

const char* onOff(bool b) { return b ? "ON" : "OFF"; }

}  // namespace

size_t discoveryTopic(Entity e, const DeviceInfo& d, char* out, size_t n) {
  if (e >= Entity::Count) return 0;
  const EntityDef& x = kDefs[size_t(e)];
  return fit(std::snprintf(out, n, "homeassistant/%s/%s/%s/config", x.component, d.id, x.key), n);
}

size_t stateTopic(const DeviceInfo& d, char* out, size_t n) {
  return fit(std::snprintf(out, n, "%s/state", d.base), n);
}

size_t statusTopic(const DeviceInfo& d, char* out, size_t n) {
  return fit(std::snprintf(out, n, "%s/status", d.base), n);
}

size_t discoveryPayload(Entity e, const DeviceInfo& d, char* out, size_t n) {
  if (e >= Entity::Count) return 0;
  const EntityDef& x = kDefs[size_t(e)];
  char unit[48] = "", dcls[48] = "", scls[48] = "";
  if (x.unit) std::snprintf(unit, sizeof unit, ",\"unit_of_measurement\":\"%s\"", x.unit);
  if (x.dev_class) std::snprintf(dcls, sizeof dcls, ",\"device_class\":\"%s\"", x.dev_class);
  if (x.state_class) std::snprintf(scls, sizeof scls, ",\"state_class\":\"%s\"", x.state_class);
  return fit(std::snprintf(out, n,
      "{\"name\":\"%s\",\"unique_id\":\"%s_%s\",\"object_id\":\"soulstride_%s\","
      "\"state_topic\":\"%s/state\",\"value_template\":\"%s\",\"icon\":\"%s\"%s%s%s,"
      "\"availability_topic\":\"%s/status\",\"payload_available\":\"online\","
      "\"payload_not_available\":\"offline\","
      "\"device\":{\"identifiers\":[\"%s\"],\"name\":\"%s\",\"model\":\"XIAO ESP32-C6\","
      "\"manufacturer\":\"SoulStride\",\"sw_version\":\"%s\"}}",
      x.name, d.id, x.key, x.key, d.base, x.value_tpl, x.icon, unit, dcls, scls,
      d.base, d.id, d.name, d.sw), n);
}

size_t statePayload(const Snapshot& s, char* out, size_t n) {
  return fit(std::snprintf(out, n,
      "{\"spd\":%.2f,\"inc\":%.1f,\"dist\":%lu,\"el\":%lu,"
      "\"run\":\"%s\",\"tm\":\"%s\",\"watch\":\"%s\"}",
      double(s.speed_kmh), double(s.incline_pct),
      static_cast<unsigned long>(s.distance_m), static_cast<unsigned long>(s.elapsed_s),
      onOff(s.running), onOff(s.treadmill), onOff(s.watch)), n);
}

bool PublishPacer::due(uint32_t now, const Snapshot& s) const {
  if (!has_last_) return true;
  if (s.running != last_.running || s.treadmill != last_.treadmill || s.watch != last_.watch)
    return true;
  if (std::fabs(s.speed_kmh - last_.speed_kmh) >= 0.05f ||
      std::fabs(s.incline_pct - last_.incline_pct) >= 0.5f)
    return true;
  const uint32_t period = s.running ? kRunningPeriodMs : kIdlePeriodMs;
  return now - last_ms_ >= period;
}

void PublishPacer::published(uint32_t now, const Snapshot& s) {
  has_last_ = true;
  last_ms_ = now;
  last_ = s;
}

}  // namespace ha
}  // namespace soulstride
