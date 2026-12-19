// SoulStride — application-wide singletons shared between modules.
#pragma once

#include "safety.h"

namespace soulstride {

// The only SafetyGovernor. Every Control Point value goes through it
// (ControlQueue clamps at send time).
extern SafetyGovernor g_safety;

}  // namespace soulstride
