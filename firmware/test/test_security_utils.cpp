#include <stdio.h>
#include <string.h>

#include "../lib/protocol/security_utils.h"

static int failures = 0;
#define CHECK(cond, msg)                                   \
  do {                                                     \
    if (!(cond)) {                                         \
      printf("FAIL: %s\n", msg);                           \
      ++failures;                                          \
    } else {                                               \
      printf("ok: %s\n", msg);                            \
    }                                                      \
  } while (0)

int main() {
  using namespace sve_security;
  CHECK(constant_time_equal("sve-token", "sve-token"), "equal strings match");
  CHECK(!constant_time_equal("sve-token", "sve-tokeN"), "different byte rejected");
  CHECK(!constant_time_equal("sve-token", "sve-token2"), "different length rejected");
  CHECK(!constant_time_equal(nullptr, "x") && !constant_time_equal("x", nullptr),
        "null input rejected");

  CHECK(is_json_media_type("application/json"), "plain application/json accepted");
  CHECK(is_json_media_type("Application/JSON; charset=utf-8"),
        "case-insensitive type with parameter accepted");
  CHECK(is_json_media_type("  application/json  "), "surrounding whitespace accepted");
  CHECK(!is_json_media_type("application/jsonp"), "json suffix rejected");
  CHECK(!is_json_media_type("application/json, text/plain"),
        "comma-separated type list rejected");
  CHECK(!is_json_media_type("text/plain"), "plain text rejected");
  CHECK(!is_json_media_type(""), "empty content type rejected");
  CHECK(!is_json_media_type("application/json\r\nX: y"),
        "header control characters rejected");

  CHECK(valid_mac_address("AA:BB:CC:DD:EE:FF"), "uppercase MAC accepted");
  CHECK(valid_mac_address("aa:01:2b:3c:4d:5e"), "lowercase MAC accepted");
  CHECK(!valid_mac_address("AA:BB:CC:DD:EE"), "short MAC rejected");
  CHECK(!valid_mac_address("AA-BB-CC-DD-EE-FF"), "dash MAC rejected");
  CHECK(!valid_mac_address("GG:BB:CC:DD:EE:FF"), "non-hex MAC rejected");
  CHECK(!valid_mac_address(nullptr), "null MAC rejected");

  uint32_t v = 0;
  CHECK(parse_u32("250", 250, 60000, &v) && v == 250, "lower bound accepted");
  CHECK(parse_u32("60000", 250, 60000, &v) && v == 60000, "upper bound accepted");
  CHECK(!parse_u32("249", 250, 60000, &v), "below lower bound rejected");
  CHECK(!parse_u32("60001", 250, 60000, &v), "above upper bound rejected");
  CHECK(!parse_u32("1x", 0, 100, &v), "trailing junk rejected");
  CHECK(!parse_u32("+1", 0, 100, &v), "sign rejected");
  CHECK(!parse_u32(" 1", 0, 100, &v), "leading space rejected");
  CHECK(!parse_u32("", 0, 100, &v), "empty number rejected");
  CHECK(!parse_u32("4294967296", 0, UINT32_MAX, &v), "overflow rejected");

  bool b = false;
  CHECK(parse_switch("1", &b) && b, "switch 1 accepted");
  CHECK(parse_switch("0", &b) && !b, "switch 0 accepted");
  CHECK(!parse_switch("true", &b), "non-numeric switch rejected");
  CHECK(!parse_switch("01", &b), "multi-digit switch rejected");
  CHECK(!parse_switch(nullptr, &b), "null switch rejected");

  printf(failures ? "\n%d FAILURE(S)\n" : "\nall tests passed\n", failures);
  return failures ? 1 : 0;
}
