// SoulStride — compile-time configuration.
// Values marked [PHASE0] must be confirmed against docs/recon/treadmill-profile.md.
#pragma once

#include "safety.h"
#include "stride_model.h"

namespace soulstride {
namespace config {

// ---- Identity ----------------------------------------------------------------
// Name shown on the Garmin when pairing the foot pod (keep it short).
constexpr const char* kDeviceName = "SoulStride";

// ---- Treadmill discovery -------------------------------------------------------
// [PHASE0] Advertised name prefix of the Yesoul T3S Plus (e.g. "YESOUL-T3S...").
// Empty string = connect to the first device advertising FTMS 0x1826.
constexpr const char* kTreadmillNamePrefix = "YS_T3SPLUS";
// [PHASE0] Optional fixed MAC (lowercase, "aa:bb:cc:dd:ee:ff"); empty = unused.
constexpr const char* kTreadmillAddress = "c8:85:41:17:de:86";
// [PHASE0] Set true if Phase 0 shows pace fields encoded as uint16.
constexpr bool kPaceIsUint16 = false;  // Phase 0: T3S Plus never sends pace

// ---- Footpod output --------------------------------------------------------------
constexpr uint32_t kRscNotifyIntervalMs = 1000;   // Garmin expects ~1 Hz
// Accept bonding ("just works") when the watch pairs. Set false to test
// pairing without bonding.
constexpr bool kRscBonding = true;
// BLE TX power. The default dropped the watch link while running (wrist,
// body in the way: supervision timeout, reason 520). ESP32-C6 max is +20 dBm.
constexpr int8_t kBleTxPowerDbm = 9;
// Supervision timeout requested from the watch, in 10 ms units (600 = 6 s):
// tolerate a few seconds of radio shadow instead of dropping the link.
constexpr uint16_t kWatchSupervisionTimeout = 600;
constexpr float kRunThresholdKmh = 7.0f;          // walking/running flag
// Treadmill data older than this is ignored (speed reported as 0).
constexpr uint32_t kStaleDataMs = 3000;
// No Treadmill Data notification for this long -> drop the link and reconnect.
constexpr uint32_t kTreadmillWatchdogMs = 5000;

// Speed (km/h) -> cadence (steps/min). Tune against your wrist cadence.
constexpr CadencePoint kCadenceTable[] = {
    {3.0f, 100}, {6.0f, 120}, {7.0f, 150}, {10.0f, 165}, {14.0f, 180},
};

// ---- Safety (Yesoul T3S Plus spec: 1–14 km/h, 0–10 % incline) --------------------
constexpr SafetyLimits kSafety = {
    /*min_speed_kmh*/ 1.0f,
    /*max_speed_kmh*/ 14.0f,
    /*max_speed_step_kmh*/ 2.0f,
    /*min_incline_pct*/ 0.0f,
    /*max_incline_pct*/ 10.0f,
    /*max_incline_step_pct*/ 2.0f,
    /*link_loss_pause_ms*/ 5000,
};

// ---- Features (enable phase by phase) ------------------------------------------
// Control stays OFF in the default build. The xiao_esp32c6_control env sets
// SOULSTRIDE_ENABLE_CONTROL=1 for supervised tests (see CLAUDE.md, rule 4).
#ifndef SOULSTRIDE_ENABLE_CONTROL
#define SOULSTRIDE_ENABLE_CONTROL 0
#endif
constexpr bool kEnableControl = SOULSTRIDE_ENABLE_CONTROL != 0;
// Command granularity of the T3S Plus (Phase 0: speed step 0.1, incline 1 %).
constexpr float kSpeedStepKmh = 0.1f;
constexpr float kInclineStepPct = 1.0f;
// Wi-Fi + web UI: off in the default build (keeps the footpod build lean);
// the xiao_esp32c6_control env turns it on.
#ifndef SOULSTRIDE_ENABLE_WIFI
#define SOULSTRIDE_ENABLE_WIFI 0
#endif
constexpr bool kEnableWifi = SOULSTRIDE_ENABLE_WIFI != 0;
constexpr const char* kHostname = "soulstride";          // http://soulstride.local
constexpr const char* kSetupApSsid = "SoulStride-setup";
constexpr const char* kSetupApPassword = "soulstride";   // WPA2, >= 8 chars
constexpr uint32_t kWifiConnectTimeoutMs = 20000;        // then setup AP too
// FTMS proxy: re-exposes the treadmill (data + Control Point through
// ControlQueue) so Zwift / Kinomap / a Connect IQ app can use it while the
// XIAO holds the treadmill's only BLE slot. Control env only.
#ifndef SOULSTRIDE_ENABLE_FTMS_PROXY
#define SOULSTRIDE_ENABLE_FTMS_PROXY 0
#endif
constexpr bool kEnableFtmsProxy = SOULSTRIDE_ENABLE_FTMS_PROXY != 0;
// Proxy feature bits: total distance, inclination, expended energy, elapsed.
constexpr uint32_t kProxyMachineFeatures =
    (1u << 2) | (1u << 3) | (1u << 9) | (1u << 12);

// ---- Hardware ----------------------------------------------------------------------
// XIAO ESP32-C6: user LED on GPIO15 (active LOW), BOOT button on GPIO9.
constexpr int kLedPin = 15;
constexpr bool kLedActiveLow = true;
constexpr int kConfirmButtonPin = 9;  // local confirmation for remote start

}  // namespace config
}  // namespace soulstride
