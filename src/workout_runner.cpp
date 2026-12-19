#include "workout_runner.h"

#include <Arduino.h>

#include <cstdio>

#include "ble/ftms_client.h"
#include "config.h"
#include "treadmill_state.h"

namespace soulstride {

WorkoutSession g_workout;

namespace {

char g_notice[96] = "";
uint32_t g_notice_seq = 0;
char g_load_msg[96];

void notify(const char* m) {
  std::snprintf(g_notice, sizeof g_notice, "%s", m);
  ++g_notice_seq;
  log_i("workout: %s", m);
}

bool beltRunning() {
  const TreadmillState s = g_state.snapshot();
  return s.data.has_speed && s.data.speed_kmh >= 0.5f;
}

}  // namespace

const char* workoutLoadParsed(WorkoutParse r, const WorkoutStep* steps,
                              size_t n, size_t bad_line) {
  switch (r) {
    case WorkoutParse::Empty: return "Séance vide";
    case WorkoutParse::TooManySteps: return "Trop d'étapes (32 au maximum)";
    case WorkoutParse::BadLine:
      std::snprintf(g_load_msg, sizeof g_load_msg,
                    "Ligne %u invalide : durée vitesse inclinaison "
                    "(1-14 km/h, 0-10 %%)",
                    unsigned(bad_line));
      return g_load_msg;
    case WorkoutParse::Ok: break;
  }
  if (g_workout.load(steps, n) == WorkoutSession::Result::Busy)
    return "Arrête la séance en cours d'abord";
  uint32_t total = 0;
  for (size_t i = 0; i < n; ++i) total += steps[i].duration_s;
  std::snprintf(g_load_msg, sizeof g_load_msg,
                "Séance chargée : %u étapes, %lu min %02lu",
                unsigned(n), static_cast<unsigned long>(total / 60),
                static_cast<unsigned long>(total % 60));
  notify(g_load_msg);
  return nullptr;
}

const char* workoutLoadText(const char* text) {
  static WorkoutStep steps[WorkoutPlayer::kMaxSteps];
  size_t n = 0, bad = 0;
  const WorkoutParse r = parseWorkout(text, config::kSafety, steps,
                                      WorkoutPlayer::kMaxSteps, n, bad);
  return workoutLoadParsed(r, steps, n, bad);
}

void workoutLoop(uint32_t now_ms) {
  WorkoutStep s;
  WorkoutSession::Notice notice;
  const bool apply = g_workout.tick(now_ms, beltRunning(), s, notice);
  if (apply) {
    g_ftms.setTargetSpeed(s.speed_kmh);
    g_ftms.setTargetIncline(s.incline_pct);
    char m[96];
    const WorkoutPlayer& p = g_workout.player();
    std::snprintf(m, sizeof m, "Étape %u/%u : %.1f km/h, %.0f %%",
                  unsigned(p.stepIndex() + 1), unsigned(p.stepCount()),
                  double(s.speed_kmh), double(s.incline_pct));
    notify(m);
  }
  if (notice == WorkoutSession::Notice::PausedBeltStopped)
    notify("Séance en pause (courroie arrêtée) : BOOT + Start, puis Reprendre");
  else if (notice == WorkoutSession::Notice::Finished)
    notify("Séance terminée (la courroie garde la dernière vitesse)");
}

const char* workoutNotice(uint32_t& seq) {
  seq = g_notice_seq;
  return g_notice;
}

}  // namespace soulstride
