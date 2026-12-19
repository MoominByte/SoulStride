#include "control.h"

#include <cmath>

namespace soulstride {

namespace {

ftms::OpCode opcodeOf(ControlOp op) {
  switch (op) {
    case ControlOp::RequestControl: return ftms::OpCode::RequestControl;
    case ControlOp::SetSpeed: return ftms::OpCode::SetTargetSpeed;
    case ControlOp::SetIncline: return ftms::OpCode::SetTargetInclination;
    case ControlOp::Start: return ftms::OpCode::StartOrResume;
    case ControlOp::Pause:
    case ControlOp::Stop: return ftms::OpCode::StopOrPause;
    case ControlOp::None: break;
  }
  return ftms::OpCode::ResponseCode;  // never matches a request
}

float clampTo(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

}  // namespace

ControlQueue::ControlQueue(const SafetyGovernor& governor, float speed_step_kmh,
                           float incline_step_pct)
    : gov_(governor),
      speed_step_(speed_step_kmh > 0 ? speed_step_kmh : 0.1f),
      incline_step_(incline_step_pct > 0 ? incline_step_pct : 1.0f) {}

float ControlQueue::roundSpeed(float v) const {
  const SafetyLimits& l = gov_.limits();
  return clampTo(std::round(v / speed_step_) * speed_step_, l.min_speed_kmh,
                 l.max_speed_kmh);
}

float ControlQueue::roundIncline(float v) const {
  const SafetyLimits& l = gov_.limits();
  return clampTo(std::round(v / incline_step_) * incline_step_,
                 l.min_incline_pct, l.max_incline_pct);
}

void ControlQueue::setSpeedTarget(float kmh) {
  speed_target_ = roundSpeed(kmh);
  has_speed_target_ = true;
}

void ControlQueue::setInclineTarget(float pct) {
  incline_target_ = roundIncline(pct);
  has_incline_target_ = true;
}

void ControlQueue::clearTargets() {
  has_speed_target_ = false;
  has_incline_target_ = false;
}

bool ControlQueue::requestStart(uint32_t now_ms) {
  if (!gov_.startAllowed(now_ms) || haltPending()) return false;
  start_pending_ = true;
  return true;
}

void ControlQueue::requestPause() {
  start_pending_ = false;
  if (stop_pending_) return;  // Stop already covers it
  if (!pause_pending_) halt_attempts_ = 0;
  pause_pending_ = true;
}

void ControlQueue::requestStop() {
  start_pending_ = false;
  pause_pending_ = false;
  if (!stop_pending_) halt_attempts_ = 0;
  stop_pending_ = true;
}

size_t ControlQueue::send(ControlOp op, float value, uint32_t now_ms,
                          uint8_t* buf) {
  size_t n = 0;
  switch (op) {
    case ControlOp::RequestControl: n = ftms::encodeRequestControl(buf); break;
    case ControlOp::SetSpeed: n = ftms::encodeSetTargetSpeed(buf, value); break;
    case ControlOp::SetIncline:
      n = ftms::encodeSetTargetInclination(buf, value);
      break;
    case ControlOp::Start: n = ftms::encodeStartOrResume(buf); break;
    case ControlOp::Pause:
      n = ftms::encodeStopOrPause(buf, ftms::StopKind::Pause);
      break;
    case ControlOp::Stop:
      n = ftms::encodeStopOrPause(buf, ftms::StopKind::Stop);
      break;
    case ControlOp::None: return 0;
  }
  in_flight_ = op;
  in_flight_value_ = value;
  sent_ms_ = now_ms;
  return n;
}

size_t ControlQueue::nextWrite(uint32_t now_ms, const MachineView& m,
                               uint8_t* buf) {
  // Belt not running (never started, console stop, safety key, pause): hold
  // no targets, so a later Start never ramps to a value asked while stopped.
  // Producers must wait for the belt to move before asking for a speed.
  if (!m.belt_running) {
    clearTargets();
    has_last_speed_ = has_last_incline_ = false;
  }
  belt_was_running_ = m.belt_running;

  if (inFlight()) return 0;

  // Compute the ramp step now: every value goes through the governor.
  bool want_speed = false, want_incline = false;
  float speed_cmd = 0, incline_cmd = 0;
  const bool ramp_due =
      !ramped_once_ || now_ms - last_ramp_ms_ >= kRampIntervalMs;
  if (m.belt_running && ramp_due) {
    if (has_speed_target_) {
      speed_cmd = roundSpeed(gov_.clampSpeed(speed_target_, m.speed_kmh));
      want_speed = !has_last_speed_ ||
                   std::fabs(speed_cmd - last_speed_) >= speed_step_ / 2;
      if (!want_speed &&
          std::fabs(last_speed_ - speed_target_) < speed_step_ / 2)
        has_speed_target_ = false;  // reached
    }
    if (has_incline_target_) {
      incline_cmd =
          roundIncline(gov_.clampIncline(incline_target_, m.incline_pct));
      want_incline = !has_last_incline_ ||
                     std::fabs(incline_cmd - last_incline_) >= incline_step_ / 2;
      if (!want_incline &&
          std::fabs(last_incline_ - incline_target_) < incline_step_ / 2)
        has_incline_target_ = false;
    }
  }

  const bool anything = stop_pending_ || pause_pending_ || start_pending_ ||
                        want_speed || want_incline;
  if (!anything) return 0;
  if (!granted_) return send(ControlOp::RequestControl, 0, now_ms, buf);

  if (stop_pending_) {
    stop_pending_ = false;
    ++halt_attempts_;
    return send(ControlOp::Stop, 0, now_ms, buf);
  }
  if (pause_pending_) {
    pause_pending_ = false;
    ++halt_attempts_;
    return send(ControlOp::Pause, 0, now_ms, buf);
  }
  if (start_pending_) {
    start_pending_ = false;
    if (!gov_.startAllowed(now_ms)) {  // confirmation expired while queued
      pushEvent(ControlOp::Start, ControlOutcome::Refused, 0);
      return 0;
    }
    return send(ControlOp::Start, 0, now_ms, buf);
  }
  last_ramp_ms_ = now_ms;
  ramped_once_ = true;
  if (want_speed) {
    last_speed_ = speed_cmd;
    has_last_speed_ = true;
    return send(ControlOp::SetSpeed, speed_cmd, now_ms, buf);
  }
  last_incline_ = incline_cmd;
  has_last_incline_ = true;
  return send(ControlOp::SetIncline, incline_cmd, now_ms, buf);
}

void ControlQueue::onResponse(const ftms::ControlResponse& r,
                              uint32_t now_ms) {
  if (!inFlight() || r.request != opcodeOf(in_flight_)) return;  // stale
  const ControlOp op = in_flight_;

  if (r.result == ftms::ResultCode::Success) {
    if (op == ControlOp::RequestControl) granted_ = true;
    if (op == ControlOp::Pause || op == ControlOp::Stop) {
      clearTargets();
      has_last_speed_ = has_last_incline_ = false;
      halt_attempts_ = 0;
    }
    finish(ControlOutcome::Success, now_ms);
    return;
  }

  if (op == ControlOp::RequestControl) {  // treadmill refuses control
    finish(ControlOutcome::Refused, now_ms);
    dropAll(ControlOutcome::Refused);
    return;
  }
  if (r.result == ftms::ResultCode::ControlNotPermitted) {
    granted_ = false;  // ask again, then retry the command
    if (op == ControlOp::Start) start_pending_ = true;
  }
  if (op == ControlOp::SetSpeed) has_last_speed_ = false;
  if (op == ControlOp::SetIncline) has_last_incline_ = false;
  if (r.result == ftms::ResultCode::InvalidParameter ||
      r.result == ftms::ResultCode::NotSupported) {
    if (op == ControlOp::SetSpeed) has_speed_target_ = false;   // no loop
    if (op == ControlOp::SetIncline) has_incline_target_ = false;
  }
  requeueHalt(op);
  finish(ControlOutcome::Failed, now_ms);
}

void ControlQueue::poll(uint32_t now_ms) {
  if (!inFlight() || now_ms - sent_ms_ < kResponseTimeoutMs) return;
  const ControlOp op = in_flight_;
  if (op == ControlOp::SetSpeed) has_last_speed_ = false;
  if (op == ControlOp::SetIncline) has_last_incline_ = false;
  requeueHalt(op);
  finish(ControlOutcome::Timeout, now_ms);
  if (op == ControlOp::RequestControl) dropAll(ControlOutcome::Timeout);
}

void ControlQueue::requeueHalt(ControlOp op) {
  if (halt_attempts_ >= kMaxHaltAttempts) return;
  if (op == ControlOp::Stop) stop_pending_ = true;
  if (op == ControlOp::Pause && !stop_pending_) pause_pending_ = true;
}

void ControlQueue::finish(ControlOutcome outcome, uint32_t) {
  pushEvent(in_flight_, outcome, in_flight_value_);
  in_flight_ = ControlOp::None;
}

void ControlQueue::dropAll(ControlOutcome why) {
  if (stop_pending_) pushEvent(ControlOp::Stop, why, 0);
  if (pause_pending_) pushEvent(ControlOp::Pause, why, 0);
  if (start_pending_) pushEvent(ControlOp::Start, why, 0);
  start_pending_ = pause_pending_ = stop_pending_ = false;
  clearTargets();
}

void ControlQueue::reset() {
  granted_ = false;
  in_flight_ = ControlOp::None;
  start_pending_ = pause_pending_ = stop_pending_ = false;
  halt_attempts_ = 0;
  clearTargets();
  has_last_speed_ = has_last_incline_ = false;
  ramped_once_ = false;
  belt_was_running_ = false;
}

void ControlQueue::pushEvent(ControlOp op, ControlOutcome o, float value) {
  const size_t idx = (ev_head_ + ev_count_) % kEventCapacity;
  events_[idx] = ControlEvent{op, o, value};
  if (ev_count_ < kEventCapacity) {
    ++ev_count_;
  } else {
    ev_head_ = (ev_head_ + 1) % kEventCapacity;  // drop the oldest
  }
}

bool ControlQueue::popEvent(ControlEvent& e) {
  if (ev_count_ == 0) return false;
  e = events_[ev_head_];
  ev_head_ = (ev_head_ + 1) % kEventCapacity;
  --ev_count_;
  return true;
}

}  // namespace soulstride
