#include "mqtt_bridge.h"

#include "../config.h"

#if SOULSTRIDE_ENABLE_WIFI

#include <Arduino.h>
#include <Preferences.h>
#include <mqtt_client.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace soulstride {

MqttBridge g_mqtt;

namespace {

esp_mqtt_client_handle_t g_client = nullptr;
// Set by the esp-mqtt task, read by loop().
std::atomic<bool> g_connected{false};
std::atomic<bool> g_need_discovery{false};

ha::DeviceInfo g_dev = {"", config::kDeviceName, SOULSTRIDE_FW_VERSION, "soulstride"};
char g_status_topic[48];
char g_state_topic[48];

// loop() only.
ha::PublishPacer g_pacer;
char g_topic[96];
char g_payload[768];

constexpr const char* kHaStatusTopic = "homeassistant/status";

void onMqttEvent(void*, esp_event_base_t, int32_t id, void* data) {
  auto* ev = static_cast<esp_mqtt_event_handle_t>(data);
  switch (esp_mqtt_event_id_t(id)) {
    case MQTT_EVENT_CONNECTED:
      log_i("MQTT: connected");
      esp_mqtt_client_publish(ev->client, g_status_topic, "online", 0, 1, 1);
      esp_mqtt_client_subscribe_single(ev->client, kHaStatusTopic, 0);
      g_need_discovery.store(true);
      g_connected.store(true);
      break;
    case MQTT_EVENT_DISCONNECTED:
      if (g_connected.exchange(false)) log_w("MQTT: disconnected, retrying");
      break;
    case MQTT_EVENT_DATA:
      // Home Assistant restarted: send the discovery configs again.
      if (ev->topic_len == int(std::strlen(kHaStatusTopic)) &&
          std::strncmp(ev->topic, kHaStatusTopic, ev->topic_len) == 0 &&
          ev->data_len == 6 && std::strncmp(ev->data, "online", 6) == 0)
        g_need_discovery.store(true);
      break;
    case MQTT_EVENT_ERROR:
      log_w("MQTT: error (broker unreachable or credentials refused?)");
      break;
    default:
      break;
  }
}

}  // namespace

void MqttBridge::begin() {
  Preferences prefs;
  prefs.begin("mqtt", true);
  prefs.getString("host", host_, sizeof host_);
  port_ = prefs.getUShort("port", 1883);
  prefs.getString("user", user_, sizeof user_);
  prefs.getString("pass", pass_, sizeof pass_);
  prefs.end();
  const uint64_t mac = ESP.getEfuseMac();
  std::snprintf(id_, sizeof id_, "soulstride_%06lx",
                static_cast<unsigned long>((mac >> 24) & 0xFFFFFF));
  g_dev.id = id_;
  ha::statusTopic(g_dev, g_status_topic, sizeof g_status_topic);
  ha::stateTopic(g_dev, g_state_topic, sizeof g_state_topic);
  if (configured()) log_i("MQTT: broker %s:%u (id %s)", host_, unsigned(port_), id_);
  else log_i("MQTT: no broker configured (Wi-Fi settings page)");
}

void MqttBridge::start() {
  started_ = true;
  std::snprintf(uri_, sizeof uri_, "mqtt://%s:%u", host_, unsigned(port_));
  esp_mqtt_client_config_t cfg = {};
  cfg.broker.address.uri = uri_;
  cfg.credentials.client_id = id_;
  if (user_[0]) cfg.credentials.username = user_;
  if (pass_[0]) cfg.credentials.authentication.password = pass_;
  cfg.session.keepalive = 30;
  cfg.session.last_will.topic = g_status_topic;
  cfg.session.last_will.msg = "offline";
  cfg.session.last_will.qos = 1;
  cfg.session.last_will.retain = 1;
  cfg.network.reconnect_timeout_ms = 10000;
  g_client = esp_mqtt_client_init(&cfg);
  if (!g_client) {
    log_e("MQTT: client init failed");
    return;
  }
  esp_mqtt_client_register_event(g_client, MQTT_EVENT_ANY, onMqttEvent, nullptr);
  esp_mqtt_client_start(g_client);
  log_i("MQTT: connecting to %s", uri_);
}

void MqttBridge::loop(uint32_t now_ms, const ha::Snapshot& s, bool sta_up) {
  if (!configured()) return;
  if (!started_) {
    if (sta_up) start();
    return;
  }
  if (!g_client || !g_connected.load()) return;

  if (g_need_discovery.exchange(false)) {
    for (size_t i = 0; i < ha::kEntityCount; ++i) {
      const ha::Entity e = ha::Entity(i);
      if (!ha::discoveryTopic(e, g_dev, g_topic, sizeof g_topic) ||
          !ha::discoveryPayload(e, g_dev, g_payload, sizeof g_payload)) {
        log_e("MQTT: discovery %u does not fit its buffer", unsigned(i));
        continue;
      }
      esp_mqtt_client_enqueue(g_client, g_topic, g_payload, 0, 1, 1, true);
    }
    g_pacer.reset();
    log_i("MQTT: Home Assistant discovery sent (%u entities)", unsigned(ha::kEntityCount));
  }

  if (g_pacer.due(now_ms, s) && ha::statePayload(s, g_payload, sizeof g_payload)) {
    esp_mqtt_client_enqueue(g_client, g_state_topic, g_payload, 0, 0, 0, true);
    g_pacer.published(now_ms, s);
  }
}

bool MqttBridge::connected() const { return g_connected.load(); }

bool MqttBridge::saveConfig(const char* host, const char* port, const char* user,
                            const char* pass) {
  if (std::strlen(host) >= sizeof host_ || std::strlen(user) >= sizeof user_ ||
      std::strlen(pass) >= sizeof pass_)
    return false;
  long p = 1883;
  if (port && port[0]) {
    char* end = nullptr;
    p = std::strtol(port, &end, 10);
    if (*end != '\0' || p < 1 || p > 65535) return false;
  }
  Preferences prefs;
  prefs.begin("mqtt", false);
  prefs.putString("host", host);
  prefs.putUShort("port", uint16_t(p));
  prefs.putString("user", user);
  prefs.putString("pass", pass);
  prefs.end();
  return true;
}

}  // namespace soulstride

#endif  // SOULSTRIDE_ENABLE_WIFI
