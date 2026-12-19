// SoulStride — runs interval workouts on the treadmill (loop() only).
#pragma once

#include <cstdint>

#include "workout.h"

namespace soulstride {

extern WorkoutSession g_workout;

// Parses and loads a workout ("5:00 6 0; 1:00 10 1 ..."). Returns nullptr on
// success, else a French message for the user.
const char* workoutLoadText(const char* text);
// Hands over a workout already parsed elsewhere (web server task).
const char* workoutLoadParsed(WorkoutParse r, const WorkoutStep* steps,
                              size_t n, size_t bad_line);

// Call every loop: applies step targets through FtmsClient (so through
// ControlQueue and SafetyGovernor) and tracks belt stops.
void workoutLoop(uint32_t now_ms);

// Latest user-facing notice ("Séance terminée", ...) and a counter that
// changes with each new notice, for the web UI to broadcast.
const char* workoutNotice(uint32_t& seq);

}  // namespace soulstride
