#include "ota.h"

namespace soulstride {

const char* otaRefusalText(OtaRefusal r) {
  switch (r) {
    case OtaRefusal::BeltRunning: return "Courroie en marche : arrête le tapis avant la mise à jour";
    case OtaRefusal::NoLocalConfirm: return "Appuie sur BOOT puis envoie la mise à jour dans les 60 s";
    case OtaRefusal::Busy: return "Mise à jour déjà en cours";
    default: return nullptr;
  }
}

bool OtaPolicy::confirmRecent(uint32_t now) const {
  return has_confirm_ && (now - confirm_ms_) <= kConfirmWindowMs;  // wrap-safe
}

OtaRefusal OtaPolicy::canBegin(uint32_t now, bool belt_running) const {
  if (state_ != State::Idle) return OtaRefusal::Busy;
  if (belt_running) return OtaRefusal::BeltRunning;
  if (!confirmRecent(now)) return OtaRefusal::NoLocalConfirm;
  return OtaRefusal::None;
}

void OtaPolicy::begun(uint32_t now) {
  state_ = State::Uploading;
  since_ms_ = now;
  has_confirm_ = false;
}

void OtaPolicy::finished(uint32_t now, bool ok) {
  if (state_ != State::Uploading) return;
  state_ = ok ? State::Ready : State::Idle;
  since_ms_ = now;
}

void OtaPolicy::tick(uint32_t now) {
  if (state_ == State::Uploading && now - since_ms_ > kUploadTimeoutMs)
    state_ = State::Idle;
}

bool OtaPolicy::shouldReboot(uint32_t now, bool belt_running) const {
  return state_ == State::Ready && !belt_running && now - since_ms_ >= kRebootDelayMs;
}

RollbackCheck::Verdict RollbackCheck::check(uint32_t uptime, bool network_ok) const {
  if (uptime >= kHealthyAfterMs && network_ok) return Verdict::MarkValid;
  if (uptime >= kGiveUpAfterMs) return Verdict::RollBack;
  return Verdict::Wait;
}

}  // namespace soulstride
