#pragma once
#include <stddef.h>
#include <stdint.h>

// Small, dependency-free helpers shared by the web API and the settings
// service. Keeping them here lets the host tests exercise the auth-parsing
// rules without pulling in Arduino/WebServer headers.
namespace sve_security {

// Compares two NUL-terminated strings without stopping at the first mismatch.
// The lengths are not secret (tokens are fixed-length), so only the contents
// are compared in constant time.
bool constant_time_equal(const char* a, const char* b);

// Accepts only the application/json media type, optionally followed by
// parameters such as "; charset=utf-8". Rejects "application/jsonp" and
// comma-separated type lists.
bool is_json_media_type(const char* value);

// Strict 17-character colon-separated hex MAC, e.g. AA:BB:CC:DD:EE:FF.
bool valid_mac_address(const char* value);

// Strict unsigned decimal in [min, max]; no sign, whitespace or trailing junk.
bool parse_u32(const char* value, uint32_t min, uint32_t max, uint32_t* out);

// Strict "0" / "1" switch used by runtime toggles.
bool parse_switch(const char* value, bool* out);

}  // namespace sve_security
