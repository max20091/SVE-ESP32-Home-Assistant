#pragma once
// Optional manual override. Leave empty to auto-discover by GATT profile.
// Fill this in once you know the address (nRF Connect, or the app's log).
#define INVERTER_BLE_ADDR ""   // e.g. "aa:bb:cc:dd:ee:ff"

// Wi-Fi: credentials come from include/secrets.h (git-ignored). Copy
// include/secrets.example.h to include/secrets.h and fill it in. With an empty
// SSID the board starts an access point "SVE-S3-Headless" at http://192.168.4.1/.
#if defined(SVE_PUBLIC_BUILD)
#include "secrets.example.h"   // public distributor build: never include local secrets
#elif __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"   // placeholders so the project builds before setup
#endif

// Optional fixed LAN address so the API URL never changes. Leave
// WIFI_STATIC_IP empty to use DHCP. WIFI_HOSTNAME is used for DHCP and mDNS.
#define WIFI_HOSTNAME   "sve-s3"
#define WIFI_AP_SSID    "SVE-S3-Headless"
#define WIFI_STATIC_IP  ""
#define WIFI_GATEWAY    ""
#define WIFI_NETMASK    ""
#define WIFI_DNS        ""
#define WIFI_SSID SECRET_WIFI_SSID
#define WIFI_PASS SECRET_WIFI_PASS

// Home Assistant REST push (optional). The board posts live telemetry straight
// into HA's state machine so dashboards update faster than the Scrape
// integration's 10-minute default. SECRET_HA_URL / SECRET_HA_TOKEN live in the
// git-ignored include/secrets.h; an empty token disables the push task.
#ifndef SECRET_HA_URL
#define SECRET_HA_URL ""
#endif
#ifndef SECRET_HA_TOKEN
#define SECRET_HA_TOKEN ""
#endif
#ifndef SECRET_HA_CA_CERT
// Optional PEM CA for https:// HA URLs; an empty value rejects HTTPS and
// leaves plain http:// available for a trusted LAN.
#define SECRET_HA_CA_CERT ""
#endif
// Optional local override for the settings page. Empty = accept only the
// inverter's installer password read from register 0x303F (the SVE app lock).
#ifndef SECRET_WEB_SETTINGS_PASS
#define SECRET_WEB_SETTINGS_PASS ""
#endif
// Admin credential for privileged maintenance endpoints (OTA, reboot,
// recovery, BLE burst/scan and HA actions). The simple BLE on/off control is
// intentionally open on the LAN. Normal mode also accepts a
// valid installer settings session token. Leave empty only if this image is
// never expected to accept OTA/recovery requests; there is no built-in default.
#ifndef SECRET_WEB_ADMIN_PASS
#define SECRET_WEB_ADMIN_PASS ""
#endif
#define HA_URL SECRET_HA_URL
#define HA_TOKEN SECRET_HA_TOKEN
#define HA_PUSH_ENABLE 1
#define HA_PUSH_INTERVAL_MS 2000   // fast group: PV, grid, load, battery live values
#define HA_SLOW_INTERVAL_MS 10000  // energy totals and slow diagnostics
#define HA_FULL_RESEND_MS 60000    // resend even unchanged values to restore HA after a restart

// Forecast source in Home Assistant. weather.cpp polls these with the same
// HA_URL / HA_TOKEN as the telemetry push; the board no longer contacts
// Open-Meteo directly. Keep these in sync if the HA entities are renamed.
#define HA_WEATHER_ENTITY       "weather.open_meteo_home"
#define HA_SOLAR_HOURLY_ENTITY  "sensor.solar_forecast_hourly"
#define HA_SOLAR_NOW_ENTITY     "sensor.solar_forecast_now"
#define HA_CLOUD_ENTITY         "sensor.open_meteo_cloud_cover"
#define HA_HUMIDITY_ENTITY      "sensor.open_meteo_humidity"
#define HA_UV_ENTITY            "sensor.open_meteo_uv_max"
#define HA_SUN_HOURS_ENTITY     "sensor.open_meteo_sun_hours"
#define HA_WEATHER_CODE_ENTITY  "sensor.open_meteo_weather_code"

// OTA: lets future firmware updates happen over Wi-Fi (ArduinoOTA, LAN only).
// Set OTA_PASSWORD to a non-empty string to require it; empty = no auth, so
// only enable on a trusted network.
// ArduinoOTA (espota/UDP) is unused: updates go through the HTTP /update handler,
// which needs no extra libraries. Dropping it frees ~40 KB of flash.
#define OTA_ENABLE 0
 #define FW_VERSION "sve-s3 0.15"
#define OTA_HOSTNAME "sve-s3"
#define OTA_PASSWORD ""

// Boot-failure recovery. After this many consecutive aborted boots the app
// skips BLE, HA and weather and starts only a minimal Wi-Fi/AP OTA
// server, so a bad image can be replaced without USB. A power-on reset or a
// changed firmware build starts a fresh count. The counter is cleared after
// RECOVERY_HEALTHY_MS of Wi-Fi-connected operation or a successful OTA update.
#define RECOVERY_FAIL_THRESHOLD 3
#define RECOVERY_HEALTHY_MS 60000

// Web settings lock: password attempts are throttled and an unlocked session
// expires after this much idle time. The token is RAM-only and never persisted.
#define SETTINGS_SESSION_IDLE_MS 600000
#define SETTINGS_UNLOCK_MAX_FAILS 5
#define SETTINGS_UNLOCK_LOCKOUT_MS 30000
#define SETTINGS_UNLOCK_MAX_LOCKOUT_MS 300000
#define SETTINGS_UNLOCK_FAIL_RESET_MS 600000

// SVE/Senergytec inverter over BLE: service FF10, write FF11, notify FF12.
// The SVE app treats BLE and Wi-Fi as alternative links to the inverter, so
// keeping BLE connected (default) is what the app itself does. Burst mode
// (short sampling window, long quiet period) remains available at runtime if
// the inverter's Wi-Fi dongle needs to be free most of the time.
// Runtime: /api/ble?inv=1|0  (on/off), /api/ble?burst=1|0 (burst/hold).
#define INVERTER_BLE_ENABLE 1
#define INVERTER_BLE_MTU 256        // SVE app requests MTU 256

// Burst mode: when enabled, the board connects to the inverter only for a short
// window, samples, then stays away for the period, freeing the inverter's
// Wi-Fi dongle in between. Off by default so BLE stays connected when the BLE
// link is selected; enable at runtime: /api/ble?inv=1&burst=1
#define INVERTER_BURST_ENABLE 0
#define INVERTER_BURST_MS 10000
#define INVERTER_BURST_PERIOD_MS 900000

// Poll cadence: continuous back-to-back polling. BLE reply latency itself paces
// the loop; only a tiny yield is kept for the NimBLE host tasks.
#define INVERTER_POLL_MS 0          // no wait after a completed block cycle
#define BLE_LOOP_DELAY_MS 2         // yield to NimBLE between operations
#define LINK_BACKOFF_MS  30000       // inverter allows one client: retry slowly

// The inverter accepts one BLE client. Keep the link permanently for fresh
// telemetry; set nonzero values here to give the phone app a periodic window
// (for example 600000 and 60000 for a 60 s release every 10 minutes).
#define INVERTER_RELEASE_AFTER_MS 0
#define INVERTER_RELEASE_FOR_MS    0
#define SCAN_WINDOW_S    8
