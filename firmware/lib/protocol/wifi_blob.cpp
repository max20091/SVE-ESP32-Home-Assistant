#include "wifi_blob.h"

#include <string.h>

namespace {

constexpr uint8_t kMagic[4] = {'S', 'V', 'W', '1'};
constexpr size_t kVersionOffset = 4;
constexpr size_t kSsidLenOffset = 6;
constexpr size_t kPassLenOffset = 7;
constexpr size_t kSsidOffset = 8;
constexpr size_t kPassOffset = 41;
constexpr size_t kReservedOffset = 105;
constexpr size_t kCrcOffset = 108;

uint16_t read_le16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t read_le32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

}  // namespace

uint32_t wifi_blob_crc32(const uint8_t* data, size_t len) {
  if (!data) return 0;
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return crc ^ 0xFFFFFFFFu;
}

bool wifi_blob_decode(const uint8_t* data, size_t len, char* ssid,
                      size_t ssid_size, char* pass, size_t pass_size) {
  if (!data || !ssid || !pass || len < kWifiBlobSize || ssid_size == 0 ||
      pass_size == 0) {
    return false;
  }
  if (memcmp(data, kMagic, sizeof kMagic) != 0) return false;
  if (read_le16(data + kVersionOffset) != kWifiBlobVersion) return false;
  for (size_t i = 0; i < 3; ++i) {
    if (data[kReservedOffset + i] != 0) return false;
  }
  if (read_le32(data + kCrcOffset) !=
      wifi_blob_crc32(data, kCrcOffset)) {
    return false;
  }

  const size_t ssid_len = data[kSsidLenOffset];
  const size_t pass_len = data[kPassLenOffset];
  if (ssid_len < 1 || ssid_len > kWifiBlobMaxSsid || pass_len < 8 ||
      pass_len > kWifiBlobMaxPass) {
    return false;
  }
  if (data[kSsidOffset + ssid_len] != 0 || data[kPassOffset + pass_len] != 0)
    return false;
  if (memchr(data + kSsidOffset, 0, ssid_len) != nullptr ||
      memchr(data + kPassOffset, 0, pass_len) != nullptr) {
    return false;
  }
  if (ssid_size < ssid_len + 1 || pass_size < pass_len + 1) return false;

  memcpy(ssid, data + kSsidOffset, ssid_len);
  ssid[ssid_len] = 0;
  memcpy(pass, data + kPassOffset, pass_len);
  pass[pass_len] = 0;
  return true;
}
