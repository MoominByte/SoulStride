// SoulStride — over-the-air update policy (pure logic, owned by loop()).
// The web server task only streams the image into flash; every decision
// (may an upload begin, when to reboot, whether the new image is healthy)
// is taken here so it can be tested natively.
#pragma once

#include <cstdint>

namespace soulstride {

enum class OtaRefusal : uint8_t {
  None,
  BeltRunning,     // never flash or reboot under a moving belt
  NoLocalConfirm,  // BOOT not pressed in the last kConfirmWindowMs
  Busy,            // an upload is already running or waiting to reboot
};

// French message for the user, nullptr for None.
const char* otaRefusalText(OtaRefusal r);

class OtaPolicy {
 public:
  static constexpr uint32_t kConfirmWindowMs = 60000;
  static constexpr uint32_t kUploadTimeoutMs = 180000;  // stalled upload
  static constexpr uint32_t kRebootDelayMs = 1500;      // HTTP reply goes out

  enum class State : uint8_t { Idle, Uploading, Ready };

  // BOOT press (the same button that allows a remote start).
  void noteLocalConfirm(uint32_t now_ms) { confirm_ms_ = now_ms; has_confirm_ = true; }
  bool confirmRecent(uint32_t now_ms) const;

  OtaRefusal canBegin(uint32_t now_ms, bool belt_running) const;
  // Upload accepted: the confirmation is consumed (one BOOT = one upload).
  void begun(uint32_t now_ms);
  // Image fully written and verified (ok) or aborted / failed (!ok).
  void finished(uint32_t now_ms, bool ok);
  // Drops a stalled upload (client vanished mid-transfer).
  void tick(uint32_t now_ms);

  // Reboot into the new image: only once Ready, after the delay, belt stopped.
  bool shouldReboot(uint32_t now_ms, bool belt_running) const;
  // While an upload runs or a reboot is pending, Start must be refused.
  bool startBlocked() const { return state_ != State::Idle; }
  State state() const { return state_; }

 private:
  State state_ = State::Idle;
  uint32_t since_ms_ = 0;
  uint32_t confirm_ms_ = 0;
  bool has_confirm_ = false;
};

// First boot of a new OTA image: the bootloader rolls back to the previous
// one unless the image confirms itself. It does so once it has run for
// kHealthyAfterMs with the network up (so a further OTA stays possible);
// without network for kGiveUpAfterMs it asks for a rollback.
class RollbackCheck {
 public:
  static constexpr uint32_t kHealthyAfterMs = 30000;
  static constexpr uint32_t kGiveUpAfterMs = 180000;

  enum class Verdict : uint8_t { Wait, MarkValid, RollBack };

  // Call every loop while the image is pending verification.
  Verdict check(uint32_t uptime_ms, bool network_ok) const;
};

}  // namespace soulstride
