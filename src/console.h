// SoulStride — serial test console for treadmill control (CONTROL builds).
#pragma once

#include <cstdint>

namespace soulstride {

// Reads commands from the USB serial port (no allocation), see
// parseCommand(): help | status | speed <km/h> | incline <%> | start |
// pause | stop | wload <steps> | wstart | wpause | wresume | wstop.
// "start" needs a BOOT button press within the last 30 s.
void consolePoll(uint32_t now_ms);

}  // namespace soulstride
