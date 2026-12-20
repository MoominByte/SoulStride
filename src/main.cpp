// SoulStride — Yesoul T3S Plus (FTMS) -> Garmin foot pod bridge, with
// optional treadmill control. Target: Seeed Studio XIAO ESP32-C6.
//
// Data flow:  treadmill --FTMS--> FtmsClient -> g_state -> RscServer --RSC--> watch
//             (phase 2) web UI -> SafetyGovernor -> FtmsClient control point
//             (phase 3) FtmsProxy re-exposes FTMS for Zwift / Connect IQ apps

#include <Arduino.h>
#include <NimBLEDevice.h>

#include "app.h"
#include "ble/ftms_client.h"
#include "ble/ftms_proxy.h"
#include "ble/rsc_server.h"
#include "config.h"
#include "console.h"
#include "ota_boot.h"
#include "workout_runner.h"
#if SOULSTRIDE_ENABLE_WIFI
#include "net/mqtt_bridge.h"
#include "net/ota_web.h"
#include "net/web_ui.h"
#include "net/wifi_manager.h"
#endif
#include "safety.h"
#include "treadmill_state.h"

using namespace soulstride;

namespace soulstride {
SafetyGovernor g_safety(config::kSafety);
}

namespace {

void setLed(bool on) {
  digitalWrite(config::kLedPin, (on != config::kLedActiveLow) ? HIGH : LOW);
}

// LED: fast blink = searching treadmill, slow blink = treadmill OK but no
// watch, solid = treadmill + watch connected.
void updateLed(uint32_t now) {
  const bool tm = g_ftms.connected();
  const bool watch = g_rsc.watchConnected();
  if (tm && watch) { setLed(true); return; }
  const uint32_t period = tm ? 1000 : 200;
  setLed((now / (period / 2)) % 2 == 0);
}

// One status line every 10 s: the boot logs are often missed because the
// USB serial port only opens after the board has started.
void logStatus(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 10000) return;
  last = now;
  const TreadmillState s = g_state.snapshot();
  log_i("status: treadmill=%d watch=%d control=%d speed=%.2f km/h dist=%lu m incline=%.1f %%",
        s.connected, g_rsc.watchConnected(), s.control_granted,
        double(s.data.speed_kmh), static_cast<unsigned long>(s.data.distance_m),
        double(s.data.incline_pct));
}

void pollConfirmButton(uint32_t now) {
  static bool last = true;
  const bool level = digitalRead(config::kConfirmButtonPin);  // pull-up
  if (last && !level) {
    g_safety.noteLocalConfirm(now);
#if SOULSTRIDE_ENABLE_WIFI
    g_ota.noteLocalConfirm(now);
    log_i("Local confirmation noted (remote start 30 s, firmware update 60 s)");
#else
    log_i("Local confirmation noted (remote start allowed for 30 s)");
#endif
  }
  last = level;
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(config::kLedPin, OUTPUT);
  pinMode(config::kConfirmButtonPin, INPUT_PULLUP);
  setLed(false);
  log_i("SoulStride %s starting", SOULSTRIDE_FW_VERSION);
  otaBootBegin();

  NimBLEDevice::init(config::kDeviceName);
  NimBLEDevice::setPower(config::kBleTxPowerDbm);

  g_rsc.begin();   // peripheral: foot pod for the watch
  if (config::kEnableFtmsProxy) g_proxy.begin(NimBLEDevice::getServer());
  g_rsc.startAdvertising();
#ifndef SOULSTRIDE_FAKE_SPEED
  g_ftms.begin();  // central: find and connect to the treadmill
#else
  log_w("FAKE SPEED build: treadmill scan disabled");
#endif
  if (config::kEnableControl)
    log_w("CONTROL build: the belt can be commanded (serial console, type 'help')");
#if SOULSTRIDE_ENABLE_WIFI
  g_wifi.begin();
  g_web.begin();
  g_mqtt.begin();
#endif
}

void loop() {
  const uint32_t now = millis();
#ifndef SOULSTRIDE_FAKE_SPEED
  g_ftms.loop(now);
#endif
  g_rsc.loop(now);
  if (config::kEnableFtmsProxy) g_proxy.loop(now);
  pollConfirmButton(now);
  if (config::kEnableControl) {
    consolePoll(now);
    workoutLoop(now);
  }
#if SOULSTRIDE_ENABLE_WIFI
  g_wifi.loop(now);
  g_web.loop(now);
#endif
  updateLed(now);
  logStatus(now);

  const TreadmillState s = g_state.snapshot();
  const bool belt_running = s.data.has_speed && s.data.speed_kmh >= 0.5f;
#if SOULSTRIDE_ENABLE_WIFI
  g_ota.loop(now, belt_running);
  {
    ha::Snapshot hs;
    hs.treadmill = s.connected;
    hs.watch = g_rsc.watchConnected();
    hs.running = belt_running;
    hs.speed_kmh = s.data.has_speed ? s.data.speed_kmh : 0.0f;
    hs.incline_pct = s.data.has_incline ? s.data.incline_pct : 0.0f;
    hs.distance_m = s.data.distance_m;
    hs.elapsed_s = s.data.elapsed_s;
    g_mqtt.loop(now, hs, g_wifi.staUp());
  }
  otaBootLoop(now, g_wifi.networkUp(), belt_running);
#else
  otaBootLoop(now, false, belt_running);
#endif

  if (config::kEnableControl && g_safety.linkLost(now)) {
    log_w("Control client silent -> pausing belt");
    g_ftms.pause();
    g_safety.clearHeartbeat();
  }
  delay(10);
}
