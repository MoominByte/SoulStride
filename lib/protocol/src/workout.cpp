#include "workout.h"

namespace soulstride {

bool WorkoutPlayer::load(const WorkoutStep* steps, size_t n) {
  n_ = 0;
  idx_ = 0;
  state_ = State::Empty;
  if (!steps || n == 0 || n > kMaxSteps) return false;
  for (size_t i = 0; i < n; ++i)
    if (steps[i].duration_s == 0) return false;
  for (size_t i = 0; i < n; ++i) steps_[i] = steps[i];
  n_ = n;
  state_ = State::Ready;
  return true;
}

void WorkoutPlayer::start(uint32_t now_ms) {
  if (state_ != State::Ready && state_ != State::Finished) return;
  idx_ = 0;
  step_start_ms_ = now_ms;
  announce_ = true;
  state_ = State::Running;
}

void WorkoutPlayer::pause(uint32_t now_ms) {
  if (state_ != State::Running) return;
  paused_at_ms_ = now_ms;
  state_ = State::Paused;
}

void WorkoutPlayer::resume(uint32_t now_ms) {
  if (state_ != State::Paused) return;
  step_start_ms_ += now_ms - paused_at_ms_;
  state_ = State::Running;
}

void WorkoutPlayer::stop() {
  if (state_ == State::Empty) return;
  idx_ = 0;
  state_ = State::Ready;
}

uint32_t WorkoutPlayer::elapsedInStepMs(uint32_t now_ms) const {
  const uint32_t ref = state_ == State::Paused ? paused_at_ms_ : now_ms;
  return ref - step_start_ms_;
}

bool WorkoutPlayer::tick(uint32_t now_ms, WorkoutStep& out) {
  if (state_ != State::Running) return false;
  // Advance over every step that has fully elapsed (handles late ticks).
  while (elapsedInStepMs(now_ms) >= uint32_t(steps_[idx_].duration_s) * 1000u) {
    step_start_ms_ += uint32_t(steps_[idx_].duration_s) * 1000u;
    if (idx_ + 1 >= n_) {
      state_ = State::Finished;
      return false;
    }
    ++idx_;
    announce_ = true;
  }
  if (!announce_) return false;
  announce_ = false;
  out = steps_[idx_];
  return true;
}

uint32_t WorkoutPlayer::remainingInStepS(uint32_t now_ms) const {
  if (state_ != State::Running && state_ != State::Paused) return 0;
  const uint32_t total = uint32_t(steps_[idx_].duration_s) * 1000u;
  const uint32_t el = elapsedInStepMs(now_ms);
  return el >= total ? 0 : (total - el + 999u) / 1000u;
}

}  // namespace soulstride
