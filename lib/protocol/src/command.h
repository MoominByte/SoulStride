// SoulStride — text commands shared by the serial console and the web UI,
// plus a lock-free single-producer / single-consumer mailbox to hand them
// from the web server task to loop() (the only owner of ControlQueue).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace soulstride {

enum class CommandKind : uint8_t {
  Unknown, Help, Status, Heartbeat, Speed, Incline, Start, Pause, Stop,
  WorkoutStart, WorkoutPause, WorkoutResume, WorkoutStop
};

struct Command {
  CommandKind kind = CommandKind::Unknown;
  float value = 0;  // Speed (km/h) / Incline (%)
};

// Parses "speed 8.5", "incline 2", "start", "pause", "stop", "hb", "status",
// "help", "wstart", "wpause", "wresume", "wstop" (workout). Loading a
// workout ("wload <steps>") carries text and is handled separately with
// parseWorkout(). Leading / trailing blanks are ignored, case-sensitive. A speed or
// incline without a number, or with trailing garbage, is Unknown. NaN and
// infinities are rejected (clamping happens later, in ControlQueue).
Command parseCommand(const char* text);

// Fixed-size SPSC ring: push() from one task, pop() from one other task.
template <typename T, size_t N>
class SpscMailbox {
  static_assert(N >= 2, "capacity");

 public:
  bool push(const T& v) {
    const size_t h = head_.load(std::memory_order_relaxed);
    const size_t next = (h + 1) % N;
    if (next == tail_.load(std::memory_order_acquire)) return false;  // full
    buf_[h] = v;
    head_.store(next, std::memory_order_release);
    return true;
  }
  bool pop(T& out) {
    const size_t t = tail_.load(std::memory_order_relaxed);
    if (t == head_.load(std::memory_order_acquire)) return false;  // empty
    out = buf_[t];
    tail_.store((t + 1) % N, std::memory_order_release);
    return true;
  }

 private:
  T buf_[N];
  std::atomic<size_t> head_{0};
  std::atomic<size_t> tail_{0};
};

}  // namespace soulstride
