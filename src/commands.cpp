#include "commands.h"

#include <Arduino.h>

#include "app.h"
#include "ble/ftms_client.h"
#include "treadmill_state.h"

namespace soulstride {

namespace {

const char* refuse(const char* msg) {
  log_w("refused: %s", msg);
  return msg;
}

bool beltRunning() {
  const TreadmillState s = g_state.snapshot();
  return s.data.has_speed && s.data.speed_kmh >= 0.5f;
}

}  // namespace

const char* applyCommand(const Command& c, uint32_t now_ms) {
  switch (c.kind) {
    case CommandKind::Help:
      log_i("commands: status | speed <km/h> | incline <%%> | start | pause | stop");
      log_i("start needs a BOOT press within 30 s; values are clamped to 1-14 km/h, 0-10 %%");
      return nullptr;
    case CommandKind::Status: {
      const TreadmillState s = g_state.snapshot();
      log_i("treadmill=%d control=%d speed=%.2f incline=%.1f start_allowed=%d",
            s.connected, s.control_granted, double(s.data.speed_kmh),
            double(s.data.incline_pct), g_safety.startAllowed(now_ms));
      return nullptr;
    }
    case CommandKind::Heartbeat:
      return nullptr;  // handled by the web UI session logic
    case CommandKind::Unknown:
      return refuse("Commande inconnue");
    default:
      break;
  }

  if (!g_ftms.controlAvailable()) return refuse("Tapis non connecté ou contrôle indisponible");

  switch (c.kind) {
    case CommandKind::Speed:
      if (!beltRunning()) return refuse("Courroie arrêtée : fais Start d'abord");
      g_ftms.setTargetSpeed(c.value);
      return nullptr;
    case CommandKind::Incline:
      if (!beltRunning()) return refuse("Courroie arrêtée : fais Start d'abord");
      g_ftms.setTargetIncline(c.value);
      return nullptr;
    case CommandKind::Start:
      if (!g_safety.startAllowed(now_ms))
        return refuse("Appuie sur BOOT puis Start dans les 30 s");
      if (!g_ftms.start(now_ms)) return refuse("Start refusé");
      return nullptr;
    case CommandKind::Pause:
      g_ftms.pause();
      return nullptr;
    case CommandKind::Stop:
      g_ftms.stop();
      return nullptr;
    default:
      return nullptr;
  }
}

}  // namespace soulstride
