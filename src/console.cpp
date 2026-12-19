#include "console.h"

#include <Arduino.h>

#include "command.h"
#include "commands.h"

namespace soulstride {

namespace {
char g_line[48];
size_t g_len = 0;
}  // namespace

void consolePoll(uint32_t now_ms) {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (c == '\r' || c == '\n') {
      g_line[g_len] = '\0';
      if (g_len > 0) applyCommand(parseCommand(g_line), now_ms);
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
