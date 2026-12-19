// SoulStride — FTMS client (BLE central). Phase 1: read-only. The protocol
// decoding is done and unit-tested in
// lib/protocol (ftms.h); this file only does the NimBLE plumbing.
//
// Implementation plan (NimBLE-Arduino 2.x API — verify names against the
// installed version's examples: NimBLE_Client, NimBLE_Async_Client):
//
//  begin():
//   - NimBLEDevice::init(config::kDeviceName) is called once in main.cpp.
//   - Create NimBLEScan, active scan, callbacks -> onResult():
//       match isAdvertisingService(NimBLEUUID((uint16_t)0x1826)) and optional
//       config::kTreadmillNamePrefix / kTreadmillAddress. On match: stop scan,
//       remember the NimBLEAdvertisedDevice address, phase_ = Connecting.
//
//  loop():
//   - Connecting: NimBLEDevice::createClient(); client->connect(addr).
//     Stop scanning before connecting (single radio, see docs/01-architecture.md).
//   - Discovering: getService(0x1826); read 0x2ACC (parseFeatures), 0x2AD4,
//     0x2AD5 (parseSpeedRange / parseInclineRange) -> g_state.setCapabilities.
//     Subscribe notify 0x2ACD -> onTreadmillData(); optionally 0x2ADA status.
//     If config::kEnableControl: subscribe INDICATE on 0x2AD9 (required BEFORE
//     any write) -> onControlResponse().
//   - Ready: watchdog — if no 0x2ACD notification for 5 s, disconnect.
//   - On disconnect callback: g_state.setConnected(false), phase_ = Backoff,
//     exponential backoff 1 s -> 30 s max, then Scanning again.
//
//  onTreadmillData(data,len):
//     ftms::TreadmillData d;
//     ftms::parseTreadmillData(data, len, d, config::kPaceIsUint16);
//     g_state.update(d, millis());
//     StateStore::update merges partial notifications (the T3S Plus sends
//     0x068D without speed, then 0x2000 with speed only, every second).
//
//  Control writes: build bytes with ftms::encode*() and
//     chr->writeValue(buf, n, /*response=*/true). Track the response via the
//     indication (ftms::parseControlResponse). requestControl() must succeed
//     (ResultCode::Success) before any other opcode.

#include "ftms_client.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include <cstring>
#include <strings.h>

#include "../config.h"
#include "../treadmill_state.h"
#include "ftms.h"

namespace soulstride {

FtmsClient g_ftms;

namespace {

constexpr uint32_t kBackoffMinMs = 1000;
constexpr uint32_t kBackoffMaxMs = 30000;
constexpr uint32_t kConnectTimeoutMs = 5000;

// Parsed once from config::kTreadmillAddress; empty = match on name / service.
bool g_have_target = false;
uint8_t g_target[6] = {};  // NimBLE byte order (LSB first)

bool parseMac(const char* s, uint8_t out[6]) {
  if (!s || std::strlen(s) != 17) return false;
  for (int i = 0; i < 6; ++i) {
    char hex[3] = {s[i * 3], s[i * 3 + 1], 0};
    char* end = nullptr;
    const long v = std::strtol(hex, &end, 16);
    if (end != hex + 2) return false;
    out[5 - i] = uint8_t(v);  // string is MSB first
  }
  return true;
}

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    if (!dev->isAdvertisingService(NimBLEUUID(ftms::kServiceUuid))) return;
    const NimBLEAddress& a = dev->getAddress();
    if (g_have_target) {
      if (std::memcmp(a.getVal(), g_target, 6) != 0) return;
    } else if (config::kTreadmillNamePrefix[0] != '\0') {
      // Only reached when no fixed address is configured.
      const std::string name = dev->getName();
      if (strncasecmp(name.c_str(), config::kTreadmillNamePrefix,
                      std::strlen(config::kTreadmillNamePrefix)) != 0)
        return;
    }
    NimBLEDevice::getScan()->stop();  // single radio: stop before connect
    g_ftms.onFound(a.getVal(), a.getType());
  }
  void onScanEnd(const NimBLEScanResults&, int) override {}
};

class ClientCallbacks : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*, int reason) override {
    log_w("Treadmill disconnected (reason %d)", reason);
    g_ftms.onDisconnected();
  }
};

ScanCallbacks g_scan_cb;
ClientCallbacks g_client_cb;

void onTreadmillData(NimBLERemoteCharacteristic*, uint8_t* data, size_t len,
                     bool) {
  ftms::TreadmillData d;
  if (!ftms::parseTreadmillData(data, len, d, config::kPaceIsUint16))
    log_w("Treadmill Data truncated (%u bytes, flags 0x%04X)", unsigned(len),
          d.flags);
  const uint32_t now = millis();
  g_state.update(d, now);
  g_ftms.onData(now);
}

void onMachineStatus(NimBLERemoteCharacteristic*, uint8_t* data, size_t len,
                     bool) {
  if (len >= 1) log_i("Machine status 0x%02X (%u bytes)", data[0], unsigned(len));
}

void onTrainingStatus(NimBLERemoteCharacteristic*, uint8_t* data, size_t len,
                      bool) {
  if (len >= 2) log_i("Training status 0x%02X", data[1]);
}

template <typename T, typename Parse>
bool readInto(NimBLERemoteService* svc, uint16_t uuid, T& out, Parse parse) {
  NimBLERemoteCharacteristic* c = svc->getCharacteristic(NimBLEUUID(uuid));
  if (!c || !c->canRead()) return false;
  const NimBLEAttValue v = c->readValue();
  return parse(v.data(), v.length(), out);
}

}  // namespace

void FtmsClient::begin() {
  g_have_target = parseMac(config::kTreadmillAddress, g_target);
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&g_scan_cb, false);
  scan->setActiveScan(true);  // the name is in the scan response on some units
  scan->setInterval(100);
  scan->setWindow(60);  // leave air time for the watch link and advertising
  enter(Phase::Scanning, millis());
  log_i("FTMS client: scanning for treadmill (%s)",
        g_have_target ? config::kTreadmillAddress : config::kTreadmillNamePrefix);
}

void FtmsClient::onFound(const uint8_t addr[6], uint8_t addr_type) {
  if (found_.load()) return;
  std::memcpy(peer_addr_, addr, 6);
  peer_type_ = addr_type;
  found_.store(true);
}

void FtmsClient::enter(Phase p, uint32_t now_ms) {
  phase_ = p;
  phase_since_ms_ = now_ms;
  if (p == Phase::Scanning) startScan();
}

void FtmsClient::startScan() {
  found_.store(false);
  NimBLEDevice::getScan()->start(0, false, true);  // 0 = until stopped
}

void FtmsClient::dropLink(uint32_t now_ms, const char* why) {
  log_w("Treadmill link down: %s; retry in %lu ms", why,
        static_cast<unsigned long>(backoff_ms_));
  g_state.setConnected(false);
  if (client_ && client_->isConnected()) client_->disconnect();
  enter(Phase::Backoff, now_ms);
}

void FtmsClient::loop(uint32_t now_ms) {
  switch (phase_) {
    case Phase::Idle:
      break;

    case Phase::Scanning:
      if (found_.load()) enter(Phase::Connecting, now_ms);
      break;

    case Phase::Connecting: {
      if (!client_) {
        client_ = NimBLEDevice::createClient();
        client_->setClientCallbacks(&g_client_cb, false);
        client_->setConnectTimeout(kConnectTimeoutMs);
        // 30-50 ms interval: plenty for 2 notifications/s, kind to the radio.
        client_->setConnectionParams(24, 40, 0, 400);
      }
      ble_addr_t base;
      base.type = peer_type_;
      std::memcpy(base.val, peer_addr_, 6);
      const NimBLEAddress addr(base);
      link_lost_.store(false);
      log_i("Connecting to treadmill %s", addr.toString().c_str());
      if (!client_->connect(addr)) {  // blocking, up to kConnectTimeoutMs
        dropLink(millis(), "connect failed");
        break;
      }
      enter(Phase::Discovering, millis());
      break;
    }

    case Phase::Discovering:
      if (!discover()) {
        dropLink(millis(), "FTMS discovery failed");
        break;
      }
      last_data_ms_.store(millis());
      g_state.setConnected(true);
      backoff_ms_ = kBackoffMinMs;
      enter(Phase::Ready, millis());
      log_i("Treadmill ready");
      break;

    case Phase::Ready:
      if (link_lost_.load()) {
        dropLink(now_ms, "disconnected");
      } else if (now_ms - last_data_ms_.load() > config::kTreadmillWatchdogMs) {
        dropLink(now_ms, "no data (watchdog)");
      }
      break;

    case Phase::Backoff:
      if (now_ms - phase_since_ms_ >= backoff_ms_) {
        backoff_ms_ = backoff_ms_ * 2 > kBackoffMaxMs ? kBackoffMaxMs
                                                      : backoff_ms_ * 2;
        enter(Phase::Scanning, now_ms);
      }
      break;
  }
}

bool FtmsClient::discover() {
  NimBLERemoteService* svc = client_->getService(NimBLEUUID(ftms::kServiceUuid));
  if (!svc) {
    log_e("FTMS service 0x1826 not found");
    return false;
  }

  ftms::Features features;
  ftms::SpeedRange speed;
  ftms::InclineRange incline;
  readInto(svc, ftms::kFeatureUuid, features, ftms::parseFeatures);
  const bool have_ranges =
      readInto(svc, ftms::kSupportedSpeedRangeUuid, speed, ftms::parseSpeedRange) &&
      readInto(svc, ftms::kSupportedInclineRangeUuid, incline,
               ftms::parseInclineRange);
  g_state.setCapabilities(features, speed, incline, have_ranges);
  log_i("FTMS features machine=0x%08lX target=0x%08lX", 
        static_cast<unsigned long>(features.machine),
        static_cast<unsigned long>(features.target));
  if (have_ranges)
    log_i("Speed %.1f-%.1f km/h, incline %.0f-%.0f %%", double(speed.min_kmh),
          double(speed.max_kmh), double(incline.min_pct), double(incline.max_pct));

  NimBLERemoteCharacteristic* data =
      svc->getCharacteristic(NimBLEUUID(ftms::kTreadmillDataUuid));
  if (!data || !data->canNotify() || !data->subscribe(true, onTreadmillData)) {
    log_e("Cannot subscribe to Treadmill Data 0x2ACD");
    return false;
  }
  NimBLERemoteCharacteristic* status =
      svc->getCharacteristic(NimBLEUUID(ftms::kMachineStatusUuid));
  if (status && status->canNotify()) status->subscribe(true, onMachineStatus);
  // The T3S Plus notifies 0x2AD3 on start even when nobody subscribed
  // ("unknown handle" warning); subscribe so it is handled and logged.
  NimBLERemoteCharacteristic* training =
      svc->getCharacteristic(NimBLEUUID(ftms::kTrainingStatusUuid));
  if (training && training->canNotify())
    training->subscribe(true, onTrainingStatus);

  // Phase 2: if config::kEnableControl, subscribe INDICATE on 0x2AD9 here,
  // before any write, then send Request Control.
  return true;
}

bool FtmsClient::connected() const { return phase_ == Phase::Ready; }

bool FtmsClient::requestControl() { return false; }    // TODO(phase2)
bool FtmsClient::setTargetSpeed(float) { return false; }   // TODO(phase2)
bool FtmsClient::setTargetIncline(float) { return false; } // TODO(phase2)
bool FtmsClient::start() { return false; }             // TODO(phase2)
bool FtmsClient::pause() { return false; }             // TODO(phase2)
bool FtmsClient::stop() { return false; }              // TODO(phase2)

}  // namespace soulstride
