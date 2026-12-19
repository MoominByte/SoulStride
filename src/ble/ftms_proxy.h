// SoulStride — FTMS proxy: a Fitness Machine Service (0x1826) on the XIAO's
// own server, so an app (Zwift, Kinomap, Connect IQ) can follow and drive
// the treadmill while the XIAO holds the treadmill's only BLE slot.
//
// - Treadmill Data: re-encoded from g_state once per second.
// - Machine Status: the treadmill's notifications are relayed as-is.
// - Control Point: requests go through applyCommand(), so ControlQueue and
//   SafetyGovernor (clamps, BOOT for Start). The app that obtained control
//   losing its BLE link pauses the belt.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "command.h"

class NimBLEServer;
class NimBLECharacteristic;

namespace soulstride {

class FtmsProxy {
 public:
  void begin(NimBLEServer* server);  // before advertising starts
  void loop(uint32_t now_ms);

  // ---- NimBLE host task (no work, no allocation: hand over to loop()) ----
  void onControlWrite(uint16_t conn, const uint8_t* data, size_t len);
  void onDisconnect(uint16_t conn);
  void relayMachineStatus(const uint8_t* data, size_t len);

 private:
  struct Event {
    uint16_t conn = 0;
    bool disconnect = false;
    uint8_t len = 0;
    uint8_t data[8] = {};
  };
  static constexpr uint16_t kNoConn = 0xFFFF;

  void handleWrite(const Event& e, uint32_t now_ms);
  void respond(uint16_t conn, uint8_t opcode, uint8_t result);

  bool ready_ = false;
  NimBLECharacteristic* data_ = nullptr;
  NimBLECharacteristic* cp_ = nullptr;
  NimBLECharacteristic* status_ = nullptr;
  SpscMailbox<Event, 8> mail_;
  // Machine Status relay: bit 31 valid, bits 24-25 length, bytes 0-2.
  std::atomic<uint32_t> status_slot_{0};
  uint16_t controller_ = kNoConn;
  uint32_t last_data_ms_ = 0;
};

extern FtmsProxy g_proxy;

}  // namespace soulstride
