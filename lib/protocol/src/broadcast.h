// SoulStride — connectionless broadcast of the incline in the advertising
// packet, read by the Connect IQ data field (phase 4).
//
// The watch already bonds SoulStride as a native foot pod, and a Connect IQ
// app cannot open its own connection to a device the watch has paired as a
// sensor. So the data field only scans: the incline rides in a Manufacturer
// Specific Data entry of the primary (legacy) advertising packet.
//
// Manufacturer Specific Data (AD type 0xFF), 4 bytes:
//   uint16 LE company id 0xFFFF (Bluetooth SIG: reserved for internal use)
//   sint16 LE incline in 0.1 %, kInclineUnavailable when unknown
// Speed is not broadcast: the watch already gets it from the foot pod.
#pragma once

#include <cstddef>
#include <cstdint>

namespace broadcast {

constexpr uint16_t kCompanyId = 0xFFFF;
constexpr int16_t kInclineUnavailable = 0x7FFF;
constexpr size_t kMaxAdvLen = 31;  // legacy advertising payload

// Incline in 0.1 % units, rounded; kInclineUnavailable when !valid.
int16_t inclineTenths(bool valid, float incline_pct);

struct AdvFields {
  const uint16_t* uuids16 = nullptr;  // complete list of 16-bit service UUIDs
  size_t uuid_count = 0;
  uint16_t appearance = 0;
  const char* name = nullptr;         // complete local name
  int16_t incline_tenths = kInclineUnavailable;
};

// Builds the whole primary advertising payload: flags, UUID list,
// appearance, name, then the incline. Returns its length, or 0 when it
// would not fit in kMaxAdvLen bytes. No allocation.
size_t buildAdvertisement(const AdvFields& f, uint8_t* out);

}  // namespace broadcast
