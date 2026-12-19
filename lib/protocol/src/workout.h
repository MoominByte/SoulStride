// SoulStride — interval workout player (pure logic, no allocation).
// A workout is a list of steps {duration, speed, incline}. The player only
// says which step is current; targets still go through ControlQueue (and so
// through SafetyGovernor) before reaching the treadmill.
#pragma once

#include <cstddef>
#include <cstdint>

namespace soulstride {

struct WorkoutStep {
  uint16_t duration_s = 0;
  float speed_kmh = 0;
  float incline_pct = 0;
};

class WorkoutPlayer {
 public:
  static constexpr size_t kMaxSteps = 32;
  enum class State : uint8_t { Empty, Ready, Running, Paused, Finished };

  // Copies the steps. False (player emptied) if n == 0, n > kMaxSteps or a
  // step has a zero duration.
  bool load(const WorkoutStep* steps, size_t n);
  void start(uint32_t now_ms);   // from Ready or Finished: step 0
  void pause(uint32_t now_ms);   // freezes the step clock
  void resume(uint32_t now_ms);
  void stop();                   // back to Ready

  // Call periodically. Returns true when a new step begins (including the
  // first one after start); `out` then holds its targets.
  bool tick(uint32_t now_ms, WorkoutStep& out);

  State state() const { return state_; }
  size_t stepCount() const { return n_; }
  size_t stepIndex() const { return idx_; }
  // Seconds left in the current step (0 when not running / paused).
  uint32_t remainingInStepS(uint32_t now_ms) const;

 private:
  uint32_t elapsedInStepMs(uint32_t now_ms) const;

  WorkoutStep steps_[kMaxSteps];
  size_t n_ = 0;
  size_t idx_ = 0;
  State state_ = State::Empty;
  bool announce_ = false;       // step idx_ not reported by tick() yet
  uint32_t step_start_ms_ = 0;  // adjusted on resume to skip the pause
  uint32_t paused_at_ms_ = 0;
};

}  // namespace soulstride
