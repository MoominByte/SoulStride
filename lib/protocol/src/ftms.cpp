#include "ftms.h"

#include <cmath>

namespace soulstride {
namespace ftms {
namespace {

// Little-endian cursor that refuses to read past the end.
class Reader {
 public:
  Reader(const uint8_t* d, size_t n) : d_(d), n_(n) {}
  bool ok() const { return ok_; }
  bool need(size_t k) {
    if (pos_ + k > n_) ok_ = false;
    return ok_;
  }
  uint8_t u8() { return need(1) ? d_[pos_++] : 0; }
  uint16_t u16() {
    if (!need(2)) return 0;
    uint16_t v = uint16_t(d_[pos_]) | uint16_t(d_[pos_ + 1]) << 8;
    pos_ += 2;
    return v;
  }
  int16_t s16() { return static_cast<int16_t>(u16()); }
  uint32_t u24() {
    if (!need(3)) return 0;
    uint32_t v = uint32_t(d_[pos_]) | uint32_t(d_[pos_ + 1]) << 8 |
                 uint32_t(d_[pos_ + 2]) << 16;
    pos_ += 3;
    return v;
  }
  uint32_t u32() {
    if (!need(4)) return 0;
    uint32_t v = uint32_t(d_[pos_]) | uint32_t(d_[pos_ + 1]) << 8 |
                 uint32_t(d_[pos_ + 2]) << 16 | uint32_t(d_[pos_ + 3]) << 24;
    pos_ += 4;
    return v;
  }

 private:
  const uint8_t* d_;
  size_t n_;
  size_t pos_ = 0;
  bool ok_ = true;
};

void putU16(uint8_t* b, uint16_t v) {
  b[0] = uint8_t(v & 0xFF);
  b[1] = uint8_t(v >> 8);
}

}  // namespace

bool parseTreadmillData(const uint8_t* data, size_t len, TreadmillData& out,
                        bool pace_is_uint16) {
  out = TreadmillData{};
  Reader r(data, len);
  const uint16_t f = r.u16();
  out.flags = f;
  if (!r.ok()) return false;

  auto pace = [&]() -> float {
    return (pace_is_uint16 ? r.u16() : r.u8()) / 10.0f;
  };

  if (!(f & kMoreData)) {  // inverted bit
    out.speed_kmh = r.u16() / 100.0f;
    out.has_speed = r.ok();
  }
  if (f & kAverageSpeed) {
    out.avg_speed_kmh = r.u16() / 100.0f;
    out.has_avg_speed = r.ok();
  }
  if (f & kTotalDistance) {
    out.distance_m = r.u24();
    out.has_distance = r.ok();
  }
  if (f & kInclination) {
    out.incline_pct = r.s16() / 10.0f;
    out.ramp_angle_deg = r.s16() / 10.0f;
    out.has_incline = r.ok();
  }
  if (f & kElevationGain) {
    out.elev_gain_pos_m = r.u16() / 10.0f;
    out.elev_gain_neg_m = r.u16() / 10.0f;
    out.has_elevation = r.ok();
  }
  if (f & kInstantaneousPace) {
    out.pace_km_per_min = pace();
    out.has_pace = r.ok();
  }
  if (f & kAveragePace) {
    out.avg_pace_km_per_min = pace();
    out.has_avg_pace = r.ok();
  }
  if (f & kExpendedEnergy) {
    out.energy_total_kcal = r.u16();
    out.energy_per_hour_kcal = r.u16();
    out.energy_per_min_kcal = r.u8();
    out.has_energy = r.ok();
  }
  if (f & kHeartRate) {
    out.heart_rate_bpm = r.u8();
    out.has_heart_rate = r.ok();
  }
  if (f & kMetabolicEquivalent) {
    out.met = r.u8() / 10.0f;
    out.has_met = r.ok();
  }
  if (f & kElapsedTime) {
    out.elapsed_s = r.u16();
    out.has_elapsed = r.ok();
  }
  if (f & kRemainingTime) {
    out.remaining_s = r.u16();
    out.has_remaining = r.ok();
  }
  if (f & kForceAndPower) {
    out.force_n = r.s16();
    out.power_w = r.s16();
    out.has_force_power = r.ok();
  }
  return r.ok();
}

void mergeTreadmillData(TreadmillData& acc, const TreadmillData& part) {
  acc.flags = part.flags;
  if (part.has_speed) {
    acc.has_speed = true;
    acc.speed_kmh = part.speed_kmh;
  }
  if (part.has_avg_speed) {
    acc.has_avg_speed = true;
    acc.avg_speed_kmh = part.avg_speed_kmh;
  }
  if (part.has_distance) {
    acc.has_distance = true;
    acc.distance_m = part.distance_m;
  }
  if (part.has_incline) {
    acc.has_incline = true;
    acc.incline_pct = part.incline_pct;
    acc.ramp_angle_deg = part.ramp_angle_deg;
  }
  if (part.has_elevation) {
    acc.has_elevation = true;
    acc.elev_gain_pos_m = part.elev_gain_pos_m;
    acc.elev_gain_neg_m = part.elev_gain_neg_m;
  }
  if (part.has_pace) {
    acc.has_pace = true;
    acc.pace_km_per_min = part.pace_km_per_min;
  }
  if (part.has_avg_pace) {
    acc.has_avg_pace = true;
    acc.avg_pace_km_per_min = part.avg_pace_km_per_min;
  }
  if (part.has_energy) {
    acc.has_energy = true;
    acc.energy_total_kcal = part.energy_total_kcal;
    acc.energy_per_hour_kcal = part.energy_per_hour_kcal;
    acc.energy_per_min_kcal = part.energy_per_min_kcal;
  }
  if (part.has_heart_rate) {
    acc.has_heart_rate = true;
    acc.heart_rate_bpm = part.heart_rate_bpm;
  }
  if (part.has_met) {
    acc.has_met = true;
    acc.met = part.met;
  }
  if (part.has_elapsed) {
    acc.has_elapsed = true;
    acc.elapsed_s = part.elapsed_s;
  }
  if (part.has_remaining) {
    acc.has_remaining = true;
    acc.remaining_s = part.remaining_s;
  }
  if (part.has_force_power) {
    acc.has_force_power = true;
    acc.force_n = part.force_n;
    acc.power_w = part.power_w;
  }
}

size_t encodeTreadmillData(const TreadmillData& d, uint8_t* buf) {
  uint16_t flags = 0;  // bit 0 clear: instantaneous speed present
  if (d.has_distance) flags |= kTotalDistance;
  if (d.has_incline) flags |= kInclination;
  if (d.has_energy) flags |= kExpendedEnergy;
  if (d.has_elapsed) flags |= kElapsedTime;
  size_t n = 0;
  auto u16 = [&](uint16_t v) { putU16(buf + n, v); n += 2; };
  u16(flags);
  const float spd = d.has_speed && d.speed_kmh > 0 ? d.speed_kmh : 0.0f;
  u16(uint16_t(std::lround(spd * 100.0f)));
  if (d.has_distance) {
    const uint32_t m = d.distance_m > 0xFFFFFFu ? 0xFFFFFFu : d.distance_m;
    buf[n++] = uint8_t(m & 0xFF);
    buf[n++] = uint8_t((m >> 8) & 0xFF);
    buf[n++] = uint8_t((m >> 16) & 0xFF);
  }
  if (d.has_incline) {
    u16(uint16_t(int16_t(std::lround(d.incline_pct * 10.0f))));
    u16(uint16_t(int16_t(std::lround(d.ramp_angle_deg * 10.0f))));
  }
  if (d.has_energy) {
    u16(d.energy_total_kcal);
    u16(d.energy_per_hour_kcal);
    buf[n++] = d.energy_per_min_kcal;
  }
  if (d.has_elapsed) u16(d.elapsed_s);
  return n;
}

bool parseControlRequest(const uint8_t* data, size_t len, ControlRequest& out,
                         bool& bad_length) {
  bad_length = false;
  if (!data || len == 0) return false;
  out = ControlRequest{};
  out.op = OpCode(data[0]);
  auto expect = [&](size_t n) {
    if (len != n) bad_length = true;
    return len == n;
  };
  switch (out.op) {
    case OpCode::RequestControl:
    case OpCode::Reset:
    case OpCode::StartOrResume:
      expect(1);
      break;
    case OpCode::SetTargetSpeed:
      if (expect(3)) out.value = (uint16_t(data[1]) | uint16_t(data[2]) << 8) / 100.0f;
      break;
    case OpCode::SetTargetInclination:
      if (expect(3))
        out.value = int16_t(uint16_t(data[1]) | uint16_t(data[2]) << 8) / 10.0f;
      break;
    case OpCode::StopOrPause:
      if (expect(2)) {
        if (data[1] == uint8_t(StopKind::Stop) || data[1] == uint8_t(StopKind::Pause))
          out.stop = StopKind(data[1]);
        else
          bad_length = true;  // invalid parameter
      }
      break;
    default:
      break;  // unknown: caller answers NotSupported
  }
  return true;
}

size_t encodeControlResponse(uint8_t* buf, uint8_t request_opcode,
                             ResultCode result) {
  buf[0] = uint8_t(OpCode::ResponseCode);
  buf[1] = request_opcode;
  buf[2] = uint8_t(result);
  return 3;
}

bool parseFeatures(const uint8_t* data, size_t len, Features& out) {
  Reader r(data, len);
  out.machine = r.u32();
  out.target = r.u32();
  return r.ok();
}

bool parseSpeedRange(const uint8_t* data, size_t len, SpeedRange& out) {
  Reader r(data, len);
  out.min_kmh = r.u16() / 100.0f;
  out.max_kmh = r.u16() / 100.0f;
  out.step_kmh = r.u16() / 100.0f;
  return r.ok();
}

bool parseInclineRange(const uint8_t* data, size_t len, InclineRange& out) {
  Reader r(data, len);
  out.min_pct = r.s16() / 10.0f;
  out.max_pct = r.s16() / 10.0f;
  out.step_pct = r.u16() / 10.0f;
  return r.ok();
}

size_t encodeRequestControl(uint8_t* buf) {
  buf[0] = uint8_t(OpCode::RequestControl);
  return 1;
}

size_t encodeReset(uint8_t* buf) {
  buf[0] = uint8_t(OpCode::Reset);
  return 1;
}

size_t encodeSetTargetSpeed(uint8_t* buf, float kmh) {
  if (kmh < 0) kmh = 0;
  long v = std::lround(kmh * 100.0f);
  if (v > 0xFFFF) v = 0xFFFF;
  buf[0] = uint8_t(OpCode::SetTargetSpeed);
  putU16(buf + 1, uint16_t(v));
  return 3;
}

size_t encodeSetTargetInclination(uint8_t* buf, float pct) {
  long v = std::lround(pct * 10.0f);
  if (v > 32767) v = 32767;
  if (v < -32768) v = -32768;
  buf[0] = uint8_t(OpCode::SetTargetInclination);
  putU16(buf + 1, uint16_t(int16_t(v)));
  return 3;
}

size_t encodeStartOrResume(uint8_t* buf) {
  buf[0] = uint8_t(OpCode::StartOrResume);
  return 1;
}

size_t encodeStopOrPause(uint8_t* buf, StopKind kind) {
  buf[0] = uint8_t(OpCode::StopOrPause);
  buf[1] = uint8_t(kind);
  return 2;
}

bool parseControlResponse(const uint8_t* data, size_t len,
                          ControlResponse& out) {
  if (len < 3 || data[0] != uint8_t(OpCode::ResponseCode)) return false;
  out.request = OpCode(data[1]);
  out.result = ResultCode(data[2]);
  return true;
}

const char* resultCodeName(ResultCode rc) {
  switch (rc) {
    case ResultCode::Success: return "success";
    case ResultCode::NotSupported: return "not_supported";
    case ResultCode::InvalidParameter: return "invalid_parameter";
    case ResultCode::OperationFailed: return "operation_failed";
    case ResultCode::ControlNotPermitted: return "control_not_permitted";
  }
  return "unknown";
}

}  // namespace ftms
}  // namespace soulstride
