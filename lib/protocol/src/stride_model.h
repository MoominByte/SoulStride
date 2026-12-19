// SoulStride — estimates cadence / stride from belt speed, and integrates
// distance when the treadmill does not report it.
//
// The treadmill knows the belt speed, not your steps. A Garmin footpod packet
// still carries a cadence, so we estimate one from a piecewise-linear table
// (speed km/h -> steps/min). Tune the table to your own cadence (compare with
// the watch's wrist cadence) in config.h.
#pragma once

#include <cstddef>
#include <cstdint>

namespace soulstride {

struct CadencePoint {
  float speed_kmh;
  float cadence_spm;
};

class StrideModel {
 public:
  // `points` must be sorted by speed and outlive the model.
  StrideModel(const CadencePoint* points, size_t count,
              float run_threshold_kmh);

  // Returns 0 when speed is ~0 (belt stopped).
  uint8_t cadence(float speed_kmh) const;
  // Stride length in metres = (speed m/min) / (steps/min).
  float stride(float speed_kmh) const;
  bool running(float speed_kmh) const { return speed_kmh >= run_threshold_; }

 private:
  const CadencePoint* pts_;
  size_t n_;
  float run_threshold_;
};

// Integrates distance from speed when FTMS total distance is absent, and
// otherwise follows the treadmill's own counter (preferred). Handles a
// treadmill counter reset (new session) by keeping the total monotonic.
class DistanceTracker {
 public:
  void reset();
  // dt_s: seconds since last update.
  void updateFromSpeed(float speed_kmh, float dt_s);
  void updateFromTreadmill(uint32_t treadmill_m);
  float meters() const { return total_m_; }

 private:
  float total_m_ = 0;
  bool have_last_ = false;
  uint32_t last_treadmill_m_ = 0;
};

}  // namespace soulstride
