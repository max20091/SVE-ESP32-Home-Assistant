#pragma once
#include <stdint.h>

struct HaPushStatus {
  bool configured;
  bool running;
  uint32_t sent;
  uint32_t failed;
  int32_t last_code;
  uint32_t last_ok_ms;
  uint32_t interval_ms;
  uint32_t slow_interval_ms;
};

// Starts the background push task (no-op if HA_TOKEN is empty). Safe to call
// after Wi-Fi has been initialised.
void ha_push_start();
HaPushStatus ha_push_status();
void ha_push_set_interval(uint32_t ms);
const char* ha_push_url();
