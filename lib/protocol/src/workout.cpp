#include "workout.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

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

// ---- parseWorkout ------------------------------------------------------------

namespace {

bool isSep(char c) { return c == '\n' || c == ';' || c == '\r'; }

// Reads one blank-separated token of the current line into buf.
bool nextToken(const char*& p, char* buf, size_t cap) {
  while (*p == ' ' || *p == '\t') ++p;
  if (*p == '\0' || isSep(*p)) return false;
  size_t n = 0;
  while (*p && !isSep(*p) && *p != ' ' && *p != '\t') {
    if (n + 1 >= cap) return false;
    buf[n++] = (*p == ',') ? '.' : *p;
    ++p;
  }
  buf[n] = '\0';
  return true;
}

bool toFloat(const char* s, float& v) {
  char* end = nullptr;
  v = std::strtof(s, &end);
  return end != s && *end == '\0' && std::isfinite(v);
}

bool toDuration(const char* s, uint16_t& out) {
  const char* colon = std::strchr(s, ':');
  long secs = 0;
  char* end = nullptr;
  if (colon) {
    const long m = std::strtol(s, &end, 10);
    if (end != colon || m < 0) return false;
    const char* ss = colon + 1;
    if (std::strlen(ss) != 2 || !std::isdigit((unsigned char)ss[0]) ||
        !std::isdigit((unsigned char)ss[1]))
      return false;
    const long sec = std::strtol(ss, &end, 10);
    if (*end != '\0' || sec > 59) return false;
    secs = m * 60 + sec;
  } else {
    secs = std::strtol(s, &end, 10);
    if (end == s || *end != '\0') return false;
  }
  if (secs < 1 || secs > 99 * 60 + 59) return false;
  out = uint16_t(secs);
  return true;
}

}  // namespace

WorkoutParse parseWorkout(const char* text, const SafetyLimits& lim,
                          WorkoutStep* out, size_t max_steps, size_t& n,
                          size_t& bad_line) {
  n = 0;
  bad_line = 0;
  if (!text) return WorkoutParse::Empty;
  const char* p = text;
  size_t line = 0;
  while (*p) {
    ++line;
    char t1[16], t2[16], t3[16], extra[4];
    const char* q = p;
    const bool has1 = nextToken(q, t1, sizeof t1);
    if (has1) {
      WorkoutStep s;
      float sp = 0, inc = 0;
      const bool ok = nextToken(q, t2, sizeof t2) && nextToken(q, t3, sizeof t3) &&
                      !nextToken(q, extra, sizeof extra) &&
                      toDuration(t1, s.duration_s) && toFloat(t2, sp) &&
                      toFloat(t3, inc) && sp >= lim.min_speed_kmh - 1e-4f &&
                      sp <= lim.max_speed_kmh + 1e-4f &&
                      inc >= lim.min_incline_pct - 1e-4f &&
                      inc <= lim.max_incline_pct + 1e-4f;
      if (!ok) {
        bad_line = line;
        return WorkoutParse::BadLine;
      }
      if (n >= max_steps) return WorkoutParse::TooManySteps;
      s.speed_kmh = sp;
      s.incline_pct = inc;
      out[n++] = s;
    }
    // Skip to the start of the next line.
    while (*q && !isSep(*q)) ++q;
    if (*q) ++q;
    p = q;
  }
  return n == 0 ? WorkoutParse::Empty : WorkoutParse::Ok;
}

// ---- WorkoutSession --------------------------------------------------------------

bool WorkoutSession::active() const {
  const auto s = player_.state();
  return s == WorkoutPlayer::State::Running || s == WorkoutPlayer::State::Paused;
}

WorkoutSession::Result WorkoutSession::load(const WorkoutStep* steps, size_t n) {
  if (active()) return Result::Busy;
  return player_.load(steps, n) ? Result::Ok : Result::NotLoaded;
}

WorkoutSession::Result WorkoutSession::start(uint32_t now_ms, bool belt_running) {
  const auto s = player_.state();
  if (s == WorkoutPlayer::State::Empty) return Result::NotLoaded;
  if (active()) return Result::Busy;
  if (!belt_running) return Result::BeltStopped;
  player_.start(now_ms);
  reapply_ = false;
  return Result::Ok;
}

WorkoutSession::Result WorkoutSession::resume(uint32_t now_ms, bool belt_running) {
  if (player_.state() != WorkoutPlayer::State::Paused) return Result::NotRunning;
  if (!belt_running) return Result::BeltStopped;
  player_.resume(now_ms);
  reapply_ = true;  // targets were dropped when the belt stopped
  return Result::Ok;
}

void WorkoutSession::pause(uint32_t now_ms) { player_.pause(now_ms); }

void WorkoutSession::stop() {
  player_.stop();
  reapply_ = false;
}

bool WorkoutSession::tick(uint32_t now_ms, bool belt_running,
                          WorkoutStep& apply, Notice& notice) {
  notice = Notice::None;
  if (player_.state() != WorkoutPlayer::State::Running) return false;
  if (!belt_running) {
    player_.pause(now_ms);
    reapply_ = false;
    notice = Notice::PausedBeltStopped;
    return false;
  }
  if (player_.tick(now_ms, apply)) {
    reapply_ = false;
    notice = Notice::StepStarted;
    return true;
  }
  if (player_.state() == WorkoutPlayer::State::Finished) {
    notice = Notice::Finished;
    return false;
  }
  if (reapply_) {
    reapply_ = false;
    apply = player_.currentStep();
    notice = Notice::StepStarted;
    return true;
  }
  return false;
}

}  // namespace soulstride
