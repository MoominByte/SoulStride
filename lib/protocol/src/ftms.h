// SoulStride — FTMS (Fitness Machine Service 0x1826) treadmill helpers.
// Pure C++17, no Arduino / NimBLE dependency: compiled for the ESP32 and for
// the `native` test environment.
//
// Reference: Bluetooth SIG, Fitness Machine Service v1.0.
#pragma once

#include <cstddef>
#include <cstdint>

namespace soulstride {
namespace ftms {

// ---- UUIDs (16-bit) --------------------------------------------------------
constexpr uint16_t kServiceUuid               = 0x1826;
constexpr uint16_t kFeatureUuid               = 0x2ACC;  // read
constexpr uint16_t kTreadmillDataUuid         = 0x2ACD;  // notify
constexpr uint16_t kTrainingStatusUuid        = 0x2AD3;  // read/notify
constexpr uint16_t kSupportedSpeedRangeUuid   = 0x2AD4;  // read
constexpr uint16_t kSupportedInclineRangeUuid = 0x2AD5;  // read
constexpr uint16_t kControlPointUuid          = 0x2AD9;  // write + indicate
constexpr uint16_t kMachineStatusUuid         = 0x2ADA;  // notify

// ---- Treadmill Data (0x2ACD) -------------------------------------------------
// Flag bits. NOTE: bit 0 is inverted — 0 means "Instantaneous Speed present".
enum TreadmillDataFlags : uint16_t {
  kMoreData            = 1u << 0,
  kAverageSpeed        = 1u << 1,
  kTotalDistance       = 1u << 2,
  kInclination         = 1u << 3,   // inclination + ramp angle
  kElevationGain       = 1u << 4,   // positive + negative
  kInstantaneousPace   = 1u << 5,
  kAveragePace         = 1u << 6,
  kExpendedEnergy      = 1u << 7,   // total + per hour + per minute
  kHeartRate           = 1u << 8,
  kMetabolicEquivalent = 1u << 9,
  kElapsedTime         = 1u << 10,
  kRemainingTime       = 1u << 11,
  kForceAndPower       = 1u << 12,  // force on belt + power output
};

struct TreadmillData {
  uint16_t flags = 0;

  bool has_speed = false;          float speed_kmh = 0;        // 0.01 km/h
  bool has_avg_speed = false;      float avg_speed_kmh = 0;
  bool has_distance = false;       uint32_t distance_m = 0;    // uint24
  bool has_incline = false;        float incline_pct = 0;      // 0.1 %
                                   float ramp_angle_deg = 0;   // 0.1 deg
  bool has_elevation = false;      float elev_gain_pos_m = 0;  // 0.1 m
                                   float elev_gain_neg_m = 0;
  bool has_pace = false;           float pace_km_per_min = 0;  // 0.1 km/min
  bool has_avg_pace = false;       float avg_pace_km_per_min = 0;
  bool has_energy = false;         uint16_t energy_total_kcal = 0;
                                   uint16_t energy_per_hour_kcal = 0;
                                   uint8_t energy_per_min_kcal = 0;
  bool has_heart_rate = false;     uint8_t heart_rate_bpm = 0;
  bool has_met = false;            float met = 0;              // 0.1
  bool has_elapsed = false;        uint16_t elapsed_s = 0;
  bool has_remaining = false;      uint16_t remaining_s = 0;
  bool has_force_power = false;    int16_t force_n = 0;
                                   int16_t power_w = 0;
};

// Parses a Treadmill Data notification. Returns false if the buffer is shorter
// than what the flags announce (the partial result is still filled in).
// Pace fields are decoded as uint8 per FTMS v1.0; set `pace_is_uint16` if the
// Phase 0 capture shows this treadmill sends them as uint16 (seen in the wild).
bool parseTreadmillData(const uint8_t* data, size_t len, TreadmillData& out,
                        bool pace_is_uint16 = false);

// Encodes `d` as ONE Treadmill Data notification for the FTMS proxy:
// instantaneous speed (always) + total distance, inclination / ramp,
// expended energy and elapsed time when present. At most kTreadmillDataMax
// bytes (fits the default 20-byte ATT payload). Returns the length.
constexpr size_t kTreadmillDataMax = 18;
size_t encodeTreadmillData(const TreadmillData& d, uint8_t* buf);

// Folds a (possibly partial) notification into an accumulated record: every
// field group `part` carries overwrites the one in `acc`, every group it lacks
// is kept. Needed because some treadmills (Yesoul T3S Plus) split one record
// over two notifications, e.g. 0x068D (no speed) + 0x2000 (speed only).
// `acc.flags` keeps the flags of the last notification merged.
void mergeTreadmillData(TreadmillData& acc, const TreadmillData& part);

// ---- Feature (0x2ACC) & ranges ----------------------------------------------
struct Features {
  uint32_t machine = 0;  // Fitness Machine Features
  uint32_t target  = 0;  // Target Setting Features
};
bool parseFeatures(const uint8_t* data, size_t len, Features& out);

// Machine feature bits (subset relevant to a treadmill)
constexpr uint32_t kFeatAverageSpeed   = 1u << 0;
constexpr uint32_t kFeatTotalDistance  = 1u << 2;
constexpr uint32_t kFeatInclination    = 1u << 3;
constexpr uint32_t kFeatElevationGain  = 1u << 4;
constexpr uint32_t kFeatPace           = 1u << 5;
constexpr uint32_t kFeatHeartRate      = 1u << 10;
constexpr uint32_t kFeatElapsedTime    = 1u << 12;
// Target setting feature bits
constexpr uint32_t kTargetSpeed        = 1u << 0;
constexpr uint32_t kTargetInclination  = 1u << 1;

struct SpeedRange   { float min_kmh = 0, max_kmh = 0, step_kmh = 0; };
struct InclineRange { float min_pct = 0, max_pct = 0, step_pct = 0; };
bool parseSpeedRange(const uint8_t* data, size_t len, SpeedRange& out);
bool parseInclineRange(const uint8_t* data, size_t len, InclineRange& out);

// ---- Control Point (0x2AD9) --------------------------------------------------
enum class OpCode : uint8_t {
  RequestControl       = 0x00,
  Reset                = 0x01,
  SetTargetSpeed       = 0x02,
  SetTargetInclination = 0x03,
  StartOrResume        = 0x07,
  StopOrPause          = 0x08,
  ResponseCode         = 0x80,
};
enum class StopKind : uint8_t { Stop = 0x01, Pause = 0x02 };
enum class ResultCode : uint8_t {
  Success             = 0x01,
  NotSupported        = 0x02,
  InvalidParameter    = 0x03,
  OperationFailed     = 0x04,
  ControlNotPermitted = 0x05,
};

// Encoders write into `buf` (>= 3 bytes) and return the number of bytes.
size_t encodeRequestControl(uint8_t* buf);
size_t encodeReset(uint8_t* buf);
size_t encodeSetTargetSpeed(uint8_t* buf, float kmh);         // rounds to 0.01
size_t encodeSetTargetInclination(uint8_t* buf, float pct);   // rounds to 0.1
size_t encodeStartOrResume(uint8_t* buf);
size_t encodeStopOrPause(uint8_t* buf, StopKind kind);

struct ControlResponse {
  OpCode request = OpCode::RequestControl;
  ResultCode result = ResultCode::OperationFailed;
};
bool parseControlResponse(const uint8_t* data, size_t len, ControlResponse& out);

// ---- Server side (FTMS proxy): what a client app writes to 0x2AD9 ---------------
struct ControlRequest {
  OpCode op = OpCode::RequestControl;
  float value = 0;                    // speed km/h or incline %
  StopKind stop = StopKind::Stop;     // for StopOrPause
};
// False for an empty write. Unknown opcodes parse (value 0) so the caller
// can answer NotSupported; a known opcode with a wrong length sets
// `bad_length` (answer InvalidParameter).
bool parseControlRequest(const uint8_t* data, size_t len, ControlRequest& out,
                         bool& bad_length);
// Writes the 3-byte indication 0x80 <request opcode> <result>.
size_t encodeControlResponse(uint8_t* buf, uint8_t request_opcode,
                             ResultCode result);

const char* resultCodeName(ResultCode rc);

}  // namespace ftms
}  // namespace soulstride
