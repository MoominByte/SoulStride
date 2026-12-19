#include "console.h"

#include <Arduino.h>

#include <cstdlib>
#include <cstring>

#include "app.h"
#include "ble/ftms_client.h"
#include "treadmill_state.h"

namespace soulstride {

namespace {

char g_line[48];
size_t g_len = 0;

bool parseFloat(const char* s, float& out) {
  char* end = nullptr;
  out = std::strtof(s, &end);
  return end != s;
}

void handle(char* line, uint32_t now) {
  char* arg = std::strchr(line, ' ');
  if (arg) *arg++ = '\0';
  float v = 0;

  if (!std::strcmp(line, "help")) {
    log_i("commands: status | speed <km/h> | incline <%%> | start | pause | stop");
    log_i("start needs a BOOT press within 30 s; values are clamped to 1-14 km/h, 0-10 %%");
  } else if (!std::strcmp(line, "status")) {
    const TreadmillState s = g_state.snapshot();
    log_i("treadmill=%d control=%d speed=%.2f incline=%.1f start_allowed=%d",
          s.connected, s.control_granted, double(s.data.speed_kmh),
          double(s.data.incline_pct), g_safety.startAllowed(now));
  } else if (!std::strcmp(line, "speed") && arg && parseFloat(arg, v)) {
    if (!g_ftms.setTargetSpeed(v) && !g_ftms.controlAvailable())
      log_w("speed: treadmill not ready");  // else FtmsClient logged why
  } else if (!std::strcmp(line, "incline") && arg && parseFloat(arg, v)) {
    if (!g_ftms.setTargetIncline(v) && !g_ftms.controlAvailable())
      log_w("incline: treadmill not ready");
  } else if (!std::strcmp(line, "start")) {
    if (!g_ftms.start(now))
      log_w("start refused: press BOOT first (or treadmill not ready)");
  } else if (!std::strcmp(line, "pause")) {
    if (!g_ftms.pause()) log_w("pause: treadmill not connected");
  } else if (!std::strcmp(line, "stop")) {
    if (!g_ftms.stop()) log_w("stop: treadmill not connected");
  } else if (line[0] != '\0') {
    log_w("unknown command '%s' (type 'help')", line);
  }
}

}  // namespace

void consolePoll(uint32_t now_ms) {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (c == '\r' || c == '\n') {
      g_line[g_len] = '\0';
      handle(g_line, now_ms);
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
