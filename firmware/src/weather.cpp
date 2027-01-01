#include "weather.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"

static WeatherData g_w;
static uint32_t g_next = 0;
static uint16_t g_calls = 0;
static int g_last_code = 0;
static char g_auth[256];
static bool g_auth_ready = false;

// HA is the forecast authority now. The board polls HA's Open-Meteo weather
// entity, its daily forecast service and the Open-Meteo Scrape sensors; it no
// longer calls Open-Meteo directly. Refresh every 15 min, retry in 5 min.
static const uint32_t kIntervalMs = 15UL * 60UL * 1000UL;
static const uint32_t kRetryMs    = 5UL * 60UL * 1000UL;
static const uint32_t kNoWifiMs   = 60UL * 1000UL;
static const uint16_t kCallCap    = 200;

const WeatherData& weather_data() { return g_w; }

const char* weather_text(int c) {
  if (c == 0) return "clear";
  if (c <= 2) return "part cloudy";
  if (c == 3) return "overcast";
  if (c <= 48) return "fog";
  if (c <= 57) return "drizzle";
  if (c <= 67) return "rain";
  if (c <= 77) return "snow";
  if (c <= 82) return "showers";
  if (c <= 86) return "snow showers";
  return "thunder";
}

static bool ensure_auth() {
  const size_t url_len = strlen(HA_URL);
  const size_t token_len = strlen(HA_TOKEN);
  if (url_len == 0 || token_len == 0 || url_len > 160 ||
      token_len > sizeof(g_auth) - 8) {
    g_last_code = -1;
    return false;
  }
  if (strncmp(HA_URL, "http://", 7) != 0 && strncmp(HA_URL, "https://", 8) != 0) {
    g_last_code = -1;
    return false;
  }
  if (!g_auth_ready) {
    const int n = snprintf(g_auth, sizeof g_auth, "Bearer %s", HA_TOKEN);
    if (n <= 0 || n >= (int)sizeof g_auth) {
      g_last_code = -1;
      return false;
    }
    g_auth_ready = true;
  }
  return true;
}

static bool get_json(const char* path, JsonDocument& doc) {
  if (!ensure_auth()) return false;
  char url[320];
  const int n = snprintf(url, sizeof url, "%s%s", HA_URL, path);
  if (n <= 0 || n >= (int)sizeof url) {
    g_last_code = -2;
    return false;
  }
  HTTPClient http;
  WiFiClient tcp;
  WiFiClientSecure tls;
  http.setTimeout(3000);
  if (strncmp(url, "https://", 8) == 0) {
    if (!strlen(SECRET_HA_CA_CERT)) {
      g_last_code = -10;
      return false;
    }
    tls.setCACert(SECRET_HA_CA_CERT);
    if (!http.begin(tls, url)) {
      g_last_code = -3;
      return false;
    }
  } else if (!http.begin(tcp, url)) {
    g_last_code = -3;
    return false;
  }
  http.addHeader("Authorization", g_auth);
  const int code = http.GET();
  g_last_code = code;
  if (code != 200) {
    http.end();
    return false;
  }
  const int size = http.getSize();
  if (size > 65536) {
    http.end();
    g_last_code = -7;
    return false;
  }
  const String body = http.getString();
  http.end();
  const DeserializationError err = deserializeJson(doc, body);
  if (err) {
    g_last_code = -4;
    return false;
  }
  return true;
}

static bool get_state_json(const char* entity, JsonDocument& doc) {
  char path[160];
  const int n = snprintf(path, sizeof path, "/api/states/%s", entity);
  if (n <= 0 || n >= (int)sizeof path) {
    g_last_code = -2;
    return false;
  }
  return get_json(path, doc);
}

static bool state_float(const char* entity, float& out) {
  JsonDocument doc;
  if (!get_state_json(entity, doc)) return false;
  const char* s = doc["state"] | "";
  if (!s || !*s || strcmp(s, "unknown") == 0 || strcmp(s, "unavailable") == 0) {
    g_last_code = -5;
    return false;
  }
  char* end = nullptr;
  const float v = strtof(s, &end);
  if (end == s) {
    g_last_code = -5;
    return false;
  }
  while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') ++end;
  if (*end || !isfinite(v)) {
    g_last_code = -5;
    return false;
  }
  out = v;
  return true;
}

static bool state_int(const char* entity, int& out) {
  float v = 0;
  if (!state_float(entity, v)) return false;
  if (v < -1000000.0f || v > 1000000.0f) {
    g_last_code = -5;
    return false;
  }
  out = (int)lroundf(v);
  return true;
}

static bool state_i8(float f, int8_t& out) {
  if (!isfinite(f) || f < -128.0f || f > 127.0f) return false;
  out = (int8_t)lroundf(f);
  return true;
}

static bool weather_attrs(float& temp, float& wind) {
  JsonDocument doc;
  if (!get_state_json(HA_WEATHER_ENTITY, doc)) return false;
  JsonObject a = doc["attributes"].as<JsonObject>();
  if (a.isNull() || a["temperature"].isNull() || a["wind_speed"].isNull()) {
    g_last_code = -6;
    return false;
  }
  temp = a["temperature"] | 0.0f;
  wind = a["wind_speed"] | 0.0f;
  if (!isfinite(temp) || !isfinite(wind)) {
    g_last_code = -6;
    return false;
  }
  return true;
}

static bool daily_forecast(WeatherData& w) {
  if (!ensure_auth()) return false;
  char url[320];
  const int un = snprintf(url, sizeof url, "%s/api/services/weather/get_forecasts?return_response", HA_URL);
  if (un <= 0 || un >= (int)sizeof url) {
    g_last_code = -2;
    return false;
  }
  HTTPClient http;
  WiFiClient tcp;
  WiFiClientSecure tls;
  http.setTimeout(3000);
  if (strncmp(url, "https://", 8) == 0) {
    if (!strlen(SECRET_HA_CA_CERT)) {
      g_last_code = -10;
      return false;
    }
    tls.setCACert(SECRET_HA_CA_CERT);
    if (!http.begin(tls, url)) {
      g_last_code = -3;
      return false;
    }
  } else if (!http.begin(tcp, url)) {
    g_last_code = -3;
    return false;
  }
  http.addHeader("Authorization", g_auth);
  http.addHeader("Content-Type", "application/json");
  char body[192];
  const int bn = snprintf(body, sizeof body,
                          "{\"type\":\"daily\",\"entity_id\":\"%s\"}", HA_WEATHER_ENTITY);
  if (bn <= 0 || bn >= (int)sizeof body) {
    g_last_code = -2;
    http.end();
    return false;
  }
  const int code = http.POST((uint8_t*)body, (size_t)bn);
  g_last_code = code;
  if (code != 200) {
    http.end();
    return false;
  }
  const int size = http.getSize();
  if (size > 32768) {
    http.end();
    g_last_code = -7;
    return false;
  }
  const String resp = http.getString();
  http.end();
  JsonDocument doc;
  const DeserializationError err = deserializeJson(doc, resp);
  if (err) {
    g_last_code = -4;
    return false;
  }
  JsonArray fc = doc["service_response"][HA_WEATHER_ENTITY]["forecast"].as<JsonArray>();
  if (fc.isNull()) {
    g_last_code = -9;
    return false;
  }
  int count = 0;
  for (JsonVariant v : fc) {
    if (count >= 5) break;
    if (!state_i8(v["temperature"] | 0.0f, w.tmax[count]) ||
        !state_i8(v["templow"] | 0.0f, w.tmin[count])) {
      g_last_code = -9;
      return false;
    }
    ++count;
  }
  if (count == 0) {
    g_last_code = -9;
    return false;
  }
  return true;
}

static bool hourly_radiation(WeatherData& w) {
  JsonDocument doc;
  if (!get_state_json(HA_SOLAR_HOURLY_ENTITY, doc)) return false;
  const char* s = doc["state"] | "";
  if (!s || !*s || strcmp(s, "unknown") == 0 || strcmp(s, "unavailable") == 0) {
    g_last_code = -5;
    return false;
  }
  int n = 0;
  const char* p = s;
  while (n < 24) {
    char* end = nullptr;
    const float v = strtof(p, &end);
    if (end == p) break;
    if (!isfinite(v)) break;
    w.day[n++] = (v > 0.0f) ? v : 0.0f;
    p = end;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p == ',') {
      ++p;
      continue;
    }
    break;
  }
  if (n != 24) {
    g_last_code = -8;
    return false;
  }
  for (int i = 0; i < 24; ++i) {
    if (w.day[i] <= 0.0f) continue;
    if (w.hours == 0) w.firstHour = i;
    w.hourly[w.hours++] = w.day[i];
    if (w.day[i] > w.peak) w.peak = w.day[i];
  }
  return true;
}

static void fail_fetch(uint32_t now, const char* what) {
  snprintf(g_w.status, sizeof g_w.status, "%s %d", what, g_last_code);
  g_next = now + kRetryMs;
}

void weather_tick(bool force) {
  const uint32_t now = millis();
  if (!force && now < g_next) return;
  if (g_calls >= kCallCap && !force) {
    snprintf(g_w.status, sizeof g_w.status, "call cap");
    g_next = now + kIntervalMs;
    return;
  }
  if (WiFi.status() != WL_CONNECTED) {
    snprintf(g_w.status, sizeof g_w.status, "no wifi");
    g_next = now + kNoWifiMs;
    return;
  }
  if (!ensure_auth()) {
    snprintf(g_w.status, sizeof g_w.status, "no ha token");
    g_next = now + kRetryMs;
    return;
  }
  ++g_calls;
  g_next = now + kIntervalMs;

  WeatherData nw;
  float temp = 0, wind = 0;
  if (!weather_attrs(temp, wind)) { fail_fetch(now, "ha weather"); return; }
  nw.temp = temp;
  nw.wind = wind;
  if (!daily_forecast(nw)) { fail_fetch(now, "ha daily"); return; }
  if (!state_float(HA_SOLAR_NOW_ENTITY, nw.nowWm2)) { fail_fetch(now, "ha solar now"); return; }
  if (!state_float(HA_CLOUD_ENTITY, nw.cloud)) { fail_fetch(now, "ha cloud"); return; }
  if (!state_float(HA_HUMIDITY_ENTITY, nw.hum)) { fail_fetch(now, "ha humidity"); return; }
  if (!state_float(HA_UV_ENTITY, nw.uv)) { fail_fetch(now, "ha uv"); return; }
  if (!state_float(HA_SUN_HOURS_ENTITY, nw.sunHours)) { fail_fetch(now, "ha sun"); return; }
  if (!state_int(HA_WEATHER_CODE_ENTITY, nw.code)) { fail_fetch(now, "ha code"); return; }
  if (!hourly_radiation(nw)) { fail_fetch(now, "ha solar hourly"); return; }

  nw.valid = true;
  nw.last_ms = millis();
  nw.version = g_w.version + 1;
  snprintf(nw.status, sizeof nw.status, "ok %u", (unsigned)g_calls);
  g_w = nw;
}
