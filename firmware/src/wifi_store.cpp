#include "wifi_store.h"

#include <esp_err.h>
#include <esp_partition.h>

#include "../lib/protocol/wifi_blob.h"

namespace {

constexpr esp_partition_subtype_t kWifiPartitionSubtype =
    static_cast<esp_partition_subtype_t>(0x40);
constexpr const char* kWifiPartitionLabel = "wifi";

}  // namespace

bool wifi_store_load(char* ssid, size_t ssid_size, char* pass, size_t pass_size) {
  const esp_partition_t* part = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, kWifiPartitionSubtype, kWifiPartitionLabel);
  if (!part || part->size < kWifiBlobSize) return false;

  uint8_t data[kWifiBlobSize];
  if (esp_partition_read(part, 0, data, sizeof data) != ESP_OK) return false;
  return wifi_blob_decode(data, sizeof data, ssid, ssid_size, pass, pass_size);
}
