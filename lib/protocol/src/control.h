// SoulStride — FTMS Control Point command queue (pure logic, no BLE).
//
// Producers (web UI, MQTT, workout player) only express intent:
//   setSpeedTarget / setInclineTarget / requestStart / requestPause / requestStop.
// The BLE driver asks nextWrite() for the next bytes to write to 0x2AD9 and
// feeds back the indications (onResponse) and the clock (poll).
//
// Safety guarantees enforced here, whatever the producer does:
//   - every speed / incline value written is clamped by SafetyGovernor at the
//     moment it is sent (range + max step vs. the belt's measured value);
//   - Start is only sent with a recent local confirmation;
//   - speed / incline are only sent while the belt is running (a stopped belt
//     only ever moves through Start), and a belt that stops (console, safety
//     key, pause) drops the targets so a later Start never resumes them;
//   - Pause / Stop pre-empt everything else and are retried on failure;
//   - one command in flight at a time, 3 s response timeout;
//   - Request Control is always sent first (and again after a refusal).
#pragma once

#include <cstddef>
#include <cstdint>

#include "ftms.h"
#include "safety.h"

namespace soulstride {

enum class ControlOp : uint8_t {
  None, RequestControl, SetSpeed, SetIncline, Start, Pause, Stop
};
enum class ControlOutcome : uint8_t { Success, Failed, Timeout, Refused };

struct ControlEvent {
  ControlOp op = ControlOp::None;
  ControlOutcome outcome = ControlOutcome::Failed;
  float value = 0;  // speed (km/h) or incline (%) for SetSpeed / SetIncline
};

// What the treadmill currently reports (from Treadmill Data / Machine Status).
struct MachineView {
  float speed_kmh = 0;
  float incline_pct = 0;
  bool belt_running = false;
};

class ControlQueue {
 public:
  static constexpr uint32_t kResponseTimeoutMs = 3000;
  static constexpr uint32_t kRampIntervalMs = 1000;
  static constexpr uint8_t kMaxHaltAttempts = 3;  // Pause / Stop
  static constexpr size_t kEventCapacity = 8;
  static constexpr size_t kMaxWriteLen = 3;

  explicit ControlQueue(const SafetyGovernor& governor,
                        float speed_step_kmh = 0.1f,
                        float incline_step_pct = 1.0f);

  // ---- Producers ------------------------------------------------------------
  // Targets persist until reached, replaced, or cleared by Pause / Stop.
  void setSpeedTarget(float kmh);
  void setInclineTarget(float pct);
  void clearTargets();
  // False (and nothing queued) without a recent local confirmation.
  bool requestStart(uint32_t now_ms);
  void requestPause();
  void requestStop();  // supersedes a pending Pause

  // ---- Driver ---------------------------------------------------------------
  // Writes the next Control Point command into `buf` (>= kMaxWriteLen) and
  // returns its length, or 0 when there is nothing to send now.
  size_t nextWrite(uint32_t now_ms, const MachineView& m, uint8_t* buf);
  void onResponse(const ftms::ControlResponse& r, uint32_t now_ms);
  void poll(uint32_t now_ms);
  // Link to the treadmill lost: forget control, pending commands and targets.
  void reset();

  // ---- Introspection ----------------------------------------------------------
  bool controlGranted() const { return granted_; }
  bool inFlight() const { return in_flight_ != ControlOp::None; }
  ControlOp inFlightOp() const { return in_flight_; }
  bool hasSpeedTarget() const { return has_speed_target_; }
  float speedTarget() const { return speed_target_; }
  bool hasInclineTarget() const { return has_incline_target_; }
  float inclineTarget() const { return incline_target_; }
  bool haltPending() const { return pause_pending_ || stop_pending_; }
  // Completed commands, oldest first. Returns false when empty.
  bool popEvent(ControlEvent& e);

 private:
  size_t send(ControlOp op, float value, uint32_t now_ms, uint8_t* buf);
  void finish(ControlOutcome outcome, uint32_t now_ms);
  void requeueHalt(ControlOp op);
  void dropAll(ControlOutcome why);
  void pushEvent(ControlOp op, ControlOutcome o, float value);
  float roundSpeed(float v) const;
  float roundIncline(float v) const;

  const SafetyGovernor& gov_;
  float speed_step_;
  float incline_step_;

  bool granted_ = false;
  bool start_pending_ = false;
  bool pause_pending_ = false;
  bool stop_pending_ = false;
  uint8_t halt_attempts_ = 0;

  bool has_speed_target_ = false;
  float speed_target_ = 0;
  bool has_incline_target_ = false;
  float incline_target_ = 0;
  bool has_last_speed_ = false;
  float last_speed_ = 0;  // last value written (not necessarily reached)
  bool has_last_incline_ = false;
  float last_incline_ = 0;
  uint32_t last_ramp_ms_ = 0;
  bool ramped_once_ = false;
  bool belt_was_running_ = false;

  ControlOp in_flight_ = ControlOp::None;
  float in_flight_value_ = 0;
  uint32_t sent_ms_ = 0;

  ControlEvent events_[kEventCapacity];
  size_t ev_head_ = 0;
  size_t ev_count_ = 0;
};

}  // namespace soulstride
