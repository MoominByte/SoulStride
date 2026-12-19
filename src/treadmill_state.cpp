#include "treadmill_state.h"

namespace soulstride {

StateStore g_state;

void StateStore::update(const ftms::TreadmillData& d, uint32_t now_ms) {
  portENTER_CRITICAL(&mux_);
  ftms::mergeTreadmillData(s_.data, d);  // T3S Plus splits each record
  s_.last_update_ms = now_ms;
  portEXIT_CRITICAL(&mux_);
}

void StateStore::setConnected(bool c) {
  portENTER_CRITICAL(&mux_);
  s_.connected = c;
  if (!c) {
    s_.control_granted = false;
    s_.data = ftms::TreadmillData{};  // never report a stale speed
  }
  portEXIT_CRITICAL(&mux_);
}

void StateStore::setCapabilities(const ftms::Features& f,
                                 const ftms::SpeedRange& s,
                                 const ftms::InclineRange& i,
                                 bool have_ranges) {
  portENTER_CRITICAL(&mux_);
  s_.features = f;
  s_.speed_range = s;
  s_.incline_range = i;
  s_.have_ranges = have_ranges;
  portEXIT_CRITICAL(&mux_);
}

void StateStore::setControlGranted(bool g) {
  portENTER_CRITICAL(&mux_);
  s_.control_granted = g;
  portEXIT_CRITICAL(&mux_);
}

TreadmillState StateStore::snapshot() const {
  portENTER_CRITICAL(&mux_);
  TreadmillState copy = s_;
  portEXIT_CRITICAL(&mux_);
  return copy;
}

}  // namespace soulstride
