// Host tests for the installed-layout to public-target mapping used by /ota.
#include <stdio.h>
#include <string.h>

#include "../src/ota_target.h"

static int failures = 0;
#define CHECK(cond, msg)                                  \
  do {                                                    \
    if (!(cond)) {                                        \
      printf("FAIL: %s\n", msg);                         \
      ++failures;                                         \
    } else {                                              \
      printf("ok: %s\n", msg);                           \
    }                                                     \
  } while (0)

int main() {
  CHECK(strcmp(ota_target::nameFromSlotSize(0x7E0000u), "16mb") == 0,
        "16 MB layout app slot maps to 16mb");
  CHECK(strcmp(ota_target::nameFromSlotSize(0x3C0000u), "8mb") == 0,
        "8 MB layout app slot maps to 8mb");
  CHECK(strcmp(ota_target::nameFromSlotSize(0x1C0000u), "4mb") == 0,
        "4 MB layout app slot maps to 4mb");
  CHECK(strcmp(ota_target::nameFromSlotSize(0x640000u), "unknown") == 0,
        "unknown app slot size maps to unknown");
  CHECK(strcmp(ota_target::nameFromSlotSize(0u), "unknown") == 0,
        "zero app slot size maps to unknown");
  if (failures) {
    printf("%d test(s) failed\n", failures);
    return 1;
  }
  printf("all tests passed\n");
  return 0;
}
