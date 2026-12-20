#include "broadcast.h"

#include <cmath>
#include <cstring>

namespace broadcast {

int16_t inclineTenths(bool valid, float incline_pct) {
  if (!valid || std::isnan(incline_pct)) return kInclineUnavailable;
  float t = std::round(incline_pct * 10.0f);
  if (t > 1000.0f) t = 1000.0f;   // +-100 %: far beyond any treadmill
  if (t < -1000.0f) t = -1000.0f;
  return int16_t(t);
}

size_t buildAdvertisement(const AdvFields& f, uint8_t* out) {
  const size_t name_len = f.name ? std::strlen(f.name) : 0;
  const size_t need = 3 +                                  // flags
                      (f.uuid_count ? 2 + 2 * f.uuid_count : 0) +
                      4 +                                  // appearance
                      (name_len ? 2 + name_len : 0) +
                      6;                                   // incline
  if (need > kMaxAdvLen) return 0;

  size_t n = 0;
  out[n++] = 2;     // Flags: LE general discoverable, BR/EDR not supported
  out[n++] = 0x01;
  out[n++] = 0x06;
  if (f.uuid_count) {
    out[n++] = uint8_t(1 + 2 * f.uuid_count);
    out[n++] = 0x03;  // complete list of 16-bit service UUIDs
    for (size_t i = 0; i < f.uuid_count; ++i) {
      out[n++] = uint8_t(f.uuids16[i] & 0xFF);
      out[n++] = uint8_t(f.uuids16[i] >> 8);
    }
  }
  out[n++] = 3;
  out[n++] = 0x19;  // appearance
  out[n++] = uint8_t(f.appearance & 0xFF);
  out[n++] = uint8_t(f.appearance >> 8);
  if (name_len) {
    out[n++] = uint8_t(1 + name_len);
    out[n++] = 0x09;  // complete local name
    std::memcpy(out + n, f.name, name_len);
    n += name_len;
  }
  n += buildBeacon(f.incline_tenths, out + n);
  return n;
}

size_t buildBeacon(int16_t incline_tenths, uint8_t* out) {
  size_t n = 0;
  const uint16_t inc = uint16_t(incline_tenths);
  out[n++] = 5;
  out[n++] = 0xFF;  // manufacturer specific data
  out[n++] = uint8_t(kCompanyId & 0xFF);
  out[n++] = uint8_t(kCompanyId >> 8);
  out[n++] = uint8_t(inc & 0xFF);
  out[n++] = uint8_t(inc >> 8);
  return n;
}

void randomStaticFrom(const uint8_t public_addr[6], uint8_t out[6]) {
  static const uint8_t kMix[6] = {0x5A, 0xA5, 0x3C, 0xC3, 0x69, 0x96};
  for (int i = 0; i < 6; ++i) out[i] = uint8_t(public_addr[i] ^ kMix[i]);
  out[5] |= 0xC0;  // random static: two most significant bits set
}

}  // namespace broadcast
