// SoulStride — Running Speed and Cadence (RSC 0x1814) footpod helpers.
// This is the profile a Garmin watch pairs with as a "Foot Pod".
// Pure C++17, no Arduino dependency.
#pragma once

#include <cstddef>
#include <cstdint>

namespace soulstride {
namespace rsc {

constexpr uint16_t kServiceUuid        = 0x1814;
constexpr uint16_t kMeasurementUuid    = 0x2A53;  // notify
constexpr uint16_t kFeatureUuid        = 0x2A54;  // read
constexpr uint16_t kSensorLocationUuid = 0x2A5D;  // read
constexpr uint16_t kControlPointUuid   = 0x2A55;  // optional, not used yet

// GAP appearance: Running Walking Sensor (category 0x0440), In-Shoe = 0x0441.
constexpr uint16_t kAppearanceInShoe = 0x0441;
constexpr uint8_t  kLocationInShoe   = 0x02;

// RSC Measurement flags
constexpr uint8_t kFlagStrideLength = 1u << 0;
constexpr uint8_t kFlagTotalDistance = 1u << 1;
constexpr uint8_t kFlagRunning = 1u << 2;  // 0 = walking, 1 = running

// RSC Feature bits
constexpr uint16_t kFeatStrideLength  = 1u << 0;
constexpr uint16_t kFeatTotalDistance = 1u << 1;
constexpr uint16_t kFeatWalkRunStatus = 1u << 2;

// Features SoulStride advertises.
constexpr uint16_t kSupportedFeatures =
    kFeatStrideLength | kFeatTotalDistance | kFeatWalkRunStatus;

struct Measurement {
  float speed_kmh = 0;
  uint8_t cadence_spm = 0;       // steps per minute
  bool running = false;
  bool include_stride = true;    float stride_m = 0;
  bool include_distance = true;  float distance_m = 0;
};

// Max encoded size: 1 flag + 2 speed + 1 cadence + 2 stride + 4 distance.
constexpr size_t kMaxMeasurementLen = 10;

// Encodes into `buf` (>= kMaxMeasurementLen) and returns the length.
// speed: uint16, 1/256 m/s | stride: uint16, 1/100 m | distance: uint32, 1/10 m
size_t encodeMeasurement(const Measurement& m, uint8_t* buf);

// Helpers exposed for tests.
uint16_t speedKmhToRsc(float kmh);
float rscToSpeedKmh(uint16_t raw);

}  // namespace rsc
}  // namespace soulstride
