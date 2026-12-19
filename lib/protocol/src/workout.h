// SoulStride — interval workout player (pure logic, no allocation).
// A workout is a list of steps {duration, speed, incline}. The player only
// says which step is current; targets still go through ControlQueue (and so
// through SafetyGovernor) before reaching the treadmill.
#pragma once

#include <cstddef>
#include <cstdint>

#include "safety.h"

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
  const WorkoutStep& currentStep() const { return steps_[idx_]; }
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

// Parses a workout written by the user, one step per line ('\n' or ';'):
//   "<duration> <speed km/h> <incline %>"   duration = seconds or m:ss
// e.g. "5:00 6 0; 1:00 10 1.5; 90 6 0". Decimal comma accepted ("6,5").
// Every value must lie inside `lim` (no silent clamping at this stage):
// speed in [min, max], incline in [min, max], duration 1 s .. 99:59.
enum class WorkoutParse : uint8_t { Ok, Empty, TooManySteps, BadLine };
WorkoutParse parseWorkout(const char* text, const SafetyLimits& lim,
                          WorkoutStep* out, size_t max_steps, size_t& n,
                          size_t& bad_line /* 1-based, for BadLine */);

// Runs a workout against the belt. Pure logic: the caller feeds the belt
// state and applies the targets it returns (through ControlQueue).
//  - never starts the belt: start() / resume() need it already running;
//  - the belt stopping (pause, stop, phone lost, safety key) pauses the
//    workout clock; only an explicit resume() continues it;
//  - at the end the belt is left at the last step's values.
class WorkoutSession {
 public:
  enum class Result : uint8_t { Ok, NotLoaded, BeltStopped, NotRunning, Busy };
  enum class Notice : uint8_t { None, StepStarted, PausedBeltStopped, Finished };

  Result load(const WorkoutStep* steps, size_t n);  // Busy while running
  Result start(uint32_t now_ms, bool belt_running);
  Result resume(uint32_t now_ms, bool belt_running);
  void pause(uint32_t now_ms);
  void stop();

  // Call every loop. Returns true when `apply` holds targets to send now.
  bool tick(uint32_t now_ms, bool belt_running, WorkoutStep& apply,
            Notice& notice);

  const WorkoutPlayer& player() const { return player_; }
  bool active() const;  // running or paused

 private:
  WorkoutPlayer player_;
  bool reapply_ = false;  // send the current step again (after resume)
};

}  // namespace soulstride
