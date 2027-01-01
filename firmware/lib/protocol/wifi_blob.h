#pragma once
#include <stddef.h>
#include <stdint.h>

// Compact browser-provisioned Wi-Fi config blob. The browser flasher writes
// this to the dedicated "wifi" data partition; all multi-byte fields are
// little-endian.
constexpr size_t kWifiBlobSize = 112;
constexpr uint8_t kWifiBlobVersion = 1;
constexpr size_t kWifiBlobMaxSsid = 32;
constexpr size_t kWifiBlobMaxPass = 63;

uint32_t wifi_blob_crc32(const uint8_t* data, size_t len);
bool wifi_blob_decode(const uint8_t* data, size_t len, char* ssid,
                      size_t ssid_size, char* pass, size_t pass_size);
