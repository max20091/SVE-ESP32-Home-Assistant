#pragma once
// Copy this file to include/secrets.h and fill in your own values.
// include/secrets.h is git-ignored and must never be committed.

// Wi-Fi network the headless board should join. Leave empty to use AP fallback
// mode (SSID "SVE-S3-Headless", http://192.168.4.1/).
#define SECRET_WIFI_SSID ""
#define SECRET_WIFI_PASS ""

// Home Assistant REST: telemetry push and weather/solar forecast pull. Create a
// long-lived access token in HA (Profile -> Security -> Long-lived access tokens).
// The same token is used for both; leave it empty to disable both. Keep the real
// token only in include/secrets.h, never in git.
#define SECRET_HA_URL "http://homeassistant.local:8123"
#define SECRET_HA_TOKEN ""

// Optional PEM CA certificate for an https:// SECRET_HA_URL (for example a
// local certificate or public root chain). HTTPS HA URLs are rejected unless
// this is set; plain http:// remains allowed for a trusted LAN. Paste the PEM
// with real newlines inside the string.
#define SECRET_HA_CA_CERT ""

// Optional local override password for the ESP32 settings page. Leave empty to
// require the inverter's own installer password (read from register 0x303F).
// If set, either this value or the inverter password unlocks the settings page.
#define SECRET_WEB_SETTINGS_PASS ""

// Admin credential for privileged HTTP operations: firmware update (/update),
// reboot, recovery mode, BLE burst/scan and HA actions. The simple BLE on/off
// control is intentionally open on the LAN. Use a long
// random value (32+ characters), keep secrets.h mode 600, and send it in the
// X-SVE-Admin request header. If it is 8..63 characters long this value is also
// used as the WPA2 password of the SVE-S3-Headless fallback AP. If it is empty,
// normal mode still accepts an unlocked installer session token, but recovery
// mode cannot authenticate OTA/clear/reboot requests; the fallback AP then
// generates and persists a random WPA2 password (printed on the serial console).
#define SECRET_WEB_ADMIN_PASS ""
