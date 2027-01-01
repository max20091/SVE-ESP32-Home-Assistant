// Headless ESP32-S3 bridge for the SVE/Senergytec inverter.
// No display, touch or SD: telemetry is exposed as JSON, pushed into Home
// Assistant, and served by a small self-contained fallback page at /. OTA
// updates use POST /update.
//
// Recovery: the boot counter in NVS counts unsuccessful boots. After
// RECOVERY_FAIL_THRESHOLD the app enters a minimal Wi-Fi/AP OTA-only mode that
// does not start BLE, HA or weather, so a bad image can be replaced over
// the network. A successful OTA or /api/recovery/clear resets the counter.
// The default 16 MB layout retains two ~7.875 MiB OTA slots; the 4 MB and 8 MB
// layouts use smaller dual OTA slots. The custom partition tables also carve a
// small wifi config partition; it stores optional browser-provisioned Wi-Fi
// credentials without touching NVS.

#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_system.h>

#include "ble_links.h"
#include "build_stamp.h"
#include "config.h"
#include "ha_push.h"
#include "telemetry.h"
#include "web_api.h"
#include "weather.h"

static bool g_mdns_started = false;
static bool g_recovery_mode = false;
static bool g_fails_cleared = false;

static void write_boot_fails(uint8_t v) {
  Preferences p;
  p.begin("sve_boot", false);
  p.putUChar("fails", v);
  p.end();
}

static void start_mdns_once() {
  static uint32_t next_attempt = 0;
  if (g_mdns_started || WiFi.status() != WL_CONNECTED) return;
  if (millis() < next_attempt) return;
  next_attempt = millis() + 5000;
  if (MDNS.begin(WIFI_HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    g_mdns_started = true;
    Serial.printf("HEADLESS_IP=%s\n", WiFi.localIP().toString().c_str());
    Serial.printf("mDNS: http://%s.local/\n", WIFI_HOSTNAME);
  } else {
    Serial.println("mDNS: begin failed, will retry");
  }
}

static void start_recovery() {
  Serial.println("RECOVERY: BLE/HA/weather disabled; Wi-Fi/AP OTA only");
  Serial.println("RECOVERY: POST /update or GET /api/recovery/clear");
  web_start(true);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  const esp_reset_reason_t rr = esp_reset_reason();
  Preferences bp;
  bp.begin("sve_boot", false);
  uint8_t fails = bp.getUChar("fails", 0);
  const String prev_build = bp.getString("build", "");
  if (rr == ESP_RST_POWERON || prev_build != FW_BUILD_STAMP) {
    fails = 0;
    bp.putString("build", FW_BUILD_STAMP);
  }
  g_recovery_mode = fails >= RECOVERY_FAIL_THRESHOLD;
  if (!g_recovery_mode) {
    if (fails < 255) ++fails;
    bp.putUChar("fails", fails);
  }
  bp.end();

  Serial.printf("\nBOOT %s build %s\n", FW_VERSION, FW_BUILD_STAMP);
  Serial.printf("chip=%s rev=%u flash=%u reset=%d fails=%u recovery=%u\n",
                ESP.getChipModel(), (unsigned)ESP.getChipRevision(),
                (unsigned)ESP.getFlashChipSize(), (int)rr, (unsigned)fails,
                g_recovery_mode ? 1u : 0u);

  if (g_recovery_mode) {
    start_recovery();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.printf("AP: http://%s/\n", WiFi.softAPIP().toString().c_str());
    }
    return;
  }

  Preferences p;
  p.begin("sve", true);
  const uint8_t invble = p.getUChar("invble", 255);
  const uint8_t invlink = p.getUChar("invlink", 0);
  p.end();

  // Old firmware stored invlink: 0 = BLE, 1 = Wi-Fi/cloud, 2 = off.
  // Once invble exists it is the only BLE preference.
  const bool ble_on = (invble != 255) ? (invble != 0) : (invlink == 0);
  ble_set_inverter_enabled(ble_on);
  ble_set_inverter_burst(false);

  configTime(7 * 3600, 0, "pool.ntp.org", "time.google.com");  // UTC+7

  ble_start();
  web_start(false);
  ha_push_start();

  if (WiFi.status() == WL_CONNECTED) {
    start_mdns_once();
  } else {
    Serial.printf("AP: http://%s/\n", WiFi.softAPIP().toString().c_str());
  }
}

void loop() {
  if (g_recovery_mode) {
    web_loop();
    start_mdns_once();
    delay(10);
    return;
  }

  web_loop();
  weather_tick();
  start_mdns_once();

  if (!g_fails_cleared && WiFi.status() == WL_CONNECTED && millis() >= RECOVERY_HEALTHY_MS) {
    write_boot_fails(0);
    g_fails_cleared = true;
    Serial.println("BOOT: healthy, failure counter cleared");
  }
  delay(10);
}
