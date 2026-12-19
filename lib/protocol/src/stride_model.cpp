#include "stride_model.h"

#include <cmath>

namespace soulstride {

namespace {
constexpr float kStoppedKmh = 0.3f;
}

StrideModel::StrideModel(const CadencePoint* points, size_t count,
                         float run_threshold_kmh)
    : pts_(points), n_(count), run_threshold_(run_threshold_kmh) {}

uint8_t StrideModel::cadence(float v) const {
  if (v < kStoppedKmh || n_ == 0) return 0;
  float c;
  if (v <= pts_[0].speed_kmh) {
    c = pts_[0].cadence_spm;
  } else if (v >= pts_[n_ - 1].speed_kmh) {
    c = pts_[n_ - 1].cadence_spm;
  } else {
    c = pts_[n_ - 1].cadence_spm;
    for (size_t i = 1; i < n_; ++i) {
      if (v <= pts_[i].speed_kmh) {
        const auto& a = pts_[i - 1];
        const auto& b = pts_[i];
        const float t = (v - a.speed_kmh) / (b.speed_kmh - a.speed_kmh);
        c = a.cadence_spm + t * (b.cadence_spm - a.cadence_spm);
        break;
      }
    }
  }
  long r = std::lround(c);
  if (r < 0) r = 0;
  if (r > 255) r = 255;
  return uint8_t(r);
}

float StrideModel::stride(float v) const {
  const uint8_t c = cadence(v);
  if (c == 0) return 0;
  const float m_per_min = v * 1000.0f / 60.0f;
  return m_per_min / c;
}

void DistanceTracker::reset() {
  total_m_ = 0;
  have_last_ = false;
  last_treadmill_m_ = 0;
}

void DistanceTracker::updateFromSpeed(float speed_kmh, float dt_s) {
  if (speed_kmh <= 0 || dt_s <= 0) return;
  if (dt_s > 5.0f) dt_s = 5.0f;  // ignore gaps (reconnects) instead of jumping
  total_m_ += speed_kmh / 3.6f * dt_s;
}

void DistanceTracker::updateFromTreadmill(uint32_t m) {
  if (!have_last_) {
    have_last_ = true;
    last_treadmill_m_ = m;
    return;
  }
  if (m >= last_treadmill_m_) {
    total_m_ += float(m - last_treadmill_m_);
  }
  // m < last: treadmill counter reset -> keep total, re-anchor.
  last_treadmill_m_ = m;
}

}  // namespace soulstride
