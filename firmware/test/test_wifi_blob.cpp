#include <stdio.h>
#include <string.h>

#include "../lib/protocol/wifi_blob.h"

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

static void put16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static void put32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void seal(uint8_t* b) {
  put32(b + 108, wifi_blob_crc32(b, 108));
}

static bool make_blob(uint8_t* b, const char* ssid, const char* pass) {
  memset(b, 0, kWifiBlobSize);
  b[0] = 'S'; b[1] = 'V'; b[2] = 'W'; b[3] = '1';
  put16(b + 4, kWifiBlobVersion);
  const size_t sl = strlen(ssid);
  const size_t pl = strlen(pass);
  if (sl > 32 || pl > 63) return false;
  b[6] = (uint8_t)sl;
  b[7] = (uint8_t)pl;
  memcpy(b + 8, ssid, sl);
  memcpy(b + 41, pass, pl);
  seal(b);
  return true;
}

int main() {
  CHECK(wifi_blob_crc32((const uint8_t*)"123456789", 9) == 0xCBF43926u,
        "CRC32 standard vector");
  CHECK(wifi_blob_crc32(nullptr, 0) == 0, "null CRC input rejected");

  uint8_t b[kWifiBlobSize];
  char ssid[33] = {0};
  char pass[64] = {0};
  CHECK(make_blob(b, "HomeLab", "correct horse"), "fixture built");
  CHECK(wifi_blob_decode(b, sizeof b, ssid, sizeof ssid, pass, sizeof pass),
        "valid blob decodes");
  CHECK(strcmp(ssid, "HomeLab") == 0, "SSID decoded");
  CHECK(strcmp(pass, "correct horse") == 0, "password decoded");

  CHECK(!wifi_blob_decode(b, kWifiBlobSize - 1, ssid, sizeof ssid, pass,
                          sizeof pass),
        "short blob rejected");
  CHECK(!wifi_blob_decode(nullptr, sizeof b, ssid, sizeof ssid, pass,
                          sizeof pass),
        "null blob rejected");
  uint8_t bad[kWifiBlobSize];
  memcpy(bad, b, sizeof bad); bad[0] = 'X'; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "bad magic rejected");
  memcpy(bad, b, sizeof bad); put16(bad + 4, 2); seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "bad version rejected");
  memcpy(bad, b, sizeof bad); bad[105] = 1; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "nonzero reserved byte rejected");
  memcpy(bad, b, sizeof bad); bad[108] ^= 1;
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "bad CRC rejected");
  memcpy(bad, b, sizeof bad); bad[6] = 0; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "empty SSID rejected");
  memcpy(bad, b, sizeof bad); bad[6] = 33; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "oversized SSID rejected");
  memcpy(bad, b, sizeof bad); bad[7] = 7; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "short password rejected");
  memcpy(bad, b, sizeof bad); bad[7] = 64; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "oversized password rejected");
  memcpy(bad, b, sizeof bad); bad[8 + 7] = 'X'; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "missing SSID terminator rejected");
  memcpy(bad, b, sizeof bad); bad[41 + 13] = 'X'; seal(bad);
  CHECK(!wifi_blob_decode(bad, sizeof bad, ssid, sizeof ssid, pass, sizeof pass),
        "missing password terminator rejected");
  char small[4] = {0};
  CHECK(!wifi_blob_decode(b, sizeof b, small, sizeof small, pass, sizeof pass),
        "undersized SSID output rejected");
  CHECK(!wifi_blob_decode(b, sizeof b, ssid, sizeof ssid, small, sizeof small),
        "undersized password output rejected");

  char s32[33];
  memset(s32, 'A', 32); s32[32] = 0;
  char p63[64];
  memset(p63, 'B', 63); p63[63] = 0;
  CHECK(make_blob(b, s32, p63), "maximum-size fixture built");
  CHECK(wifi_blob_decode(b, sizeof b, ssid, sizeof ssid, pass, sizeof pass) &&
        strcmp(ssid, s32) == 0 && strcmp(pass, p63) == 0,
        "maximum SSID/password accepted");

  printf(failures ? "\n%d FAILURE(S)\n" : "\nall tests passed\n", failures);
  return failures ? 1 : 0;
}
