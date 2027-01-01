#pragma once
#include <stddef.h>

// Load optional Wi-Fi credentials written by the browser flasher to the
// dedicated "wifi" data partition. Returns false when no valid blob exists.
bool wifi_store_load(char* ssid, size_t ssid_size, char* pass, size_t pass_size);
