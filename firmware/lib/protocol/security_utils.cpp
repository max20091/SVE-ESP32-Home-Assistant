#include "security_utils.h"

#include <limits.h>
#include <string.h>

namespace sve_security {
namespace {

char ascii_lower(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

bool hex_digit(char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
         (c >= 'A' && c <= 'F');
}

}  // namespace

bool constant_time_equal(const char* a, const char* b) {
  if (!a || !b) return false;
  const size_t la = strlen(a);
  const size_t lb = strlen(b);
  const size_t n = la > lb ? la : lb;
  volatile uint8_t diff = (la == lb) ? 0 : 1;
  for (size_t i = 0; i < n; ++i) {
    const uint8_t ca = i < la ? (uint8_t)a[i] : 0;
    const uint8_t cb = i < lb ? (uint8_t)b[i] : 0;
    diff |= (uint8_t)(ca ^ cb);
  }
  return diff == 0;
}

bool is_json_media_type(const char* value) {
  if (!value) return false;
  const char* p = value;
  while (*p == ' ' || *p == '\t') ++p;
  static const char kMedia[] = "application/json";
  for (size_t i = 0; kMedia[i]; ++i) {
    if (ascii_lower(p[i]) != kMedia[i]) return false;
  }
  p += sizeof(kMedia) - 1;
  while (*p == ' ' || *p == '\t') ++p;
  if (!*p) return true;
  if (*p != ';') return false;
  for (++p; *p; ++p) {
    const unsigned char c = (unsigned char)*p;
    if (c < 0x20 || c == 0x7F) return false;
  }
  return true;
}

bool valid_mac_address(const char* value) {
  if (!value || strlen(value) != 17) return false;
  for (size_t i = 0; i < 17; ++i) {
    if (i % 3 == 2) {
      if (value[i] != ':') return false;
    } else if (!hex_digit(value[i])) {
      return false;
    }
  }
  return true;
}

bool parse_u32(const char* value, uint32_t min, uint32_t max, uint32_t* out) {
  if (!value || !*value || !out || min > max) return false;
  uint32_t v = 0;
  for (const char* p = value; *p; ++p) {
    if (*p < '0' || *p > '9') return false;
    const uint32_t digit = (uint32_t)(*p - '0');
    if (v > (UINT32_MAX - digit) / 10u) return false;
    v = v * 10u + digit;
  }
  if (v < min || v > max) return false;
  *out = v;
  return true;
}

bool parse_switch(const char* value, bool* out) {
  if (!value || !out) return false;
  if (strcmp(value, "0") == 0) {
    *out = false;
    return true;
  }
  if (strcmp(value, "1") == 0) {
    *out = true;
    return true;
  }
  return false;
}

}  // namespace sve_security
