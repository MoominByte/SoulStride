#include "console.h"

#include <Arduino.h>

#include <cstring>

#include "command.h"
#include "commands.h"
#include "workout_runner.h"

namespace soulstride {

namespace {
char g_line[512];  // long enough for "wload <32 steps>"
size_t g_len = 0;

void handleLine(char* line, uint32_t now_ms) {
  if (std::strncmp(line, "wload ", 6) == 0) {
    if (const char* m = workoutLoadText(line + 6)) log_w("refused: %s", m);
    return;
  }
  applyCommand(parseCommand(line), now_ms);
}
}  // namespace

void consolePoll(uint32_t now_ms) {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (c == '\r' || c == '\n') {
      g_line[g_len] = '\0';
      if (g_len > 0) handleLine(g_line, now_ms);
      g_len = 0;
    } else if (c == 0x08 || c == 0x7F) {  // backspace / delete
      if (g_len > 0) --g_len;
    } else if (c < 0x20) {
      // ignore other control characters
    } else if (g_len + 1 < sizeof g_line) {
      g_line[g_len++] = char(c);
    }
  }
}

}  // namespace soulstride
