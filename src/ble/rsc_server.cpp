// SoulStride — RSC foot pod server (BLE peripheral for the Garmin watch).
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
#include "broadcast.h"
#include "ftms.h"
#include "ftms_proxy.h"
#include "rsc.h"
#include "stride_model.h"

#ifdef USING_NIMBLE_ARDUINO_HEADERS
#include "nimble/nimble/host/services/gap/include/services/gap/ble_svc_gap.h"
#else
#include "services/gap/ble_svc_gap.h"
#endif

#ifndef SOULSTRIDE_FW_VERSION
#define SOULSTRIDE_FW_VERSION "dev"
#endif

namespace soulstride {

RscServer g_rsc;

#if defined(SOULSTRIDE_FAKE_SPEED) && !defined(SOULSTRIDE_FAKE_INCLINE)
#define SOULSTRIDE_FAKE_INCLINE 0.0f
#endif

namespace {

const StrideModel g_stride(config::kCadenceTable,
                           sizeof(config::kCadenceTable) /
                               sizeof(config::kCadenceTable[0]),
                           config::kRunThresholdKmh);

class ServerCallbacks : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* server, NimBLEConnInfo& info) override {
    log_i("Watch connected: %s (handle %u, interval %u x1.25 ms, timeout %u x10 ms)",
          info.getAddress().toString().c_str(), info.getConnHandle(),
          info.getConnInterval(), info.getConnTimeout());
    // Ask for a longer supervision timeout (the watch may refuse).
    server->updateConnParams(info.getConnHandle(), 24, 48, 0,
                             config::kWatchSupervisionTimeout);
    // NimBLE stops advertising on connect. Keep advertising while only the
    // watch is connected: the adverts carry the incline for the Connect IQ
    // field, and leave a slot for an FTMS app (treadmill + watch + app = the
    // 3 connections the stack allows).
    if (server->getConnectedCount() < 2) NimBLEDevice::startAdvertising();
  }
  void onConnParamsUpdate(NimBLEConnInfo& info) override {
    log_i("Watch link params: interval %u x1.25 ms, latency %u, timeout %u x10 ms",
          info.getConnInterval(), info.getConnLatency(), info.getConnTimeout());
  }
  void onAuthenticationComplete(NimBLEConnInfo& info) override {
    log_i("Watch security: encrypted=%d bonded=%d authenticated=%d",
          info.isEncrypted(), info.isBonded(), info.isAuthenticated());
  }
  void onMTUChange(uint16_t mtu, NimBLEConnInfo&) override {
    log_i("Watch MTU %u", mtu);
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int reason) override {
    log_i("Central %u disconnected (reason %d), advertising again",
          info.getConnHandle(), reason);
    g_rsc.onDisconnect(info.getConnHandle());
    if (config::kEnableFtmsProxy) g_proxy.onDisconnect(info.getConnHandle());
    // advertiseOnDisconnect(true) restarts advertising for us.
  }
};

class MeasurementCallbacks : public NimBLECharacteristicCallbacks {
  void onSubscribe(NimBLECharacteristic*, NimBLEConnInfo& info,
                   uint16_t sub_value) override {
    const bool notifying = (sub_value & 0x0001) != 0;
    log_i("Watch %s RSC measurements",
          notifying ? "subscribed to" : "unsubscribed from");
    g_rsc.onSubscribeChanged(info.getConnHandle(), notifying);
  }
};

ServerCallbacks g_server_cb;
MeasurementCallbacks g_measurement_cb;

}  // namespace

void RscServer::begin() {
  // Garmin bonds with its sensors: accept "just works" pairing WITH bonding
  // (no PIN, no MITM). Without bonding some watches report "device may not
  // be in pairing mode".
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setSecurityAuth(config::kRscBonding, false, true);
  // GAP Appearance (0x2A01), read by the watch after connecting, must match
  // the advertised appearance.
  ble_svc_gap_device_appearance_set(rsc::kAppearanceInShoe);

  NimBLEServer* server = NimBLEDevice::createServer();
  server->setCallbacks(&g_server_cb, false);
  server->advertiseOnDisconnect(true);

  // ---- Running Speed and Cadence -------------------------------------------
  NimBLEService* rsc_svc = server->createService(NimBLEUUID(rsc::kServiceUuid));
  measurement_ = rsc_svc->createCharacteristic(
      NimBLEUUID(rsc::kMeasurementUuid), NIMBLE_PROPERTY::NOTIFY,
      rsc::kMaxMeasurementLen);
  measurement_->setCallbacks(&g_measurement_cb);

  const uint8_t feature[2] = {uint8_t(rsc::kSupportedFeatures & 0xFF),
                              uint8_t(rsc::kSupportedFeatures >> 8)};
  rsc_svc->createCharacteristic(NimBLEUUID(rsc::kFeatureUuid),
                                NIMBLE_PROPERTY::READ, sizeof feature)
      ->setValue(feature, sizeof feature);
  rsc_svc->createCharacteristic(NimBLEUUID(rsc::kSensorLocationUuid),
                                NIMBLE_PROPERTY::READ, 1)
      ->setValue(&rsc::kLocationInShoe, 1);

  // ---- Device Information ----------------------------------------------------
  NimBLEService* dis = server->createService(NimBLEUUID(uint16_t(0x180A)));
  dis->createCharacteristic(NimBLEUUID(uint16_t(0x2A29)), NIMBLE_PROPERTY::READ)
      ->setValue("SoulStride");
  dis->createCharacteristic(NimBLEUUID(uint16_t(0x2A24)), NIMBLE_PROPERTY::READ)
      ->setValue("XIAO-C6 footpod");
  dis->createCharacteristic(NimBLEUUID(uint16_t(0x2A26)), NIMBLE_PROPERTY::READ)
      ->setValue(SOULSTRIDE_FW_VERSION);

#ifdef SOULSTRIDE_FAKE_SPEED
  log_w("FAKE SPEED build: reporting a constant %.1f km/h",
        double(SOULSTRIDE_FAKE_SPEED));
#endif
  log_i("RSC server: foot pod '%s' ready", config::kDeviceName);
}

void RscServer::onSubscribeChanged(uint16_t conn_handle, bool notifying) {
  if (notifying) {
    watch_conn_.store(conn_handle);
    subscribed_.store(true);
  } else if (watch_conn_.load() == conn_handle) {
    subscribed_.store(false);
    watch_conn_.store(kNoConn);
  }
}

void RscServer::onDisconnect(uint16_t conn_handle) {
  if (watch_conn_.load() != conn_handle) return;  // an FTMS app, not the watch
  subscribed_.store(false);
  watch_conn_.store(kNoConn);
}

bool RscServer::setAdvertisingIncline(int16_t incline_tenths) {
  uint8_t raw[broadcast::kMaxAdvLen];
  size_t n;
  if (beacon_mode_ && !config::kEnableFtmsProxy) {
    // Watch connected: only the incline, from the random address.
    n = broadcast::buildBeacon(incline_tenths, raw);
  } else {
    // Everything Garmin needs sits in the primary (legacy) advertising
    // packet: flags 3 + UUID list 4 + appearance 4 + name 2+len + incline 6
    // (29 bytes). With the FTMS proxy: + 2 bytes for 0x1826 in the UUID list
    // (31 bytes), and the FTMS service data in the scan response.
    static const uint16_t kUuids[] = {rsc::kServiceUuid, ftms::kServiceUuid};
    broadcast::AdvFields f;
    f.uuids16 = kUuids;
    f.uuid_count = config::kEnableFtmsProxy ? 2 : 1;
    f.appearance = rsc::kAppearanceInShoe;
    f.name = config::kDeviceName;
    f.incline_tenths = incline_tenths;
    n = broadcast::buildAdvertisement(f, raw);
  }
  if (n == 0) {
    log_e("Advertising payload too long");
    return false;
  }
  // adv_data_ keeps its capacity after the first call, and the copy NimBLE
  // keeps reuses its own: no allocation once running.
  adv_data_.clearData();
  adv_data_.addData(raw, n);
  if (!NimBLEDevice::getAdvertising()->setAdvertisementData(adv_data_))
    return false;
  adv_incline_ = incline_tenths;
  return true;
}

void RscServer::startAdvertising() {
  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  if (config::kEnableFtmsProxy) {
    // FTMS service data: Flags (bit 0 = machine available), Fitness Machine
    // Type (bit 0 = treadmill).
    const uint8_t ftms_sd[3] = {0x01, 0x01, 0x00};
    NimBLEAdvertisementData scan;
    scan.setServiceData(NimBLEUUID(ftms::kServiceUuid), ftms_sd, sizeof ftms_sd);
    advertising->setScanResponseData(scan);
  }
  applyAdvertisingMode(false);
  log_i("Advertising '%s' (%s)", config::kDeviceName,
        config::kEnableFtmsProxy ? "foot pod + FTMS proxy" : "foot pod");
}

void RscServer::applyAdvertisingMode(bool beacon) {
  // The watch hides adverts from a sensor it has bonded, so once it is
  // connected the incline goes out from a random static address (the
  // Connect IQ field reads it there). The public address comes back as soon
  // as the watch leaves, so it can reconnect to its foot pod.
  NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
  advertising->stop();
  beacon_mode_ = beacon;
  if (beacon) {
    uint8_t rnd[6];
    broadcast::randomStaticFrom(NimBLEDevice::getAddress().getBase()->val, rnd);
    if (!NimBLEDevice::setOwnAddr(rnd) ||
        !NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM)) {
      log_e("Random address refused: incline beacon off");
      beacon_mode_ = false;
      NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC);
    }
  } else {
    NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_PUBLIC);
  }
  // With the proxy the adverts stay connectable (an FTMS app may join);
  // otherwise the beacon is non-connectable and has no scan response.
  const bool connectable = !beacon_mode_ || config::kEnableFtmsProxy;
  advertising->setConnectableMode(connectable ? BLE_GAP_CONN_MODE_UND
                                              : BLE_GAP_CONN_MODE_NON);
  advertising->enableScanResponse(config::kEnableFtmsProxy);
  setAdvertisingIncline(adv_incline_);
  // Connectable adverts need a free slot (treadmill + watch + app = 3).
  if (!connectable || NimBLEDevice::getServer()->getConnectedCount() < 2) {
    if (!advertising->start()) log_e("Advertising failed to start");
  }
  log_i("Advertising from the %s address%s", beacon_mode_ ? "random" : "public",
        beacon_mode_ ? " (incline beacon for Connect IQ)" : "");
}

void RscServer::loop(uint32_t now_ms) {
  // Advertising follows the watch (set from the NimBLE callbacks).
  const bool watch = watch_conn_.load() != kNoConn;
  if (watch != beacon_mode_) applyAdvertisingMode(watch);

  if (have_tick_ && now_ms - last_notify_ms_ < config::kRscNotifyIntervalMs)
    return;
  const float dt_s =
      have_tick_ ? float(now_ms - last_notify_ms_) / 1000.0f : 0.0f;
  last_notify_ms_ = now_ms;
  have_tick_ = true;

  const TreadmillState snap = g_state.snapshot();
  const bool fresh = snap.connected &&
                     now_ms - snap.last_update_ms < config::kStaleDataMs;

#ifdef SOULSTRIDE_FAKE_SPEED
  (void)fresh;
  const float speed = float(SOULSTRIDE_FAKE_SPEED);
  distance_.updateFromSpeed(speed, dt_s);
  const int16_t incline = broadcast::inclineTenths(true, SOULSTRIDE_FAKE_INCLINE);
#else
  const float speed = (fresh && snap.data.has_speed) ? snap.data.speed_kmh : 0;
  if (fresh && snap.data.has_distance) {
    distance_.updateFromTreadmill(snap.data.distance_m);  // preferred
  } else if (!(snap.features.machine & ftms::kFeatTotalDistance)) {
    // Only integrate when the treadmill can't count distance itself;
    // otherwise a gap in its data would be counted twice.
    distance_.updateFromSpeed(speed, dt_s);
  }
  const int16_t incline =
      broadcast::inclineTenths(fresh && snap.data.has_incline, snap.data.incline_pct);
#endif
  // Connect IQ field: the incline rides in the adverts, rewritten on change.
  if (incline != adv_incline_) setAdvertisingIncline(incline);

  // Keep notifying (speed 0 when the treadmill is gone) so the watch keeps
  // the sensor instead of dropping it. NimBLE only sends to subscribed
  // centrals (watch, and an FTMS app that also reads RSC), so no gating on
  // watchConnected(), which is only a best-effort hint for the LED.
  rsc::Measurement m;
  m.speed_kmh = speed;
  m.cadence_spm = g_stride.cadence(speed);
  m.running = g_stride.running(speed);
  m.stride_m = g_stride.stride(speed);
  m.distance_m = distance_.meters();
  uint8_t buf[rsc::kMaxMeasurementLen];
  const size_t n = rsc::encodeMeasurement(m, buf);
  measurement_->notify(buf, n);
}

}  // namespace soulstride
