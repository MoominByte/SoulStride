// SoulStride — BLE peripheral exposing an RSC foot pod for the Garmin watch.
#pragma once

#include <atomic>
#include <cstdint>

#include "stride_model.h"

class NimBLECharacteristic;

namespace soulstride {

class RscServer {
 public:
  void begin();
  // Call from loop(): sends one RSC Measurement per kRscNotifyIntervalMs.
  void loop(uint32_t now_ms);
  bool watchConnected() const { return subscribed_.load(); }

  // Called from the NimBLE host task (server/characteristic callbacks).
  void onSubscribeChanged(bool notifying) { subscribed_.store(notifying); }

 private:
  void startAdvertising();

  std::atomic<bool> subscribed_{false};
  NimBLECharacteristic* measurement_ = nullptr;
  DistanceTracker distance_;
  uint32_t last_notify_ms_ = 0;
  bool have_tick_ = false;
};

extern RscServer g_rsc;

}  // namespace soulstride
