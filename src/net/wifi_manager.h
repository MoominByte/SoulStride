// SoulStride — Wi-Fi: station mode with credentials from NVS, setup access
// point "SoulStride-setup" when none are stored or the network is unreachable.
#pragma once

#include <atomic>
#include <cstdint>

namespace soulstride {

class WifiManager {
 public:
  void begin();
  void loop(uint32_t now_ms);
  // Saves credentials to NVS and restarts the board shortly after.
  void saveAndRestart(const char* ssid, const char* pass);
  // Restarts the board shortly after (lets the HTTP answer go out first).
  void restartSoon();
  bool apActive() const { return ap_; }
  // Station connected or setup AP up: the web UI (and OTA) is reachable.
  bool networkUp() const { return sta_up_ || ap_; }
  bool staUp() const { return sta_up_; }

 private:
  void startAp();

  bool have_creds_ = false;
  bool ap_ = false;
  bool sta_up_ = false;
  bool mdns_ = false;
  uint32_t since_ms_ = 0;
  std::atomic<uint32_t> restart_at_ms_{0};  // set from the web server task
  char ssid_[33] = {};
  char pass_[65] = {};
};

extern WifiManager g_wifi;

}  // namespace soulstride
