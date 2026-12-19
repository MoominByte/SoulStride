// SoulStride — safety envelope for every command sent to the treadmill.
// Every speed / incline request from any source (web UI, MQTT, FTMS proxy,
// watch) MUST go through SafetyGovernor before reaching the Control Point.
#pragma once

#include <cstdint>

namespace soulstride {

struct SafetyLimits {
  float min_speed_kmh;
  float max_speed_kmh;      // hard cap (treadmill spec: 14 km/h)
  float max_speed_step_kmh; // largest change per command
  float min_incline_pct;
  float max_incline_pct;    // treadmill spec: 10 %
  float max_incline_step_pct;
  uint32_t link_loss_pause_ms;  // pause belt if control client goes silent
};

class SafetyGovernor {
 public:
  explicit SafetyGovernor(const SafetyLimits& l) : lim_(l) {}

  // Clamp to range and to max step relative to `current`.
  float clampSpeed(float requested, float current) const;
  float clampIncline(float requested, float current) const;

  // Remote start is only allowed after a local, physical confirmation
  // (button press on the XIAO or on-screen confirm) within the window.
  void noteLocalConfirm(uint32_t now_ms) { confirm_ms_ = now_ms; has_confirm_ = true; }
  bool startAllowed(uint32_t now_ms, uint32_t window_ms = 30000) const;
  // Milliseconds left in the start window (0 when start is not allowed).
  uint32_t startWindowLeftMs(uint32_t now_ms, uint32_t window_ms = 30000) const;

  // Heartbeat from whichever client is controlling (web socket ping, etc.).
  void heartbeat(uint32_t now_ms) { last_hb_ms_ = now_ms; has_hb_ = true; }
  void clearHeartbeat() { has_hb_ = false; }
  // True when a controlling client was active and has gone silent.
  bool linkLost(uint32_t now_ms) const;

  const SafetyLimits& limits() const { return lim_; }

 private:
  SafetyLimits lim_;
  uint32_t confirm_ms_ = 0;
  bool has_confirm_ = false;
  uint32_t last_hb_ms_ = 0;
  bool has_hb_ = false;
};

}  // namespace soulstride
