// SoulStride — first boot of an OTA image (all builds): confirm it once it
// runs with the network up, otherwise let the bootloader roll back.
#pragma once

#include <cstdint>

namespace soulstride {

void otaBootBegin();  // setup(), as early as possible
// loop(). network_ok: Wi-Fi station connected or setup AP up (always false
// in the footpod build, so a footpod image sent by OTA rolls back: it could
// not receive the next update). Never reboots under a moving belt.
void otaBootLoop(uint32_t now_ms, bool network_ok, bool belt_running);

}  // namespace soulstride
