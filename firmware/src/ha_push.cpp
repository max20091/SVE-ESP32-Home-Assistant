// Push live telemetry into Home Assistant through the REST state API.
//
// The HA WebSocket API has no state-set command and the Scrape integration is
// limited to a 10-minute scan interval (with a 10 s coordinator debounce), so
// the board writes the values it already decoded straight into HA states. Each
// POST carries the full attribute set, because REST state writes replace
// attributes rather than merging them.
#include "ha_push.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

#include "config.h"
#include "ble_links.h"
#include "telemetry.h"

namespace {

enum class Field : uint8_t {
  PV_TOTAL_POWER, PV1_VOLTAGE, PV1_CURRENT, PV1_POWER,
  PV2_VOLTAGE, PV2_CURRENT, PV2_POWER,
  GRID_VOLTAGE, GRID_FREQ, GRID_POWER, LOAD_POWER,
  BATT_SOC, BATT_SOH, BATT_VOLTAGE, BATT_CURRENT, BATT_POWER, BATT_TEMP,
  INVERTER_TEMP,
  INV_CONNECTED,
  BACKUP_POWER, SMART_POWER, GEN_POWER, WORK_MODE,
  LOAD_ENERGY_TODAY, LOAD_ENERGY_TOTAL, BATT_CHARGE_TODAY, BATT_DISCHARGE_TODAY,
  PV_ENERGY_TODAY, PV_ENERGY_TOTAL,
  GRID_IMPORT_TODAY, GRID_EXPORT_TODAY, GRID_IMPORT_TOTAL, GRID_EXPORT_TOTAL,
};

struct Def {
  const char* entity;
  Field field;
  uint64_t mask;
  uint8_t decimals;
  uint8_t slow;          // 0 = fast group, 1 = slow group
  const char* unit;
  const char* device_class;
  const char* state_class;
  const char* name;
};

// Attribute strings mirror the existing HA Scrape entities so updating through
// the REST API does not strip unit/device/state metadata from the dashboard or
// the Energy dashboard.
const Def kDefs[] = {
  {"sensor.sve_pv_total_power",   Field::PV_TOTAL_POWER,   TF_PV_TOTAL_POWER,  0, 0, "W",   "power",     "measurement", "SVE PV Total Power"},
  {"sensor.sve_pv1_voltage",      Field::PV1_VOLTAGE,      TF_PV_VOLTAGE,      1, 0, "V",   "voltage",   "measurement", "SVE PV1 Voltage"},
  {"sensor.sve_pv1_current",      Field::PV1_CURRENT,      TF_PV_CURRENT,      2, 0, "A",   "current",   "measurement", "SVE PV1 Current"},
  {"sensor.sve_pv1_power",        Field::PV1_POWER,        TF_PV_POWER,        0, 0, "W",   "power",     "measurement", "SVE PV1 Power"},
  {"sensor.sve_pv2_voltage",      Field::PV2_VOLTAGE,      TF_PV2_VOLTAGE,     1, 0, "V",   "voltage",   "measurement", "SVE PV2 Voltage"},
  {"sensor.sve_pv2_current",      Field::PV2_CURRENT,      TF_PV2_CURRENT,     2, 0, "A",   "current",   "measurement", "SVE PV2 Current"},
  {"sensor.sve_pv2_power",        Field::PV2_POWER,        TF_PV2_POWER,       0, 0, "W",   "power",     "measurement", "SVE PV2 Power"},
  {"sensor.sve_grid_voltage",     Field::GRID_VOLTAGE,     TF_GRID_VOLTAGE,    1, 0, "V",   "voltage",   "measurement", "SVE Grid Voltage"},
  {"sensor.sve_grid_frequency",   Field::GRID_FREQ,        TF_GRID_FREQ,       2, 0, "Hz",  "frequency", "measurement", "SVE Grid Frequency"},
  {"sensor.sve_grid_power",       Field::GRID_POWER,       TF_GRID_POWER,      0, 0, "W",   "power",     "measurement", "SVE Grid Power"},
  {"sensor.sve_load_power",       Field::LOAD_POWER,       TF_LOAD_POWER,      0, 0, "W",   "power",     "measurement", "SVE Load Power"},
  {"sensor.sve_battery_soc",      Field::BATT_SOC,         TF_BATT_SOC,        0, 0, "%",   "battery",   "measurement", "SVE Battery SOC"},
  {"sensor.sve_battery_soh",      Field::BATT_SOH,         TF_BATT_SOH,        0, 1, "%",   "",          "measurement", "SVE Battery SOH"},
  {"sensor.sve_battery_voltage",  Field::BATT_VOLTAGE,     TF_BATT_VOLTAGE,    1, 0, "V",   "voltage",   "measurement", "SVE Battery Voltage"},
  {"sensor.sve_battery_current",  Field::BATT_CURRENT,     TF_BATT_CURRENT,    2, 0, "A",   "current",   "measurement", "SVE Battery Current"},
  {"sensor.sve_battery_power",    Field::BATT_POWER,       TF_BATT_POWER,      1, 0, "W",   "power",     "measurement", "SVE Battery Power"},
  {"sensor.sve_battery_temperature", Field::BATT_TEMP,     TF_BATT_TEMP,       1, 0, "\xC2\xB0" "C", "temperature", "measurement", "SVE Battery Temperature"},
  {"sensor.sve_inverter_temperature", Field::INVERTER_TEMP, TF_INVERTER_TEMP,  0, 0, "\xC2\xB0" "C", "temperature", "measurement", "SVE Inverter Temperature"},
  {"sensor.sve_inverter_connected", Field::INV_CONNECTED,  0,                  0, 0, "",    "",          "",            "SVE Inverter Connected"},

  {"sensor.sve_backup_power",     Field::BACKUP_POWER,     TF_BACKUP_POWER,    0, 1, "W",   "power",     "measurement", "SVE Backup Power"},
  {"sensor.sve_smart_load_power", Field::SMART_POWER,      TF_SMART_POWER,     0, 1, "W",   "power",     "measurement", "SVE Smart Load Power"},
  {"sensor.sve_generator_power",  Field::GEN_POWER,        TF_GEN_POWER,       0, 1, "W",   "power",     "measurement", "SVE Generator Power"},
  {"sensor.sve_work_mode",        Field::WORK_MODE,        TF_WORK_MODE,       0, 1, "",    "",          "",            "SVE Work Mode"},
  {"sensor.sve_load_energy_today", Field::LOAD_ENERGY_TODAY, TF_LOAD_ENERGY,    3, 1, "kWh", "energy",    "total_increasing", "SVE Load Energy Today"},
  {"sensor.sve_load_energy_total", Field::LOAD_ENERGY_TOTAL, TF_LOAD_ENERGY,    3, 1, "kWh", "energy",    "total_increasing", "SVE Load Energy Total"},
  {"sensor.sve_battery_charge_today", Field::BATT_CHARGE_TODAY, TF_BATT_ENERGY, 3, 1, "kWh", "energy",    "total_increasing", "SVE Battery Charge Today"},
  {"sensor.sve_battery_discharge_today", Field::BATT_DISCHARGE_TODAY, TF_BATT_ENERGY, 3, 1, "kWh", "energy", "total_increasing", "SVE Battery Discharge Today"},

  // New SVE energy sensors (not present in the original Scrape setup).
  {"sensor.sve_pv_energy_today",   Field::PV_ENERGY_TODAY,   TF_ENERGY_TODAY,   3, 1, "kWh", "energy", "total_increasing", "SVE PV Energy Today"},
  {"sensor.sve_pv_energy_total",   Field::PV_ENERGY_TOTAL,   TF_ENERGY_TOTAL,   3, 1, "kWh", "energy", "total_increasing", "SVE PV Energy Total"},
  {"sensor.sve_grid_import_today", Field::GRID_IMPORT_TODAY, TF_GRID_ENERGY,    3, 1, "kWh", "energy", "total_increasing", "SVE Grid Import Today"},
  {"sensor.sve_grid_export_today", Field::GRID_EXPORT_TODAY, TF_GRID_ENERGY,    3, 1, "kWh", "energy", "total_increasing", "SVE Grid Export Today"},
  {"sensor.sve_grid_import_total", Field::GRID_IMPORT_TOTAL, TF_GRID_ENERGY,    3, 1, "kWh", "energy", "total_increasing", "SVE Grid Import Total"},
  {"sensor.sve_grid_export_total", Field::GRID_EXPORT_TOTAL, TF_GRID_ENERGY,    3, 1, "kWh", "energy", "total_increasing", "SVE Grid Export Total"},
};
constexpr size_t kDefCount = sizeof(kDefs) / sizeof(kDefs[0]);

volatile uint32_t g_sent = 0, g_failed = 0, g_last_code = 0, g_last_ok = 0;
volatile uint32_t g_interval = HA_PUSH_INTERVAL_MS;
volatile uint32_t g_slow_interval = HA_SLOW_INTERVAL_MS;
bool g_started = false;
char g_last_value[kDefCount][24];
char g_auth[256];

float numeric_value(Field f, const Telemetry& t, const BleStatus& s) {
  switch (f) {
    case Field::PV_TOTAL_POWER:   return t.pvTotalPower;
    case Field::PV1_VOLTAGE:      return t.pvVoltage;
    case Field::PV1_CURRENT:      return t.pvCurrent;
    case Field::PV1_POWER:        return t.pvPower;
    case Field::PV2_VOLTAGE:      return t.pv2Voltage;
    case Field::PV2_CURRENT:      return t.pv2Current;
    case Field::PV2_POWER:        return t.pv2Power;
    case Field::GRID_VOLTAGE:     return t.gridVoltage;
    case Field::GRID_FREQ:        return t.gridFreq;
    case Field::GRID_POWER:       return t.gridPower;
    case Field::LOAD_POWER:       return t.loadPower;
    case Field::BATT_SOC:         return t.battSoc;
    case Field::BATT_SOH:         return t.battSoh;
    case Field::BATT_VOLTAGE:     return t.battVoltage;
    case Field::BATT_CURRENT:     return t.battCurrent;
    case Field::BATT_POWER:       return t.battPower;
    case Field::BATT_TEMP:        return t.battTempC;
    case Field::INVERTER_TEMP:     return t.inverterTempC;
    case Field::INV_CONNECTED:    return s.inv_connected ? 1.0f : 0.0f;
    case Field::BACKUP_POWER:     return t.backupPower;
    case Field::SMART_POWER:      return t.smartPower;
    case Field::GEN_POWER:        return t.generatorPower;
    case Field::WORK_MODE:        return t.workMode;
    case Field::LOAD_ENERGY_TODAY: return t.loadTodayKwh;
    case Field::LOAD_ENERGY_TOTAL: return t.loadTotalKwh;
    case Field::BATT_CHARGE_TODAY: return t.battChargeTodayKwh;
    case Field::BATT_DISCHARGE_TODAY: return t.battDischargeTodayKwh;
    case Field::PV_ENERGY_TODAY:  return t.energyTodayKwh;
    case Field::PV_ENERGY_TOTAL:  return t.energyTotalKwh;
    case Field::GRID_IMPORT_TODAY: return t.gridImportTodayKwh;
    case Field::GRID_EXPORT_TODAY: return t.gridExportTodayKwh;
    case Field::GRID_IMPORT_TOTAL: return t.gridImportTotalKwh;
    case Field::GRID_EXPORT_TOTAL: return t.gridExportTotalKwh;
  }
  return 0.0f;
}

int push_one(const Def& d, const char* state) {
  char url[192];
  const int un = snprintf(url, sizeof url, "%s/api/states/%s", HA_URL, d.entity);
  if (un <= 0 || un >= (int)sizeof url) return -2;

  JsonDocument doc;
  doc["state"] = state;
  JsonObject a = doc["attributes"].to<JsonObject>();
  if (d.unit[0])         a["unit_of_measurement"] = d.unit;
  if (d.device_class[0]) a["device_class"] = d.device_class;
  if (d.state_class[0])  a["state_class"] = d.state_class;
  a["friendly_name"] = d.name;
  char body[512];
  const size_t n = serializeJson(doc, body, sizeof body);
  if (n == 0 || n >= sizeof body) return -2;

  HTTPClient http;
  WiFiClient tcp;
  WiFiClientSecure tls;
  http.setTimeout(1500);
  if (strncmp(url, "https://", 8) == 0) {
    if (!strlen(SECRET_HA_CA_CERT)) return -4;
    tls.setCACert(SECRET_HA_CA_CERT);
    if (!http.begin(tls, url)) return -3;
  } else if (!http.begin(tcp, url)) {
    return -3;
  }
  http.addHeader("Authorization", g_auth);
  http.addHeader("Content-Type", "application/json");
  const int code = http.POST((uint8_t*)body, n);
  http.end();
  return code;
}

void task(void*) {
  uint32_t next_fast = 0, next_slow = 0, next_full = 0;
  for (;;) {
    if (!g_started || WiFi.status() != WL_CONNECTED || g_auth[0] == 0) {
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    const uint32_t now = millis();
    // A periodic full resend makes REST-only entities reappear after an HA
    // restart: HA's own state machine does not restore states written through
    // the REST API, and the per-value cache would otherwise skip them forever
    // if their value has not changed.
    const bool full = (int32_t)(now - next_full) >= 0;
    if (full) next_full = now + HA_FULL_RESEND_MS;
    const bool do_slow = full || (int32_t)(now - next_slow) >= 0;
    const bool do_fast = full || (int32_t)(now - next_fast) >= 0;
    if (do_fast) next_fast = now + g_interval;
    if (do_slow) next_slow = now + g_slow_interval;
    if (do_fast || do_slow) {
      const Telemetry t = ble_snapshot();
      const BleStatus s = ble_status();
      bool stop = false;
      for (size_t i = 0; i < kDefCount && !stop; ++i) {
        const Def& d = kDefs[i];
        if (d.slow ? !do_slow : !do_fast) continue;
        if (d.mask && !(t.validMask & d.mask)) continue;
        char state[24];
        const float v = numeric_value(d.field, t, s);
        if (!isfinite(v)) continue;
        if (d.decimals == 0)      snprintf(state, sizeof state, "%.0f", v);
        else if (d.decimals == 1) snprintf(state, sizeof state, "%.1f", v);
        else if (d.decimals == 2) snprintf(state, sizeof state, "%.2f", v);
        else                      snprintf(state, sizeof state, "%.3f", v);
        if (!full && strcmp(g_last_value[i], state) == 0) continue;
        const int code = push_one(d, state);
        if (code == 200 || code == 201) {
          g_sent++;
          g_last_code = (uint32_t)code;
          g_last_ok = millis();
          snprintf(g_last_value[i], sizeof g_last_value[i], "%s", state);
        } else {
          g_failed++;
          g_last_code = (uint32_t)code;
          if (code < 0 || code == 401 || code == 403) stop = true;
        }
        vTaskDelay(pdMS_TO_TICKS(2));   // feed the idle task between writes
      }
      if (stop) {
        next_fast = millis() + 5000;
        if (do_slow) next_slow = millis() + 30000;
        if (full) next_full = millis() + 10000;
      }
    }
    const uint32_t now2 = millis();
    const uint32_t wf = (int32_t)(next_fast - now2) > 0 ? next_fast - now2 : 0;
    const uint32_t ws = (int32_t)(next_slow - now2) > 0 ? next_slow - now2 : 0;
    uint32_t wait = wf < ws ? wf : ws;
    if (wait == 0) wait = 10;
    if (wait > 1000) wait = 1000;
    vTaskDelay(pdMS_TO_TICKS(wait));
  }
}

}  // namespace

void ha_push_start() {
  if (g_started) return;
  const size_t url_len = strlen(HA_URL);
  const size_t token_len = strlen(HA_TOKEN);
  if (token_len == 0 || url_len == 0) {
    Serial.println("HA: token/url not configured; push disabled");
    return;
  }
  if (url_len > 140 || token_len > sizeof(g_auth) - 8) {
    Serial.println("HA: URL or token too long; push disabled");
    return;
  }
  if (strncmp(HA_URL, "http://", 7) != 0 && strncmp(HA_URL, "https://", 8) != 0) {
    Serial.println("HA: URL must start with http:// or https://; push disabled");
    return;
  }
  const int an = snprintf(g_auth, sizeof g_auth, "Bearer %s", HA_TOKEN);
  if (an <= 0 || an >= (int)sizeof g_auth) {
    Serial.println("HA: auth header too long; push disabled");
    return;
  }
  memset(g_last_value, 0, sizeof g_last_value);
  g_started = true;
  xTaskCreatePinnedToCore(task, "ha_push", 8192, nullptr, 1, nullptr, 1);
  Serial.printf("HA: pushing to %s every %u ms (slow %u ms)\n",
                HA_URL, (unsigned)g_interval, (unsigned)g_slow_interval);
}

HaPushStatus ha_push_status() {
  HaPushStatus st;
  st.configured = strlen(HA_TOKEN) > 0 && strlen(HA_URL) > 0;
  st.running = g_started;
  st.sent = g_sent;
  st.failed = g_failed;
  st.last_code = (int32_t)g_last_code;
  st.last_ok_ms = g_last_ok;
  st.interval_ms = g_interval;
  st.slow_interval_ms = g_slow_interval;
  return st;
}

void ha_push_set_interval(uint32_t ms) {
  if (ms < 250) ms = 250;
  if (ms > 60000) ms = 60000;
  g_interval = ms;
}

const char* ha_push_url() { return HA_URL; }
