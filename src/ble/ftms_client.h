// SoulStride — BLE central that connects to the treadmill's FTMS service.
#pragma once

#include <cstdint>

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

 private:
  enum class Phase { Idle, Scanning, Connecting, Discovering, Ready, Backoff };
  Phase phase_ = Phase::Idle;
  uint32_t phase_since_ms_ = 0;
  uint32_t backoff_ms_ = 1000;
};

extern FtmsClient g_ftms;

}  // namespace soulstride
