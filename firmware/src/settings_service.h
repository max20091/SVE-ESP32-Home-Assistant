#pragma once
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>

// Installer settings for the SVE inverter, exposed only after the installer
// password (register 0x303F) is presented. The catalog itself lives in
// lib/protocol/settings_catalog.h and is shared with the host tests.
namespace settings {

enum class Result : uint8_t {
  Ok,
  Locked,
  BadPassword,
  RateLimited,
  Offline,
  ReadFailed,
  InvalidId,
  InvalidValue,
  WriteFailed,
};

// Verifies the password and writes a 32-hex-character session token to out.
// On RateLimited, *retryAfterSec is the remaining lockout in seconds.
Result unlock(const char* password, char* tokenOut, size_t tokenCap,
              uint32_t* retryAfterSec = nullptr);

// Invalidates a session token (returns true only when it matched).
bool lock(const char* token);

// True when a token names the active, unexpired session. Does not extend the
// idle timer; used by the web API to authorize maintenance endpoints.
bool sessionActive(const char* token);

// Reads the catalog's register blocks and fills doc with {ok, locked,
// inverter_connected, groups, settings, block_errors}. Returns Locked for a
// missing/expired token. A failed block marks its settings unavailable but
// does not fail the whole request (unless every block failed).
Result read(const char* token, JsonDocument& doc);

// Writes one catalog setting (value in user-facing units; for Time settings
// the value is minutes since midnight), then reads the containing block back
// and verifies the raw register. readback receives the display value.
Result write(const char* token, const char* id, double value, double* readback = nullptr);

const char* errorName(Result r);

}  // namespace settings
