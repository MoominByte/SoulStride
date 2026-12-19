// SoulStride — BLE central that connects to the treadmill's FTMS service.
#pragma once

#include <atomic>
#include <cstdint>

class NimBLEClient;

namespace soulstride {

class FtmsClient {
 public:
  void begin();
  // Call from loop(): drives scan / connect / reconnect state machine.
  void loop(uint32_t now_ms);

  bool connected() const;

  // ---- Control (Phase 2). All values must already be clamped by
  // SafetyGovernor. Each returns false if not connected / no control.
  bool requestControl();
  bool setTargetSpeed(float kmh);
  bool setTargetIncline(float pct);
  bool start();
  bool pause();
  bool stop();

  // ---- Called from the NimBLE host task. No allocation in these.
  void onFound(const uint8_t addr[6], uint8_t addr_type);
  void onDisconnected() { link_lost_.store(true); }
  void onData(uint32_t now_ms) { last_data_ms_.store(now_ms); }

 private:
  enum class Phase { Idle, Scanning, Connecting, Discovering, Ready, Backoff };
  void enter(Phase p, uint32_t now_ms);
  void startScan();
  bool discover();
  void dropLink(uint32_t now_ms, const char* why);

  Phase phase_ = Phase::Idle;
  uint32_t phase_since_ms_ = 0;
  uint32_t backoff_ms_ = 1000;

  NimBLEClient* client_ = nullptr;
  std::atomic<bool> found_{false};
  std::atomic<bool> link_lost_{false};
  std::atomic<uint32_t> last_data_ms_{0};
  uint8_t peer_addr_[6] = {};
  uint8_t peer_type_ = 0;
};

extern FtmsClient g_ftms;

}  // namespace soulstride
