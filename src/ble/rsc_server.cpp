// SoulStride — RSC foot pod server — SKELETON, to be implemented in Phase 1.
//
// GATT layout (see docs/03-protocoles-ble.md):
//   Service 0x1814 Running Speed and Cadence
//     0x2A53 RSC Measurement   NOTIFY  (rsc::encodeMeasurement)
//     0x2A54 RSC Feature       READ    uint16 = rsc::kSupportedFeatures
//     0x2A5D Sensor Location   READ    uint8  = rsc::kLocationInShoe
//   Service 0x180A Device Information (manufacturer "SoulStride", model,
//     firmware SOULSTRIDE_FW_VERSION) — some watches are pickier without it.
//
// Advertising (Garmin pairing is picky — known failure: "watch adds the
// sensor then refuses to connect"):
//   - Flags general discoverable, complete 16-bit UUID list containing 0x1814
//     in the PRIMARY advertising packet (not only the scan response).
//   - Appearance rsc::kAppearanceInShoe (0x0441).
//   - Complete local name config::kDeviceName.
//   - Legacy advertising (not extended) — older watches ignore extended adv.
//   - Restart advertising on disconnect.
//   - No pairing/bonding required at first; if the watch refuses, try enabling
//     "just works" bonding (NimBLEDevice::setSecurityAuth(true,false,true)).
//
// loop():
//   every config::kRscNotifyIntervalMs, if a client subscribed:
//     snap = g_state.snapshot();
//     speed = snap.connected && snap.data.has_speed ? snap.data.speed_kmh : 0
//     distance: g_distance (DistanceTracker) fed from snap.data.distance_m when
//               has_distance, else integrated from speed.
//     m.cadence_spm = g_stride.cadence(speed); m.stride_m = g_stride.stride(speed);
//     m.running = g_stride.running(speed);
//     n = rsc::encodeMeasurement(m, buf); chr->setValue(buf, n); chr->notify();
//   When the treadmill link is down keep notifying speed 0 so the watch
//   doesn't drop the sensor.

#include "rsc_server.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include "../config.h"
#include "../treadmill_state.h"
#include "rsc.h"
#include "stride_model.h"

namespace soulstride {

RscServer g_rsc;

void RscServer::begin() {
  // TODO(phase1): create NimBLEServer, services, characteristics, advertising.
  log_i("RSC server: foot pod '%s' (TODO phase 1)", config::kDeviceName);
}

void RscServer::loop(uint32_t now_ms) {
  if (now_ms - last_notify_ms_ < config::kRscNotifyIntervalMs) return;
  last_notify_ms_ = now_ms;
  // TODO(phase1): build and notify the RSC Measurement (see header comment).
}

}  // namespace soulstride
