// SoulStride — MQTT publisher with Home Assistant discovery (Wi-Fi builds).
// Read-only: publishes the treadmill state, subscribes to nothing that can
// move the belt. Uses ESP-IDF's esp-mqtt, which runs in its own task: loop()
// only enqueues messages and never blocks on the network.
#pragma once

#include <cstdint>

#include "ha_mqtt.h"

namespace soulstride {

class MqttBridge {
 public:
  void begin();  // reads the broker settings from NVS
  // loop() only. sta_up: Wi-Fi station connected (not the setup AP).
  void loop(uint32_t now_ms, const ha::Snapshot& s, bool sta_up);
  // Web task: stores the broker settings (empty host disables MQTT).
  // Returns false if a value is invalid. The caller restarts the board.
  bool saveConfig(const char* host, const char* port, const char* user, const char* pass);
  bool configured() const { return host_[0] != '\0'; }
  bool connected() const;

 private:
  void start();

  char host_[64] = {};
  uint16_t port_ = 1883;
  char user_[64] = {};
  char pass_[64] = {};
  char uri_[96] = {};
  char id_[24] = {};
  bool started_ = false;
};

extern MqttBridge g_mqtt;

}  // namespace soulstride
