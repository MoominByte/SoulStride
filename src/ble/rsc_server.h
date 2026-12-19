// SoulStride — BLE peripheral exposing an RSC foot pod for the Garmin watch.
#pragma once

#include <cstdint>

namespace soulstride {

class RscServer {
 public:
  void begin();
  // Call from loop(): sends one RSC Measurement per kRscNotifyIntervalMs.
  void loop(uint32_t now_ms);
  bool watchConnected() const { return subscribed_; }

 private:
  bool subscribed_ = false;
  uint32_t last_notify_ms_ = 0;
};

extern RscServer g_rsc;

}  // namespace soulstride
