// SoulStride — BLE peripheral exposing an RSC foot pod for the Garmin watch.
// Owns the NimBLE server; the FTMS proxy adds its service to the same server.
#pragma once

#include <atomic>
#include <cstdint>

#include <NimBLEAdvertisementData.h>

#include "broadcast.h"
#include "stride_model.h"

class NimBLECharacteristic;

namespace soulstride {

class RscServer {
 public:
  // Creates the server and the RSC + Device Information services. Call
  // startAdvertising() once every service (FTMS proxy too) exists.
  void begin();
  void startAdvertising();
  // Call from loop(): sends one RSC Measurement per kRscNotifyIntervalMs.
  void loop(uint32_t now_ms);
  bool watchConnected() const { return subscribed_.load(); }

  // Called from the NimBLE host task (server/characteristic callbacks).
  void onSubscribeChanged(uint16_t conn_handle, bool notifying);
  void onDisconnect(uint16_t conn_handle);

 private:
  static constexpr uint16_t kNoConn = 0xFFFF;
  std::atomic<bool> subscribed_{false};
  std::atomic<uint16_t> watch_conn_{kNoConn};
  // Rebuilds the primary advertising packet with this incline (0.1 %).
  bool setAdvertisingIncline(int16_t incline_tenths);
  // Public connectable adverts (watch away) or the random-address incline
  // beacon (watch connected). Called from loop() only.
  void applyAdvertisingMode(bool beacon);

  NimBLECharacteristic* measurement_ = nullptr;
  NimBLEAdvertisementData adv_data_;
  int16_t adv_incline_ = broadcast::kInclineUnavailable;
  bool beacon_mode_ = false;
  DistanceTracker distance_;
  uint32_t last_notify_ms_ = 0;
  bool have_tick_ = false;
};

extern RscServer g_rsc;

}  // namespace soulstride
