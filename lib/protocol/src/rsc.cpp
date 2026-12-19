#include "rsc.h"

#include <cmath>

namespace soulstride {
namespace rsc {

uint16_t speedKmhToRsc(float kmh) {
  if (kmh <= 0) return 0;
  long v = std::lround(kmh / 3.6f * 256.0f);
  return v > 0xFFFF ? 0xFFFF : uint16_t(v);
}

float rscToSpeedKmh(uint16_t raw) { return raw / 256.0f * 3.6f; }

size_t encodeMeasurement(const Measurement& m, uint8_t* buf) {
  uint8_t flags = 0;
  if (m.include_stride) flags |= kFlagStrideLength;
  if (m.include_distance) flags |= kFlagTotalDistance;
  if (m.running) flags |= kFlagRunning;

  size_t i = 0;
  buf[i++] = flags;
  const uint16_t s = speedKmhToRsc(m.speed_kmh);
  buf[i++] = uint8_t(s & 0xFF);
  buf[i++] = uint8_t(s >> 8);
  buf[i++] = m.cadence_spm;

  if (m.include_stride) {
    long st = std::lround(m.stride_m * 100.0f);
    if (st < 0) st = 0;
    if (st > 0xFFFF) st = 0xFFFF;
    buf[i++] = uint8_t(st & 0xFF);
    buf[i++] = uint8_t((st >> 8) & 0xFF);
  }
  if (m.include_distance) {
    double d = std::floor(double(m.distance_m) * 10.0);
    if (d < 0) d = 0;
    if (d > 4294967295.0) d = 4294967295.0;
    uint32_t dv = uint32_t(d);
    buf[i++] = uint8_t(dv & 0xFF);
    buf[i++] = uint8_t((dv >> 8) & 0xFF);
    buf[i++] = uint8_t((dv >> 16) & 0xFF);
    buf[i++] = uint8_t((dv >> 24) & 0xFF);
  }
  return i;
}

}  // namespace rsc
}  // namespace soulstride
