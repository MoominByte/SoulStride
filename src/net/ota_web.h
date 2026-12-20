// SoulStride — firmware upload over Wi-Fi (POST /update), Wi-Fi builds only.
// The async_tcp task streams the image into flash; loop() owns OtaPolicy and
// decides when an upload may begin and when to reboot.
#pragma once

#include <cstdint>

class AsyncWebServer;

namespace soulstride {

class OtaService {
 public:
  void begin(AsyncWebServer& server);  // registers GET and POST /update
  // loop() only.
  void loop(uint32_t now_ms, bool belt_running);
  void noteLocalConfirm(uint32_t now_ms);  // BOOT press
  bool startBlocked() const;               // refuse Start during an update
};

extern OtaService g_ota;

}  // namespace soulstride
