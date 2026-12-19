#include "command.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace soulstride {

namespace {

bool wordIs(const char* s, size_t n, const char* w) {
  return std::strlen(w) == n && std::strncmp(s, w, n) == 0;
}

}  // namespace

Command parseCommand(const char* text) {
  Command c;
  if (!text) return c;
  while (*text && std::isspace(static_cast<unsigned char>(*text))) ++text;
  const char* end = text;
  while (*end && !std::isspace(static_cast<unsigned char>(*end))) ++end;
  const size_t n = size_t(end - text);

  const char* arg = end;
  while (*arg && std::isspace(static_cast<unsigned char>(*arg))) ++arg;
  const bool has_arg = *arg != '\0';

  if (wordIs(text, n, "speed") || wordIs(text, n, "incline")) {
    if (!has_arg) return c;
    char* num_end = nullptr;
    const float v = std::strtof(arg, &num_end);
    if (num_end == arg || !std::isfinite(v)) return c;
    while (*num_end && std::isspace(static_cast<unsigned char>(*num_end)))
      ++num_end;
    if (*num_end != '\0') return c;  // trailing garbage
    c.kind = wordIs(text, n, "speed") ? CommandKind::Speed : CommandKind::Incline;
    c.value = v;
    return c;
  }
  if (has_arg) return c;  // the other commands take no argument
  if (wordIs(text, n, "start")) c.kind = CommandKind::Start;
  else if (wordIs(text, n, "pause")) c.kind = CommandKind::Pause;
  else if (wordIs(text, n, "stop")) c.kind = CommandKind::Stop;
  else if (wordIs(text, n, "hb")) c.kind = CommandKind::Heartbeat;
  else if (wordIs(text, n, "status")) c.kind = CommandKind::Status;
  else if (wordIs(text, n, "help")) c.kind = CommandKind::Help;
  else if (wordIs(text, n, "wstart")) c.kind = CommandKind::WorkoutStart;
  else if (wordIs(text, n, "wpause")) c.kind = CommandKind::WorkoutPause;
  else if (wordIs(text, n, "wresume")) c.kind = CommandKind::WorkoutResume;
  else if (wordIs(text, n, "wstop")) c.kind = CommandKind::WorkoutStop;
  return c;
}

}  // namespace soulstride
