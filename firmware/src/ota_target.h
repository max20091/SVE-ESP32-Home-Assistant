#pragma once
#include <stdint.h>

namespace ota_target {

// The app slot size is a property of the installed partition table, so it is a
// better target identifier for OTA than the flash chip size or a user choice.
inline const char* nameFromSlotSize(uint32_t bytes) {
  if (bytes == 0x7E0000u) return "16mb";
  if (bytes == 0x3C0000u) return "8mb";
  if (bytes == 0x1C0000u) return "4mb";
  return "unknown";
}

}  // namespace ota_target
