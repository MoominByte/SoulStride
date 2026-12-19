// SoulStride — BLE central that connects to the treadmill's FTMS service.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

class NimBLEClient;
class NimBLERemoteCharacteristic;

namespace soulstride {

class FtmsClient {
 public:
  void begin();
  // Call from loop(): drives scan / connect / reconnect state machine.
  void loop(uint32_t now_ms);

  bool connected() const;

  // ---- Control (Phase 2, only when config::kEnableControl). These only
  // queue intent: ControlQueue clamps every value through g_safety when it
  // is sent, asks for control first and waits for each indication.
  // Each returns false if control is disabled or the treadmill is not ready.
  bool setTargetSpeed(float kmh);
  bool setTargetIncline(float pct);
  bool start(uint32_t now_ms);  // also false without a recent BOOT press
  bool pause();
  bool stop();
  bool controlAvailable() const;

  // ---- Called from the NimBLE host task. No allocation in these.
  void onFound(const uint8_t addr[6], uint8_t addr_type);
  void onDisconnected() { link_lost_.store(true); }
  void onData(uint32_t now_ms) { last_data_ms_.store(now_ms); }
  void onControlIndication(const uint8_t* data, size_t len);

 private:
  enum class Phase { Idle, Scanning, Connecting, Discovering, Ready, Backoff };
  void enter(Phase p, uint32_t now_ms);
  void startScan();
  bool discover();
  void dropLink(uint32_t now_ms, const char* why);
  void driveControl(uint32_t now_ms);

  Phase phase_ = Phase::Idle;
  uint32_t phase_since_ms_ = 0;
  uint32_t backoff_ms_ = 1000;

  NimBLEClient* client_ = nullptr;
  std::atomic<bool> found_{false};
  std::atomic<bool> link_lost_{false};
  std::atomic<uint32_t> last_data_ms_{0};
  uint8_t peer_addr_[6] = {};
  uint8_t peer_type_ = 0;

  NimBLERemoteCharacteristic* cp_ = nullptr;  // 0x2AD9, indications on
  // Last Control Point indication: bit 16 = valid, bits 15-8 = request
  // opcode, bits 7-0 = result. Written by the host task, read by loop().
  std::atomic<uint32_t> cp_mail_{0};
};

extern FtmsClient g_ftms;

}  // namespace soulstride
