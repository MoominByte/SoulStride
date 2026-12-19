// SoulStride — mobile web UI (HTTP + WebSocket) for treadmill control.
#pragma once

#include <cstdint>

namespace soulstride {

class WebUi {
 public:
  void begin();
  // loop() only: applies queued commands, heartbeat / link-loss logic,
  // broadcasts the state once per second.
  void loop(uint32_t now_ms);
};

extern WebUi g_web;

}  // namespace soulstride
