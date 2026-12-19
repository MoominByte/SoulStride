#include "safety.h"

namespace soulstride {

namespace {
float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
}

float SafetyGovernor::clampSpeed(float req, float cur) const {
  float v = clamp(req, lim_.min_speed_kmh, lim_.max_speed_kmh);
  v = clamp(v, cur - lim_.max_speed_step_kmh, cur + lim_.max_speed_step_kmh);
  // Re-apply range: `cur` itself could be outside after a limit change.
  return clamp(v, lim_.min_speed_kmh, lim_.max_speed_kmh);
}

float SafetyGovernor::clampIncline(float req, float cur) const {
  float v = clamp(req, lim_.min_incline_pct, lim_.max_incline_pct);
  v = clamp(v, cur - lim_.max_incline_step_pct, cur + lim_.max_incline_step_pct);
  return clamp(v, lim_.min_incline_pct, lim_.max_incline_pct);
}

bool SafetyGovernor::startAllowed(uint32_t now, uint32_t window) const {
  return has_confirm_ && (now - confirm_ms_) <= window;  // wrap-safe
}

uint32_t SafetyGovernor::startWindowLeftMs(uint32_t now, uint32_t window) const {
  if (!startAllowed(now, window)) return 0;
  return window - (now - confirm_ms_);
}

bool SafetyGovernor::linkLost(uint32_t now) const {
  return has_hb_ && (now - last_hb_ms_) > lim_.link_loss_pause_ms;
}

}  // namespace soulstride
