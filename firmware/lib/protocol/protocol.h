#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../../src/telemetry.h"

// Transport-agnostic decoder interface for the SVE inverter. The concrete
// decoder lives in inverter.cpp; this header only carries the shared frame
// size contract.

namespace inverter {
  constexpr size_t kMaxFrame = 256;
  size_t buildPoll(uint8_t cmd, uint8_t* dst, size_t cap);   // TODO P2
  bool feed(const uint8_t* buf, size_t len, Telemetry& out); // TODO P2
}
