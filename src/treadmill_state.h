// SoulStride — shared live state, written by the FTMS client, read by every
// output (footpod, web UI, MQTT, proxy). Single writer (BLE host task);
// readers take a snapshot under the lock.
#pragma once

#include <Arduino.h>

#include "ftms.h"

namespace soulstride {

struct TreadmillState {
  bool connected = false;
  uint32_t last_update_ms = 0;
  ftms::TreadmillData data;          // merged record (see mergeTreadmillData)
  ftms::Features features;
  ftms::SpeedRange speed_range;
  ftms::InclineRange incline_range;
  bool have_ranges = false;
  bool control_granted = false;      // Request Control acknowledged
};

class StateStore {
 public:
  // Merges a (possibly partial) notification into the current record.
  void update(const ftms::TreadmillData& d, uint32_t now_ms);
  void setConnected(bool c);
  void setCapabilities(const ftms::Features& f, const ftms::SpeedRange& s,
                       const ftms::InclineRange& i, bool have_ranges);
  void setControlGranted(bool g);
  TreadmillState snapshot() const;

 private:
  TreadmillState s_;
  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};

extern StateStore g_state;

}  // namespace soulstride
