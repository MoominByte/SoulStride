// SoulStride — FTMS client (BLE central) — SKELETON, to be implemented in
// Phase 1 by Claude Code. The protocol decoding is done and unit-tested in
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
//     NOTE: some treadmills split one record across several notifications
//     using the More Data bit (bit 0 = 1 => no speed in this packet). Merge
//     fields into the stored record instead of overwriting with zeros.
//
//  Control writes: build bytes with ftms::encode*() and
//     chr->writeValue(buf, n, /*response=*/true). Track the response via the
//     indication (ftms::parseControlResponse). requestControl() must succeed
//     (ResultCode::Success) before any other opcode.

#include "ftms_client.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include "../config.h"
#include "../treadmill_state.h"
#include "ftms.h"

namespace soulstride {

FtmsClient g_ftms;

void FtmsClient::begin() {
  phase_ = Phase::Scanning;
  phase_since_ms_ = millis();
  // TODO(phase1): configure NimBLEScan + callbacks and start scanning.
  log_i("FTMS client: scanning for treadmill (TODO phase 1)");
}

void FtmsClient::loop(uint32_t now_ms) {
  (void)now_ms;
  // TODO(phase1): state machine described at the top of this file.
}

bool FtmsClient::connected() const { return phase_ == Phase::Ready; }

bool FtmsClient::requestControl() { return false; }    // TODO(phase2)
bool FtmsClient::setTargetSpeed(float) { return false; }   // TODO(phase2)
bool FtmsClient::setTargetIncline(float) { return false; } // TODO(phase2)
bool FtmsClient::start() { return false; }             // TODO(phase2)
bool FtmsClient::pause() { return false; }             // TODO(phase2)
bool FtmsClient::stop() { return false; }              // TODO(phase2)

}  // namespace soulstride
