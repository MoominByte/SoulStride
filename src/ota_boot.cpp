#include "ota_boot.h"

#include <Arduino.h>
#include <esp_ota_ops.h>

#include "ota.h"

// The Arduino core marks every image valid at boot unless this returns true.
// We confirm (or reject) a freshly flashed OTA image ourselves, below. Images
// flashed over USB are never "pending verify", so this changes nothing there.
extern "C" bool verifyRollbackLater() { return true; }

namespace soulstride {

namespace {
bool g_pending = false;
bool g_wait_logged = false;
RollbackCheck g_check;
}  // namespace

void otaBootBegin() {
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  if (run && esp_ota_get_state_partition(run, &st) == ESP_OK &&
      st == ESP_OTA_IMG_PENDING_VERIFY) {
    g_pending = true;
    log_w("OTA: first boot of a new image on '%s', pending verification", run->label);
  }
}

void otaBootLoop(uint32_t now_ms, bool network_ok, bool belt_running) {
  if (!g_pending) return;
  switch (g_check.check(now_ms, network_ok)) {
    case RollbackCheck::Verdict::MarkValid:
      esp_ota_mark_app_valid_cancel_rollback();
      g_pending = false;
      log_i("OTA: new image confirmed (network up after %lu ms)",
            static_cast<unsigned long>(now_ms));
      break;
    case RollbackCheck::Verdict::RollBack:
      if (belt_running) {
        if (!g_wait_logged) log_w("OTA: image unhealthy, rollback waits for the belt to stop");
        g_wait_logged = true;
        return;
      }
      log_e("OTA: no network since boot, rolling back to the previous image");
      delay(100);
      esp_ota_mark_app_invalid_rollback_and_reboot();
      break;
    default:
      break;
  }
}

}  // namespace soulstride
