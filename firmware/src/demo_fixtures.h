#pragma once
#include "telemetry.h"

// Replays synthetic SVE/Senergytec Modbus frames through the same production
// decoder the BLE path uses. Used by /api/demo before the inverter is in range.
void demo_set(bool on);
bool demo_active();
bool demo_telemetry(Telemetry* out);
