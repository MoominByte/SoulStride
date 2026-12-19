// SoulStride — executes parsed commands (console and web UI). loop() only.
#pragma once

#include <cstdint>

#include "command.h"

namespace soulstride {

// Runs `c` against the treadmill. Returns nullptr on success, else a short
// French message for the user (also logged). Never call from another task:
// the web UI hands its commands over through a mailbox.
const char* applyCommand(const Command& c, uint32_t now_ms);

}  // namespace soulstride
