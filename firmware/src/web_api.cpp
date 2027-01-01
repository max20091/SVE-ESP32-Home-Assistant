#include "web_api.h"

#include <Arduino.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <math.h>
#include <Update.h>
#include <esp_system.h>
#include <esp_partition.h>
#include <NimBLEDevice.h>

#include "ble_links.h"
#include "config.h"
#include "weather.h"
#include "ha_push.h"
#include <Preferences.h>
#include "build_stamp.h"
#include "settings_service.h"
#include "security_utils.h"
#include "telemetry.h"
#include "web_ui.h"
#include "ota_ui.h"
#include "ota_target.h"
#include "demo_fixtures.h"
#include "wifi_store.h"

namespace {

WebServer server(80);
bool g_ap_fallback = false;   // running the fallback AP and still retrying STA
bool g_recovery_mode = false; // minimal Wi-Fi/OTA recovery server (no BLE)
uint32_t g_next_sta_retry = 0;
String g_wifi_ssid;
String g_wifi_pass;

void load_wifi_credentials() {
  char ssid[33] = {0};
  char pass[64] = {0};
  if (wifi_store_load(ssid, sizeof ssid, pass, sizeof pass)) {
    g_wifi_ssid = ssid;
    g_wifi_pass = pass;
    Serial.println("WiFi: using stored credentials");
    return;
  }
  g_wifi_ssid = WIFI_SSID;
  g_wifi_pass = WIFI_PASS;
}

// Normal mode serves a small fallback dashboard at / and JSON at /api/*.
// Home Assistant consumes /api/state directly. Recovery mode stays JSON-only
// so the OTA rescue path never depends on the UI asset.

const char* kJsonType = "application/json";
const char* kCspHtml =
    "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
    "connect-src 'self'; img-src 'self' data:; base-uri 'none'; "
    "form-action 'none'; frame-ancestors 'none'";
const char* kCspOtaHtml =
    "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
    "connect-src 'self' https://max20091.github.io; img-src 'self' data:; "
    "base-uri 'none'; form-action 'none'; frame-ancestors 'none'";
const char* kCspJson = "default-src 'none'; frame-ancestors 'none'";
constexpr size_t kMaxAuthHeader = 128;
bool g_ota_authorized = false;

void addSecurityHeaders(bool html, const char* csp = nullptr) {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("Referrer-Policy", "no-referrer");
  server.sendHeader("Permissions-Policy", "geolocation=(), microphone=(), camera=()");
  server.sendHeader("Content-Security-Policy", html ? (csp ? csp : kCspHtml) : kCspJson);
}

void sendJsonRaw(int code, const char* body) {
  addSecurityHeaders(false);
  server.send(code, kJsonType, body);
}

void sendJsonDoc(int code, JsonDocument& doc) {
  String out;
  out.reserve(measureJson(doc));
  serializeJson(doc, out);
  sendJsonRaw(code, out.c_str());
}

void sendText(int code, const char* body) {
  addSecurityHeaders(false);
  server.send(code, "text/plain", body);
}

bool privilegedOk() {
  const char* expected = SECRET_WEB_ADMIN_PASS;
  if (expected[0]) {
    const String supplied = server.header("X-SVE-Admin");
    if (supplied.length() > 0 && supplied.length() <= kMaxAuthHeader &&
        sve_security::constant_time_equal(supplied.c_str(), expected)) {
      return true;
    }
  }
  const String token = server.header("X-SVE-Token");
  if (token.length() > 0 && token.length() <= 64 &&
      settings::sessionActive(token.c_str())) {
    return true;
  }
  return false;
}

bool requirePrivileged() {
  if (privilegedOk()) return true;
  sendJsonRaw(401, "{\"ok\":false,\"error\":\"unauthorized\"}");
  return false;
}

// The fallback AP must never be open. Prefer the configured admin credential,
// otherwise keep a random per-device WPA2 password in NVS and print it only on
// the serial console (the recovery path when STA cannot connect).
const char* apFallbackPassword() {
  static char pass[64] = {0};
  const char* configured = SECRET_WEB_ADMIN_PASS;
  const size_t configured_len = strlen(configured);
  if (configured_len >= 8 && configured_len <= 63) return configured;

  Preferences p;
  p.begin("sve", false);
  const String saved = p.getString("appass", "");
  if (saved.length() >= 8 && saved.length() <= 63) {
    snprintf(pass, sizeof pass, "%s", saved.c_str());
    p.end();
    Serial.printf("AP: fallback WPA2 password: %s\n", pass);
    return pass;
  }
  static const char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < 32; i += 2) {
    const uint32_t r = esp_random();
    pass[i] = hex[(r >> 4) & 0x0F];
    pass[i + 1] = hex[r & 0x0F];
  }
  pass[32] = 0;
  p.putString("appass", pass);
  p.end();
  Serial.printf("AP: generated WPA2 password: %s\n", pass);
  return pass;
}

bool requireJsonContentType() {
  const String ct = server.header("Content-Type");
  if (!sve_security::is_json_media_type(ct.c_str())) {
    sendJsonRaw(415, "{\"ok\":false,\"error\":\"content_type\"}");
    return false;
  }
  return true;
}

void sendSettingsError(settings::Result r) {
  int code = 400;
  switch (r) {
    case settings::Result::Locked:
    case settings::Result::BadPassword: code = 401; break;
    case settings::Result::RateLimited: code = 429; break;
    case settings::Result::Offline: code = 503; break;
    case settings::Result::ReadFailed:
    case settings::Result::WriteFailed: code = 502; break;
    default: code = 400; break;
  }
  JsonDocument out;
  out["ok"] = false;
  out["error"] = settings::errorName(r);
  sendJsonDoc(code, out);
}

void handleRoot() {
  addSecurityHeaders(true);
  server.send_P(200, "text/html; charset=utf-8", kWebUi);
}

// The flash layout is a property of the installed partition table. This keeps
// the local OTA page aligned with the same package the web flasher serves.
const char* currentOtaTarget() {
  const esp_partition_t* p = esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
  return p ? ota_target::nameFromSlotSize(p->size) : "unknown";
}

void handleOtaPage() {
  addSecurityHeaders(true, kCspOtaHtml);
  server.send_P(200, "text/html; charset=utf-8", kOtaUi);
}

void handleInfo() {
  JsonDocument doc;
  doc["service"] = "sve-s3-api";
  doc["headless"] = true;
  doc["viewer"] = false;
  doc["ui"] = true;
  doc["ota_target"] = currentOtaTarget();
  sendJsonDoc(200, doc);
}


void handleState() {
  Telemetry t;
  const bool demo = demo_active() && demo_telemetry(&t);
  if (!demo) t = ble_snapshot();
  BleStatus s = ble_status();
  JsonDocument doc;
  doc["inverter_connected"] = s.inv_connected;
  doc["serial"] = t.serial;
  doc["model"] = t.model;
  doc["device"] = t.manufacturer();
  doc["inv_frames"] = s.inv_frames;
  doc["inv_age_s"] = (s.inv_frames && s.inv_last_ms) ? (int32_t)((millis() - s.inv_last_ms) / 1000) : -1;
  doc["inv_errors"] = s.inv_errors;
  doc["demo"] = demo;
  doc["fw"] = FW_VERSION;
  doc["build"] = FW_BUILD_STAMP;
  doc["inv_attempts"] = s.inv_attempts;
  doc["inv_addr"] = s.inv_name;
  doc["inv_manual"] = s.manual_selected;
  doc["inv_selected_addr"] = s.selected_addr;
  doc["inv_selected_type"] = s.selected_addr_type;
  doc["inv_ble_enabled"] = ble_inverter_enabled();
  doc["inv_burst"] = ble_inverter_burst();
  doc["inv_mtu"] = s.inv_mtu;
  doc["inv_rssi"] = s.inv_rssi;
  doc["inv_conn_interval"] = s.inv_conn_interval;
  doc["inv_poll_ms"] = s.inv_poll_ms;
  doc["inv_cmd_ok"] = s.inv_cmd_ok;
  doc["inv_cmd_fail"] = s.inv_cmd_fail;
  doc["inv_cmd_last"] = s.inv_cmd_last;
  {
    const HaPushStatus hs = ha_push_status();
    doc["ha_configured"] = hs.configured;
    doc["ha_sent"] = hs.sent;
    doc["ha_failed"] = hs.failed;
    doc["ha_last_code"] = hs.last_code;
    doc["ha_interval_ms"] = hs.interval_ms;
    doc["ha_last_ok_age_s"] = hs.last_ok_ms ? (int32_t)((millis() - hs.last_ok_ms) / 1000) : -1;
  }

  JsonObject i = doc["inverter"].to<JsonObject>();
  i["model"] = t.model;
  // Compatibility keys keep their old meaning: PV1.
  i["pv_voltage"] = t.pvVoltage;
  i["pv_current"] = t.pvCurrent;
  i["pv_power"] = t.pvPower;
  i["pv1_voltage"] = t.pvVoltage;
  i["pv1_current"] = t.pvCurrent;
  i["pv1_power"] = t.pvPower;
  i["pv2_voltage"] = t.pv2Voltage;
  i["pv2_current"] = t.pv2Current;
  i["pv2_power"] = t.pv2Power;
  i["pv_total_power"] = t.pvTotalPower;
  i["grid_voltage"] = t.gridVoltage;
  i["grid_freq"] = t.gridFreq;
  i["grid_power"] = t.gridPower;
  // Unknown until the 0x104A status word has been read.
  if (t.validMask & TF_GRID_CONNECTED) {
    i["grid_connected"] = t.gridConnected;
  } else {
    i["grid_connected"] = nullptr;
  }
  i["load_power"] = t.loadPower;
  i["backup_power"] = t.backupPower;
  i["smart_power"] = t.smartPower;
  i["gen_power"] = t.generatorPower;
  i["temperature"] = t.inverterTempC;
  i["temperature_valid"] = (t.validMask & TF_INVERTER_TEMP) != 0;
  i["work_mode"] = t.workMode;
  i["power_factor"] = t.powerFactor;
  i["reactive_power"] = t.reactivePower;
  i["peak_power_today"] = t.peakPowerToday;
  i["load_power_l1"] = t.loadPhasePower[0];
  i["load_power_l2"] = t.loadPhasePower[1];
  i["load_power_l3"] = t.loadPhasePower[2];
  i["grid_power_l1"] = t.gridPhasePower[0];
  i["grid_power_l2"] = t.gridPhasePower[1];
  i["grid_power_l3"] = t.gridPhasePower[2];
  i["inverter_power_l1"] = t.inverterPhasePower[0];
  i["inverter_power_l2"] = t.inverterPhasePower[1];
  i["inverter_power_l3"] = t.inverterPhasePower[2];
  i["grid_voltage_l2"] = t.gridVoltageL2;
  i["grid_voltage_l3"] = t.gridVoltageL3;
  i["grid_current_l1"] = t.gridPhaseCurrent[0];
  i["grid_current_l2"] = t.gridPhaseCurrent[1];
  i["grid_current_l3"] = t.gridPhaseCurrent[2];
  i["ac_voltage_l1"] = t.acOutputVoltage[0];
  i["ac_voltage_l2"] = t.acOutputVoltage[1];
  i["ac_voltage_l3"] = t.acOutputVoltage[2];
  i["ac_current_l1"] = t.acOutputCurrent[0];
  i["ac_current_l2"] = t.acOutputCurrent[1];
  i["ac_current_l3"] = t.acOutputCurrent[2];
  i["ac_power_l1"] = t.acOutputPower[0];
  i["ac_power_l2"] = t.acOutputPower[1];
  i["ac_power_l3"] = t.acOutputPower[2];
  i["ac_frequency"] = t.acOutputFrequency;
  i["gen_voltage_l1"] = t.genPhaseVoltage[0];
  i["gen_voltage_l2"] = t.genPhaseVoltage[1];
  i["gen_voltage_l3"] = t.genPhaseVoltage[2];
  i["gen_current_l1"] = t.genPhaseCurrent[0];
  i["gen_current_l2"] = t.genPhaseCurrent[1];
  i["gen_current_l3"] = t.genPhaseCurrent[2];
  i["gen_power_l1"] = t.genPhasePower[0];
  i["gen_power_l2"] = t.genPhasePower[1];
  i["gen_power_l3"] = t.genPhasePower[2];
  i["gen_frequency"] = t.genFrequency;
  i["gen_energy_today"] = t.genEnergyTodayKwh;
  i["gen_energy_total"] = t.genEnergyTotalKwh;
  i["backup_voltage_l1"] = t.backupPhaseVoltage[0];
  i["backup_voltage_l2"] = t.backupPhaseVoltage[1];
  i["backup_voltage_l3"] = t.backupPhaseVoltage[2];
  i["backup_current_l1"] = t.backupPhaseCurrent[0];
  i["backup_current_l2"] = t.backupPhaseCurrent[1];
  i["backup_current_l3"] = t.backupPhaseCurrent[2];
  i["backup_power_l1"] = t.backupPhasePower[0];
  i["backup_power_l2"] = t.backupPhasePower[1];
  i["backup_power_l3"] = t.backupPhasePower[2];
  i["backup_apparent_power"] = t.backupApparentPower;
  i["backup_frequency"] = t.backupFrequency;
  i["backup_energy_today"] = t.backupTodayKwh;
  i["backup_energy_total"] = t.backupTotalKwh;
  i["battery_count"] = t.batteryCount;
  i["batt_charge_total"] = t.battChargeTotalKwh;
  i["batt_discharge_total"] = t.battDischargeTotalKwh;
  i["bms_charge_limit_voltage"] = t.bmsChargeLimitVoltage;
  i["bms_charge_limit_current"] = t.bmsChargeLimitCurrent;
  i["bms_discharge_limit_voltage"] = t.bmsDischargeLimitVoltage;
  i["bms_discharge_limit_current"] = t.bmsDischargeLimitCurrent;
  i["bms_status"] = t.bmsStatus;
  i["bms_warning"] = t.bmsWarning;
  i["bms_protect"] = t.bmsProtect;
  i["self_consumption"] = t.selfConsumptionPercent;
  i["self_sufficiency"] = t.selfSufficiencyPercent;
  i["current_alarm"] = t.currentAlarm;
  i["new_current_alarm"] = t.newCurrentAlarm;
  i["battery_error_code"] = t.batteryErrorCode;
  i["bms_error_bits"] = t.bmsErrorBits;
  i["today_kwh"] = t.energyTodayKwh;
  i["total_kwh"] = t.energyTotalKwh;
  i["pv_energy_today"] = t.energyTodayKwh;
  i["pv_energy_total"] = t.energyTotalKwh;
  i["grid_energy_today"] = t.gridImportTodayKwh;
  i["grid_import_today"] = t.gridImportTodayKwh;
  i["grid_export_today"] = t.gridExportTodayKwh;
  i["grid_import_total"] = t.gridImportTotalKwh;
  i["grid_export_total"] = t.gridExportTotalKwh;
  i["load_energy_today"] = t.loadTodayKwh;
  i["load_energy_total"] = t.loadTotalKwh;
  i["batt_charge_today"] = t.battChargeTodayKwh;
  i["batt_discharge_today"] = t.battDischargeTodayKwh;
  i["batt_voltage"] = t.battVoltage;
  i["batt_current"] = t.battCurrent;
  i["batt_power"] = t.battPower;
  i["batt_soc"] = t.battSoc;
  if (t.validMask & TF_BATT_SOH) {
    i["batt_soh"] = t.battSoh;
  } else {
    i["batt_soh"] = nullptr;
  }
  i["valid_mask"] = t.validMask;

  JsonObject b = doc["battery"].to<JsonObject>();
  b["voltage"] = t.battVoltage;
  b["current"] = t.battCurrent;
  b["power"] = t.battPower;
  b["soc"] = t.battSoc;
  if (t.validMask & TF_BATT_SOH) {
    b["soh"] = t.battSoh;
  } else {
    b["soh"] = nullptr;
  }
  b["temp"] = t.battTempC;


  sendJsonDoc(200, doc);
}

// ---- firmware update over HTTP (port 80) -------------------------------
// espota's UDP callback is unreliable on this host (firewall + several VPN
// interfaces), so updates ride the same proven HTTP path as the dashboard:
//   curl -F firmware=@firmware.bin http://<board-ip>/update
// The board reboots on success. Read-only endpoints are unaffected.
void handleUpdateDone() {
  if (!requirePrivileged()) {
    g_ota_authorized = false;
    return;
  }
  const bool ok = g_ota_authorized && !Update.hasError();
  server.sendHeader("Connection", "close");
  sendText(200, ok ? "OK\nrebooting\n" : "FAILED\n");
  g_ota_authorized = false;
  if (ok) {
    Preferences p;
    p.begin("sve_boot", false);
    p.putUChar("fails", 0);
    p.end();
    delay(300);
    ESP.restart();
  }
}

void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    g_ota_authorized = privilegedOk();
    if (!g_ota_authorized) {
      Serial.println("OTA(HTTP): rejected (unauthorized)");
      return;
    }
    Serial.printf("OTA(HTTP): start %s (%u)\n", up.filename.c_str(), (unsigned)up.totalSize);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!g_ota_authorized) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_END) {
    if (!g_ota_authorized) return;
    if (!Update.end(true)) Update.printError(Serial);
    else Serial.printf("OTA(HTTP): done, %u bytes\n", (unsigned)up.totalSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    if (g_ota_authorized) Update.abort();
    g_ota_authorized = false;
    Serial.println("OTA(HTTP): aborted");
  }
}

void handleRecoveryInfo() {
  Preferences p;
  p.begin("sve_boot", true);
  const uint8_t fails = p.getUChar("fails", 0);
  p.end();
  JsonDocument doc;
  doc["recovery"] = g_recovery_mode;
  doc["fails"] = fails;
  doc["threshold"] = RECOVERY_FAIL_THRESHOLD;
  doc["healthy_ms"] = RECOVERY_HEALTHY_MS;
  doc["uptime_s"] = (uint32_t)(millis() / 1000UL);
  doc["reset_reason"] = (int)esp_reset_reason();
  doc["fw"] = FW_VERSION;
  doc["build"] = FW_BUILD_STAMP;
  sendJsonDoc(200, doc);
}

void handleRecoveryArm() {
  if (!requirePrivileged()) return;
  Preferences p;
  p.begin("sve_boot", false);
  p.putUChar("fails", (uint8_t)RECOVERY_FAIL_THRESHOLD);
  p.end();
  sendJsonRaw(200, "{\"recovery\":true,\"rebooting\":true}");
  delay(200);
  ESP.restart();
}

void handleRecoveryClear() {
  if (!requirePrivileged()) return;
  Preferences p;
  p.begin("sve_boot", false);
  p.putUChar("fails", 0);
  p.end();
  sendJsonRaw(200, "{\"recovery\":false,\"rebooting\":true}");
  delay(200);
  ESP.restart();
}

// On-demand GATT dump of one advertisement. This is the field-debug tool: it
// shows exactly which services/characteristics a device exposes and with which
// properties, without needing a phone or a laptop in radio range.
//   curl 'http://<board-ip>/api/probe?addr=AA:BB:CC:DD:EE:FF'
void handleProbe() {
  if (!requirePrivileged()) return;
  const String addr = server.arg("addr");
  if (!sve_security::valid_mac_address(addr.c_str())) {
    sendJsonRaw(400, "{\"error\":\"valid addr required\"}");
    return;
  }
  ble_probe_request(addr.c_str());
  for (int i = 0; i < 120 && ble_probe_state() != 3; ++i) delay(100);  // <= 12 s
  if (ble_probe_state() == 3) {
    sendJsonRaw(200, ble_probe_result());
    ble_probe_clear();
  } else {
    ble_probe_clear();
    sendJsonRaw(504, "{\"error\":\"probe timeout\"}");
  }
}

void sendBleStatus() {
  JsonDocument doc;
  doc["inverter_ble"] = ble_inverter_enabled();
  doc["inverter_burst"] = ble_inverter_burst();
  sendJsonDoc(200, doc);
}

void handleBleStatus() { sendBleStatus(); }

void handleBleSet() {
  const bool have_inv = server.hasArg("inv");
  const bool have_burst = server.hasArg("burst");
  if (!have_inv && !have_burst) { sendBleStatus(); return; }
  // The simple inverter BLE on/off control is intentionally open on the LAN so
  // the local web UI can pause or resume telemetry without a login. Burst mode
  // and every other maintenance action keep the admin/session check.
  if (have_burst && !privilegedOk()) {
    sendJsonRaw(401, "{\"ok\":false,\"error\":\"unauthorized\"}");
    return;
  }
  bool inv = false, burst = false;
  if (have_inv) {
    if (!sve_security::parse_switch(server.arg("inv").c_str(), &inv)) {
      sendJsonRaw(400, "{\"ok\":false,\"error\":\"inv must be 0 or 1\"}");
      return;
    }
  }
  if (have_burst) {
    if (!sve_security::parse_switch(server.arg("burst").c_str(), &burst)) {
      sendJsonRaw(400, "{\"ok\":false,\"error\":\"burst must be 0 or 1\"}");
      return;
    }
  }
  if (have_inv) {
    ble_set_inverter_enabled(inv);
    Preferences p;
    if (p.begin("sve", false)) {
      p.putUChar("invble", inv ? 1 : 0);
      p.remove("invlink");
      p.end();
    }
  }
  if (have_burst) ble_set_inverter_burst(burst);
  sendBleStatus();
}

void sendWeather() {
  const WeatherData& w = weather_data();
  JsonDocument doc;
  doc["valid"] = w.valid;
  doc["status"] = w.status;
  doc["temp"] = w.temp;
  doc["humidity"] = w.hum;
  doc["cloud"] = w.cloud;
  doc["wind"] = w.wind;
  doc["uv"] = w.uv;
  doc["code"] = w.code;
  doc["text"] = weather_text(w.code);
  doc["peak"] = w.peak;
  doc["hours"] = w.hours;
  doc["age_s"] = w.valid ? (int32_t)((millis() - w.last_ms) / 1000) : -1;
  sendJsonDoc(200, doc);
}

void handleWeather() { sendWeather(); }

void handleWeatherForce() {
  if (!requirePrivileged()) return;
  weather_tick(true);
  sendWeather();
}

// ---- password-protected installer settings --------------------------------
// The app's installer role reads the password from 0x303F (8 registers, ASCII)
// and keeps the role in memory. Here the check is enforced server-side and
// writes require a RAM-only session token; no password is stored in the page.
void handleSettingsUnlock() {
  if (!requireJsonContentType()) return;
  const String body = server.hasArg("plain") ? server.arg("plain") : String();
  if (!body.length() || body.length() > 512) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  JsonDocument in;
  const DeserializationError jerr = deserializeJson(in, body);
  if (jerr || !in["password"].is<const char*>()) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  const char* password = in["password"].as<const char*>();
  if (!password || strlen(password) > 64) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  char token[33] = {0};
  uint32_t retry = 0;
  const settings::Result r = settings::unlock(password, token, sizeof token, &retry);
  if (r == settings::Result::Ok) {
    JsonDocument out;
    out["ok"] = true;
    out["token"] = token;
    out["idle_timeout_s"] = SETTINGS_SESSION_IDLE_MS / 1000;
    sendJsonDoc(200, out);
    return;
  }
  if (r == settings::Result::RateLimited) {
    JsonDocument out;
    out["ok"] = false;
    out["error"] = "rate_limited";
    out["retry_after_s"] = retry;
    server.sendHeader("Retry-After", String(retry ? retry : 1u));
    sendJsonDoc(429, out);
    return;
  }
  sendSettingsError(r);
}

void handleSettingsRead() {
  const String token = server.header("X-SVE-Token");
  JsonDocument doc;
  const settings::Result r = settings::read(token.c_str(), doc);
  if (r != settings::Result::Ok) { sendSettingsError(r); return; }
  sendJsonDoc(200, doc);
}

void handleSettingsWrite() {
  const String token = server.header("X-SVE-Token");
  if (!settings::sessionActive(token.c_str())) {
    sendSettingsError(settings::Result::Locked);
    return;
  }
  if (!requireJsonContentType()) return;
  const String body = server.hasArg("plain") ? server.arg("plain") : String();
  if (!body.length() || body.length() > 512) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  JsonDocument in;
  const DeserializationError jerr = deserializeJson(in, body);
  if (jerr || !in["id"].is<const char*>() || !in["value"].is<double>()) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  const char* id = in["id"].as<const char*>();
  const double dv = in["value"].as<double>();
  if (!id || !*id || strlen(id) > 80 || !isfinite(dv)) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  double readback = 0.0;
  const settings::Result r = settings::write(token.c_str(), id, dv, &readback);
  if (r != settings::Result::Ok) { sendSettingsError(r); return; }
  JsonDocument out;
  out["ok"] = true;
  out["id"] = id;
  out["value"] = dv;
  out["readback"] = readback;
  sendJsonDoc(200, out);
}

void handleSettingsLock() {
  const String token = server.header("X-SVE-Token");
  settings::lock(token.c_str());
  sendJsonRaw(200, "{\"ok\":true}");
}

void handleSchedulerRead() {
  const String token = server.header("X-SVE-Token");
  JsonDocument doc;
  const settings::Result r = settings::readScheduler(token.c_str(), doc);
  if (r != settings::Result::Ok) { sendSettingsError(r); return; }
  sendJsonDoc(200, doc);
}

void handleSchedulerWrite() {
  const String token = server.header("X-SVE-Token");
  if (!settings::sessionActive(token.c_str())) {
    sendSettingsError(settings::Result::Locked);
    return;
  }
  if (!requireJsonContentType()) return;
  const String body = server.hasArg("plain") ? server.arg("plain") : String();
  if (!body.length() || body.length() > 1024) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  JsonDocument in;
  const DeserializationError jerr = deserializeJson(in, body);
  if (jerr) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  JsonDocument out;
  const settings::Result r = settings::writeScheduler(token.c_str(), in, out);
  if (r != settings::Result::Ok) { sendSettingsError(r); return; }
  sendJsonDoc(200, out);
}

void sendHaStatus() {
  const HaPushStatus s = ha_push_status();
  JsonDocument doc;
  doc["configured"] = s.configured;
  doc["running"] = s.running;
  doc["url"] = ha_push_url();
  doc["interval_ms"] = s.interval_ms;
  doc["slow_interval_ms"] = s.slow_interval_ms;
  doc["sent"] = s.sent;
  doc["failed"] = s.failed;
  doc["last_code"] = s.last_code;
  doc["last_ok_age_s"] = s.last_ok_ms ? (int32_t)((millis() - s.last_ok_ms) / 1000) : -1;
  sendJsonDoc(200, doc);
}

// GET /api/ha returns status (admin/session required). POST /api/ha?ms=1000
// changes the fast interval.
void handleHa() {
  if (!requirePrivileged()) return;
  sendHaStatus();
}

void handleHaSet() {
  if (!requirePrivileged()) return;
  uint32_t ms = 0;
  if (!server.hasArg("ms") ||
      !sve_security::parse_u32(server.arg("ms").c_str(), 250, 60000, &ms)) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"ms must be 250..60000\"}");
    return;
  }
  ha_push_set_interval(ms);
  sendHaStatus();
}

void handleReboot() {
  if (!requirePrivileged()) return;
  sendText(200, "rebooting\n");
  delay(200);
  ESP.restart();
}

void handleDemo() {
  sendJsonRaw(200, demo_active() ? "{\"demo\":true}" : "{\"demo\":false}");
}

void handleDemoSet() {
  if (!requirePrivileged()) return;
  bool on = false;
  if (!server.hasArg("on") ||
      !sve_security::parse_switch(server.arg("on").c_str(), &on)) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"on must be 0 or 1\"}");
    return;
  }
  demo_set(on);
  sendJsonRaw(200, on ? "{\"demo\":true}" : "{\"demo\":false}");
}

void handleScan() {
  if (!requirePrivileged()) return;
  BleDeviceInfo d[16];
  const int n = ble_scan_snapshot(d, 16);
  JsonDocument doc;
  JsonArray arr = doc["devices"].to<JsonArray>();
  for (int i = 0; i < n; ++i) {
    JsonObject o = arr.add<JsonObject>();
    o["addr"] = d[i].addr;
    o["name"] = d[i].name;
    o["rssi"] = d[i].rssi;
    o["type"] = d[i].addr_type;
    o["adv_inverter"] = d[i].adv_inverter;
  }
  doc["count"] = n;
  sendJsonDoc(200, doc);
}

// ---- manual inverter picker ------------------------------------------------
// These routes change only which inverter the bridge tries to link. They never
// write an inverter register. The picker scan is limited to SVE-looking
// advertisements (and the currently connected inverter) so it does not expose
// every nearby BLE device the way the privileged /api/scan diagnostic does.
void sendInverterSelection(bool pending = false) {
  const BleStatus s = ble_status();
  JsonDocument doc;
  doc["ok"] = true;
  doc["pending"] = pending;
  doc["ble_enabled"] = ble_inverter_enabled();
  doc["manual"] = s.manual_selected;
  doc["selected_addr"] = s.manual_selected ? s.selected_addr : "";
  doc["selected_type"] = s.manual_selected ? s.selected_addr_type : 0;
  doc["connected"] = s.inv_connected;
  doc["connected_addr"] = s.inv_connected ? s.inv_name : "";
  doc["connected_type"] = s.inv_connected ? s.inv_addr_type : 0;
  doc["scan_state"] = ble_picker_scan_state();
  sendJsonDoc(200, doc);
}

void handleInverterStatus() { sendInverterSelection(); }

// Add the filtered picker results to a JSON document. A connected inverter
// usually stops advertising, so include it explicitly; this lets the user pin
// the inverter that is already live.
void addPickerDevices(JsonDocument& doc) {
  BleDeviceInfo d[16];
  const int n = ble_scan_snapshot(d, 16);
  const BleStatus s = ble_status();
  JsonArray arr = doc["devices"].to<JsonArray>();
  bool current_seen = false;
  for (int i = 0; i < n; ++i) {
    if (!d[i].adv_inverter) continue;
    if (s.inv_connected && strcmp(d[i].addr, s.inv_name) == 0) current_seen = true;
    JsonObject o = arr.add<JsonObject>();
    o["addr"] = String(d[i].addr);
    o["name"] = String(d[i].name);
    o["rssi"] = d[i].rssi;
    o["type"] = d[i].addr_type;
    o["adv_inverter"] = true;
  }
  if (s.inv_connected && s.inv_name[0] && !current_seen) {
    JsonObject o = arr.add<JsonObject>();
    o["addr"] = String(s.inv_name);
    o["name"] = "Connected inverter";
    o["rssi"] = s.inv_rssi;
    o["type"] = s.inv_addr_type;
    o["adv_inverter"] = true;
  }
  doc["count"] = arr.size();
}

// POST queues a scan and returns immediately. The single-threaded web server
// must stay responsive for the local page and Home Assistant polling while the
// BLE task scans. The page polls GET /api/inverter/scan until it is done.
void handleInverterScan() {
  if (!requireJsonContentType()) return;
  ble_picker_scan_start();
  JsonDocument doc;
  doc["ok"] = true;
  doc["scanning"] = true;
  doc["scan_state"] = ble_picker_scan_state();
  sendJsonDoc(202, doc);
}

void handleInverterScanResult() {
  const int st = ble_picker_scan_state();
  JsonDocument doc;
  doc["ok"] = (st != 4);
  doc["scan_state"] = st;
  doc["scanning"] = (st == 1 || st == 2);
  if (st == 4) {
    doc["error"] = "scan_failed";
  } else if (st == 3) {
    addPickerDevices(doc);
  }
  sendJsonDoc(200, doc);
}

void handleInverterSelect() {
  if (!requireJsonContentType()) return;
  const String body = server.hasArg("plain") ? server.arg("plain") : String();
  if (!body.length() || body.length() > 256) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  JsonDocument in;
  if (deserializeJson(in, body)) {
    sendJsonRaw(400, "{\"ok\":false,\"error\":\"bad_request\"}");
    return;
  }
  JsonObject obj = in.as<JsonObject>();
  const bool auto_select = obj["auto"].is<bool>() && obj["auto"].as<bool>();
  char addr[18] = {0};
  if (!auto_select) {
    if (!obj["addr"].is<const char*>() || !obj["type"].is<int>()) {
      sendJsonRaw(400, "{\"ok\":false,\"error\":\"addr_type_required\"}");
      return;
    }
    const int type = obj["type"].as<int>();
    const char* a = obj["addr"].as<const char*>();
    if (type < 0 || type > 3 || !a || !sve_security::valid_mac_address(a)) {
      sendJsonRaw(400, "{\"ok\":false,\"error\":\"invalid_addr_or_type\"}");
      return;
    }
    snprintf(addr, sizeof addr, "%s", a);
    if (!ble_select_inverter(addr, (uint8_t)type)) {
      sendJsonRaw(503, "{\"ok\":false,\"error\":\"busy\"}");
      return;
    }
  } else if (!ble_select_auto()) {
    sendJsonRaw(503, "{\"ok\":false,\"error\":\"busy\"}");
    return;
  }
  // The BLE task normally applies this within milliseconds; wait briefly so the
  // response usually reports the already-applied state.
  for (int i = 0; i < 40; ++i) {
    const BleStatus s = ble_status();
    if (auto_select) {
      if (!s.manual_selected) break;
    } else if (s.manual_selected && strcmp(s.selected_addr, addr) == 0) {
      break;
    }
    delay(50);
  }
  const BleStatus s = ble_status();
  const bool applied = auto_select
      ? !s.manual_selected
      : (s.manual_selected && strcmp(s.selected_addr, addr) == 0);
  sendInverterSelection(!applied);
}

void handleRecoveryRoot() {
  sendJsonRaw(200,
              "{\"service\":\"sve-s3-recovery\",\"recovery\":true,\"headless\":true}");
}

}  // namespace

void web_start(bool recovery) {
  load_wifi_credentials();
  const bool has_wifi = g_wifi_ssid.length() > 0;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  delay(200);
  WiFi.setHostname(WIFI_HOSTNAME);
  WiFi.setAutoReconnect(true);

  if (has_wifi) {
    // Scan first: confirms the ESP32 can see the 2.4 GHz SSID at all, and lets us
    // pin the strongest BSSID (mesh/repeater setups confuse band steering).
    const int n = WiFi.scanNetworks(false, true);
    Serial.printf("WiFi: scan found %d networks\n", n);
    int found = 0, best_rssi = -1000, best_ch = 0;
    uint8_t best_bssid[6] = {0};
    for (int i = 0; i < n; ++i) {
      String scanned; uint8_t enc = 0; int32_t rssi = 0; uint8_t* bssid = nullptr; int32_t ch = 0;
      if (!WiFi.getNetworkInfo(i, scanned, enc, rssi, bssid, ch)) continue;
      if (scanned == g_wifi_ssid) {
        ++found;
        Serial.printf("WiFi:   match '%s' ch=%d rssi=%d enc=%d\n", scanned.c_str(), (int)ch, (int)rssi, (int)enc);
        if (rssi > best_rssi) { best_rssi = rssi; best_ch = ch; memcpy(best_bssid, bssid, 6); }
      }
    }
    WiFi.scanDelete();
    if (!found) Serial.printf("WiFi: SSID '%s' NOT visible in a 2.4 GHz scan\n", g_wifi_ssid.c_str());

    if (strlen(WIFI_STATIC_IP) > 0) {
      IPAddress ip, gw, mask, dns;
      ip.fromString(WIFI_STATIC_IP); gw.fromString(WIFI_GATEWAY);
      mask.fromString(WIFI_NETMASK); dns.fromString(WIFI_DNS);
      if (!WiFi.config(ip, gw, mask, dns)) Serial.println("WiFi: static config rejected");
      else Serial.printf("WiFi: static %s\n", WIFI_STATIC_IP);
    }

    WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);
    if (found) WiFi.begin(g_wifi_ssid.c_str(), g_wifi_pass.c_str(), best_ch, best_bssid);
    else WiFi.begin(g_wifi_ssid.c_str(), g_wifi_pass.c_str());

    for (int i = 0; i < 60 && WiFi.status() != WL_CONNECTED; ++i) {
      delay(500);
      if (i % 4 == 0) Serial.printf("WiFi: status=%d (1=no-ssid 4=connect-failed 6=disconnected)\n", (int)WiFi.status());
    }
    // Second attempt with DHCP: a static-IP clash or a router that refuses the
    // address must not leave the device unreachable.
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi: static attempt failed, retrying with DHCP");
      WiFi.disconnect(true);
      delay(200);
      WiFi.config(IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0));
      WiFi.begin(g_wifi_ssid.c_str(), g_wifi_pass.c_str());
      for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; ++i) {
        delay(500);
        if (i % 6 == 0) Serial.printf("WiFi: dhcp status=%d\n", (int)WiFi.status());
      }
    }
  } else {
    Serial.println("WiFi: no credentials configured; using AP fallback");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi: connected, http://%s/\n", WiFi.localIP().toString().c_str());
  } else {
    if (has_wifi) Serial.printf("WiFi: join failed (status=%d), starting AP + retrying\n", (int)WiFi.status());
    else Serial.println("WiFi: AP fallback with no station credentials");
    WiFi.mode(WIFI_AP_STA);          // keep STA alive so we can retry
    WiFi.softAP(WIFI_AP_SSID, apFallbackPassword());
    g_ap_fallback = true;
    Serial.printf("AP: http://%s/\n", WiFi.softAPIP().toString().c_str());
  }

  g_recovery_mode = recovery;
  server.enableCORS(false);
  const size_t admin_len = strlen(SECRET_WEB_ADMIN_PASS);
  if (admin_len == 0) {
    Serial.println("SECURITY: SECRET_WEB_ADMIN_PASS empty; maintenance needs an unlocked installer session");
    if (recovery) Serial.println("SECURITY: recovery OTA/reboot are locked until an admin password is configured");
  } else if (admin_len < 16) {
    Serial.println("SECURITY: SECRET_WEB_ADMIN_PASS is short; use a 32+ character random value");
  }
  // WebServer only exposes request headers that were registered before begin().
  // The settings API needs the bearer-style token, maintenance needs X-SVE-Admin,
  // and JSON POSTs need the CSRF content-type gate.
  static const char* kCollectedHeaders[] = {"Content-Type", "X-SVE-Token", "X-SVE-Admin"};
  server.collectHeaders(kCollectedHeaders, 3);
  server.onNotFound([]() { sendJsonRaw(404, "{\"ok\":false,\"error\":\"not_found\"}"); });
  if (recovery) {
    server.on("/", HTTP_GET, handleRecoveryRoot);
    server.on("/api/recovery", HTTP_GET, handleRecoveryInfo);
    server.on("/api/recovery/clear", HTTP_POST, handleRecoveryClear);
    server.on("/api/reboot", HTTP_POST, handleReboot);
    server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  } else {
    server.on("/", HTTP_GET, handleRoot);
    server.on("/ota", HTTP_GET, handleOtaPage);
    server.on("/api/info", HTTP_GET, handleInfo);
    server.on("/api/state", HTTP_GET, handleState);
    server.on("/api/scan", HTTP_GET, handleScan);
    server.on("/api/inverter", HTTP_GET, handleInverterStatus);
    server.on("/api/inverter/scan", HTTP_GET, handleInverterScanResult);
    server.on("/api/inverter/scan", HTTP_POST, handleInverterScan);
    server.on("/api/inverter/select", HTTP_POST, handleInverterSelect);
    server.on("/api/demo", HTTP_GET, handleDemo);
    server.on("/api/demo", HTTP_POST, handleDemoSet);
    server.on("/api/ble", HTTP_GET, handleBleStatus);
    server.on("/api/ble", HTTP_POST, handleBleSet);
    server.on("/api/reboot", HTTP_POST, handleReboot);
    server.on("/api/weather", HTTP_GET, handleWeather);
    server.on("/api/weather", HTTP_POST, handleWeatherForce);
    server.on("/api/ha", HTTP_GET, handleHa);
    server.on("/api/ha", HTTP_POST, handleHaSet);
    server.on("/api/probe", HTTP_POST, handleProbe);
    server.on("/api/settings/unlock", HTTP_POST, handleSettingsUnlock);
    server.on("/api/settings", HTTP_GET, handleSettingsRead);
    server.on("/api/settings/write", HTTP_POST, handleSettingsWrite);
    server.on("/api/settings/lock", HTTP_POST, handleSettingsLock);
    server.on("/api/scheduler", HTTP_GET, handleSchedulerRead);
    server.on("/api/scheduler/write", HTTP_POST, handleSchedulerWrite);
    server.on("/api/recovery", HTTP_GET, handleRecoveryInfo);
    server.on("/api/recovery/arm", HTTP_POST, handleRecoveryArm);
    server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  }
  server.begin();
}

void web_loop() {
  server.handleClient();
  // A single failed join at boot must NOT strand the device in AP mode forever:
  // the OTA reboot at the battery did exactly that. Keep retrying STA while the
  // AP stays available, and switch back as soon as the network is reachable.
  if (g_ap_fallback && g_wifi_ssid.length() > 0 && millis() >= g_next_sta_retry) {
    g_next_sta_retry = millis() + 60000;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi: retrying STA from AP fallback");
      WiFi.begin(g_wifi_ssid.c_str(), g_wifi_pass.c_str());
    } else {
      Serial.printf("WiFi: recovered, http://%s/\n", WiFi.localIP().toString().c_str());
      g_ap_fallback = false;
    }
  }
}
