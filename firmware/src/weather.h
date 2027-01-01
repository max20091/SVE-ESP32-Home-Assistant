#pragma once
#include <stdint.h>

// Forecast data is now fetched from Home Assistant (Open-Meteo integration +
// Scrape radiation sensors) using HA_URL / HA_TOKEN. The board no longer calls
// Open-Meteo directly. One poll every 15 min; the last good result is kept on
// failure.
struct WeatherData {
  bool   valid = false;
  float  temp = 0, hum = 0, cloud = 0, wind = 0, uv = 0;
  int    code = 0;
  float  day[24] = {0};      // full-day shortwave radiation, W/m2 (00..23)
  float  hourly[24] = {0};   // only the daylight hours (>0), compressed
  int    hours = 0;          // number of daylight hours
  int    firstHour = 0;      // clock hour of the first daylight entry
  float  nowWm2 = 0;         // radiation for the current hour
  float  peak = 0;
  float  sunHours = 0;   // daily sunshine duration, hours
  int8_t tmax[5] = {0}, tmin[5] = {0};
  int8_t dcode[5] = {0};
  uint32_t last_ms = 0;
  uint32_t version = 0;      // bumps on every successful refresh
  char   status[48] = "not fetched";
};

void weather_tick(bool force = false);
const WeatherData& weather_data();
// Short text for a WMO weather code.
const char* weather_text(int code);
