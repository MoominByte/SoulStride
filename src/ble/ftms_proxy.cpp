#include "ftms_proxy.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include <cstring>

#include "../app.h"
#include "../commands.h"
#include "../config.h"
#include "../treadmill_state.h"
#include "ftms.h"
#include "ftms_client.h"

namespace soulstride {

FtmsProxy g_proxy;

namespace {

class ControlPointCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    const NimBLEAttValue& v = c->getValue();
    g_proxy.onControlWrite(info.getConnHandle(), v.data(), v.length());
  }
};
ControlPointCallbacks g_cp_cb;

void putU16(uint8_t* b, uint16_t v) {
  b[0] = uint8_t(v & 0xFF);
  b[1] = uint8_t(v >> 8);
}

}  // namespace

void FtmsProxy::begin(NimBLEServer* server) {
  using P = NIMBLE_PROPERTY;
  NimBLEService* svc = server->createService(NimBLEUUID(ftms::kServiceUuid));

  // Feature: what this proxy reports, and what it accepts as targets.
  uint8_t feat[8] = {};
  const uint32_t machine = config::kProxyMachineFeatures;
  const uint32_t target =
      config::kEnableControl ? (ftms::kTargetSpeed | ftms::kTargetInclination) : 0;
  for (int i = 0; i < 4; ++i) {
    feat[i] = uint8_t(machine >> (8 * i));
    feat[4 + i] = uint8_t(target >> (8 * i));
  }
  svc->createCharacteristic(NimBLEUUID(ftms::kFeatureUuid), P::READ, sizeof feat)
      ->setValue(feat, sizeof feat);

  // Ranges = the governor's limits (never wider than the T3S Plus).
  const SafetyLimits& l = config::kSafety;
  uint8_t sr[6], ir[6];
  putU16(sr, uint16_t(l.min_speed_kmh * 100 + 0.5f));
  putU16(sr + 2, uint16_t(l.max_speed_kmh * 100 + 0.5f));
  putU16(sr + 4, uint16_t(config::kSpeedStepKmh * 100 + 0.5f));
  putU16(ir, uint16_t(int16_t(l.min_incline_pct * 10)));
  putU16(ir + 2, uint16_t(int16_t(l.max_incline_pct * 10)));
  putU16(ir + 4, uint16_t(config::kInclineStepPct * 10 + 0.5f));
  svc->createCharacteristic(NimBLEUUID(ftms::kSupportedSpeedRangeUuid), P::READ, 6)
      ->setValue(sr, 6);
  svc->createCharacteristic(NimBLEUUID(ftms::kSupportedInclineRangeUuid), P::READ, 6)
      ->setValue(ir, 6);

  data_ = svc->createCharacteristic(NimBLEUUID(ftms::kTreadmillDataUuid),
                                    P::NOTIFY, ftms::kTreadmillDataMax);
  const uint8_t training[2] = {0x00, 0x01};  // flags, "idle"
  svc->createCharacteristic(NimBLEUUID(ftms::kTrainingStatusUuid),
                            P::READ | P::NOTIFY, 2)
      ->setValue(training, 2);
  status_ = svc->createCharacteristic(NimBLEUUID(ftms::kMachineStatusUuid),
                                      P::NOTIFY, 3);
  cp_ = svc->createCharacteristic(NimBLEUUID(ftms::kControlPointUuid),
                                  P::WRITE | P::INDICATE, 8);
  cp_->setCallbacks(&g_cp_cb);
  ready_ = true;
  log_i("FTMS proxy service ready (control %s)",
        config::kEnableControl ? "on" : "off");
}

void FtmsProxy::onControlWrite(uint16_t conn, const uint8_t* data, size_t len) {
  Event e;
  e.conn = conn;
  e.len = uint8_t(len > sizeof e.data ? sizeof e.data : len);
  if (len > sizeof e.data) e.len = 0;  // oversize: answered as invalid
  if (e.len) std::memcpy(e.data, data, e.len);
  if (!mail_.push(e)) log_w("proxy: mailbox full, write dropped");
}

void FtmsProxy::onDisconnect(uint16_t conn) {
  Event e;
  e.conn = conn;
  e.disconnect = true;
  mail_.push(e);
}

void FtmsProxy::relayMachineStatus(const uint8_t* data, size_t len) {
  if (len == 0) return;
  const size_t n = len > 3 ? 3 : len;
  uint32_t v = (1u << 31) | (uint32_t(n) << 24);
  for (size_t i = 0; i < n; ++i) v |= uint32_t(data[i]) << (8 * i);
  status_slot_.store(v);
}

void FtmsProxy::respond(uint16_t conn, uint8_t opcode, uint8_t result) {
  uint8_t b[3];
  ftms::encodeControlResponse(b, opcode, ftms::ResultCode(result));
  cp_->indicate(b, sizeof b, conn);
}

void FtmsProxy::handleWrite(const Event& e, uint32_t now_ms) {
  using RC = ftms::ResultCode;
  ftms::ControlRequest q;
  bool bad = false;
  if (e.len == 0 || !ftms::parseControlRequest(e.data, e.len, q, bad)) {
    respond(e.conn, e.len ? e.data[0] : 0, uint8_t(RC::InvalidParameter));
    return;
  }
  const uint8_t op = uint8_t(q.op);
  if (bad) {
    respond(e.conn, op, uint8_t(RC::InvalidParameter));
    return;
  }

  if (q.op == ftms::OpCode::RequestControl) {
    if (!config::kEnableControl) {
      respond(e.conn, op, uint8_t(RC::ControlNotPermitted));
    } else if (!g_ftms.controlAvailable()) {
      respond(e.conn, op, uint8_t(RC::OperationFailed));
    } else {
      if (controller_ != e.conn)
        log_i("proxy: app %u now controls the treadmill", e.conn);
      controller_ = e.conn;
      respond(e.conn, op, uint8_t(RC::Success));
    }
    return;
  }

  const bool known = q.op == ftms::OpCode::Reset ||
                     q.op == ftms::OpCode::SetTargetSpeed ||
                     q.op == ftms::OpCode::SetTargetInclination ||
                     q.op == ftms::OpCode::StartOrResume ||
                     q.op == ftms::OpCode::StopOrPause;
  if (!known) {
    respond(e.conn, op, uint8_t(RC::NotSupported));
    return;
  }
  if (controller_ != e.conn) {  // FTMS: Request Control first
    respond(e.conn, op, uint8_t(RC::ControlNotPermitted));
    return;
  }

  Command c;
  switch (q.op) {
    case ftms::OpCode::Reset:
      controller_ = kNoConn;  // releases control, nothing else
      respond(e.conn, op, uint8_t(RC::Success));
      return;
    case ftms::OpCode::SetTargetSpeed:
      c.kind = CommandKind::Speed;
      c.value = q.value;
      break;
    case ftms::OpCode::SetTargetInclination:
      c.kind = CommandKind::Incline;
      c.value = q.value;
      break;
    case ftms::OpCode::StartOrResume:
      if (!g_safety.startAllowed(now_ms)) {
        log_w("proxy: start refused, press BOOT first");
        respond(e.conn, op, uint8_t(RC::ControlNotPermitted));
        return;
      }
      c.kind = CommandKind::Start;
      break;
    case ftms::OpCode::StopOrPause:
      c.kind = q.stop == ftms::StopKind::Pause ? CommandKind::Pause
                                               : CommandKind::Stop;
      break;
    default:
      break;
  }
  const char* refused = applyCommand(c, now_ms);  // clamps via ControlQueue
  respond(e.conn, op, uint8_t(refused ? RC::OperationFailed : RC::Success));
}

void FtmsProxy::loop(uint32_t now_ms) {
  if (!ready_) return;

  Event e;
  while (mail_.pop(e)) {
    if (e.disconnect) {
      if (e.conn == controller_) {
        log_w("proxy: controlling app disconnected -> pausing belt");
        g_ftms.pause();
        controller_ = kNoConn;
      }
      continue;
    }
    handleWrite(e, now_ms);
  }

  const uint32_t st = status_slot_.exchange(0);
  if (st & (1u << 31)) {
    const uint8_t n = uint8_t((st >> 24) & 0x3);
    const uint8_t b[3] = {uint8_t(st), uint8_t(st >> 8), uint8_t(st >> 16)};
    status_->notify(b, n);
  }

  if (now_ms - last_data_ms_ >= 1000) {
    last_data_ms_ = now_ms;
    const TreadmillState s = g_state.snapshot();
    if (s.connected) {
      uint8_t b[ftms::kTreadmillDataMax];
      data_->notify(b, ftms::encodeTreadmillData(s.data, b));
    }
  }
}

}  // namespace soulstride
