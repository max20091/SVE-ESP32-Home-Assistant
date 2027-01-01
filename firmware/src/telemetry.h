#pragma once
#include <stdint.h>

// Unified telemetry model — the SVE inverter BLE source decodes into this
// struct.  SI-ish units: V, A, W (signed),
// degrees C, percent 0..100, kWh.  NAN means "this source does not publish it".
// validMask bits say which fields were written by the last decode.

enum : uint64_t {
  TF_PV_VOLTAGE   = 1u << 0,
  TF_PV_CURRENT   = 1u << 1,
  TF_PV_POWER     = 1u << 2,
  TF_GRID_VOLTAGE = 1u << 3,
  TF_GRID_FREQ    = 1u << 4,
  TF_GRID_POWER   = 1u << 5,
  TF_LOAD_POWER   = 1u << 6,
  TF_ENERGY_TODAY = 1u << 7,
  TF_ENERGY_TOTAL = 1u << 8,
  TF_BATT_VOLTAGE = 1u << 9,
  TF_BATT_CURRENT = 1u << 10,
  TF_BATT_POWER   = 1u << 11,
  TF_BATT_SOC     = 1u << 12,
  TF_BATT_TEMP    = 1u << 14,
  TF_DEVICE_INFO  = 1u << 19,
  // SVE fields (the unused bit positions keep older validMask values stable)
  TF_PV2_VOLTAGE  = 1u << 21,
  TF_PV2_CURRENT  = 1u << 22,
  TF_PV2_POWER    = 1u << 23,
  TF_PV_TOTAL_POWER = 1u << 24,
  TF_BACKUP_POWER = 1u << 25,
  TF_SMART_POWER  = 1u << 26,
  TF_GEN_POWER    = 1u << 27,
  TF_WORK_MODE    = 1u << 28,
  TF_GRID_ENERGY  = 1u << 29,
  TF_LOAD_ENERGY  = 1u << 30,
  TF_BATT_ENERGY  = 1u << 31,
  // Extended validity bits (validMask is 64-bit).
  TF_INVERTER_TEMP = 1ull << 32,
  TF_GRID_CONNECTED = 1ull << 33,
  TF_BATT_SOH     = 1ull << 34,
  // SolarTouch 6.17.9 local telemetry fields.
  TF_POWER_FACTOR = 1ull << 35,
  TF_REACTIVE_POWER = 1ull << 36,
  TF_PEAK_POWER   = 1ull << 37,
  TF_AC_PHASES    = 1ull << 38,   // per-phase load/grid/inverter powers, grid V/I
  TF_AC_OUTPUT    = 1ull << 39,   // 0x1001 AC output phases
  TF_GENERATOR_DETAIL = 1ull << 40,
  TF_BACKUP_DETAIL = 1ull << 41,
  TF_BMS          = 1ull << 42,
  TF_BATTERY_COUNT = 1ull << 43,
  TF_CURRENT_ALARM = 1ull << 44,
  TF_BMS_ERROR    = 1ull << 45,
  TF_SELF_USE     = 1ull << 46,
  TF_BATT_TOTAL_ENERGY = 1ull << 47,
};

#if defined(__cpp_aggregate_paren_init) || __cplusplus >= 202002L
#define SVE_NAN_FN constexpr
#else
#define SVE_NAN_FN
#endif

struct Telemetry {
  // PV (SVE: two MPPT inputs; PV1 keeps the historical field names)
  float pvVoltage = 0, pvCurrent = 0, pvPower = 0;
  float pv2Voltage = 0, pv2Current = 0, pv2Power = 0;
  float pvTotalPower = 0;

  float gridVoltage = 0, gridFreq = 0, gridPower = 0;
  float loadPower = 0, backupPower = 0, smartPower = 0, generatorPower = 0;
  float inverterTempC = 0;       // SVE BasicTemperature 0x101C, raw degrees C

  // AC summary and phase detail (SolarTouch 6.17.9).
  float powerFactor = 0;        // 0x103D /1000
  float reactivePower = 0;      // 0x1039 s32/10 var
  float peakPowerToday = 0;     // 0x103B u32/10 W
  float loadPhasePower[3] = {0, 0, 0};      // 0x130A/0C/0E s32/10 W
  float gridPhasePower[3] = {0, 0, 0};      // 0x1300/02/04 s32/10 W
  float inverterPhasePower[3] = {0, 0, 0};  // 0x1312/14/16 s32/10 W
  float gridVoltageL2 = 0, gridVoltageL3 = 0;  // 0x131B/1C /10 V
  float gridPhaseCurrent[3] = {0, 0, 0};   // 0x131D/1F/21 s32/100 A
  float acOutputVoltage[3] = {0, 0, 0};     // 0x1001..0x100F /10 V
  float acOutputCurrent[3] = {0, 0, 0};     // /100 A
  float acOutputPower[3] = {0, 0, 0};       // /10 W
  float acOutputFrequency = 0;              // /100 Hz
  float genPhaseVoltage[3] = {0, 0, 0};     // 0x136A/6F/74 /10 V
  float genPhaseCurrent[3] = {0, 0, 0};     // 0x136B/70/75 /100 A
  float genPhasePower[3] = {0, 0, 0};       // 0x136D/72/77 /10 W
  float genFrequency = 0;                   // 0x1379 /100 Hz
  float genEnergyTodayKwh = 0, genEnergyTotalKwh = 0;  // 0x137A/137C /100 kWh
  float backupPhaseVoltage[3] = {0, 0, 0};  // 0x1350/56/5B /10 V
  float backupPhaseCurrent[3] = {0, 0, 0};  // 0x1351/57/5C /100 A
  float backupPhasePower[3] = {0, 0, 0};    // 0x1353/59/5E /10 W
  float backupApparentPower = 0;            // 0x134E s32/10 VA
  float backupFrequency = 0;                // 0x1355 /100 Hz
  float backupTodayKwh = 0, backupTotalKwh = 0;  // 0x1360/1362 /100 kWh

  float energyTodayKwh = 0, energyTotalKwh = 0;     // PV energy
  float gridImportTodayKwh = 0, gridExportTodayKwh = 0;
  float gridImportTotalKwh = 0, gridExportTotalKwh = 0;
  float loadTodayKwh = 0, loadTotalKwh = 0, battChargeTodayKwh = 0, battDischargeTodayKwh = 0;

  // Battery values come from the SVE inverter's 0x2000 block, including the
  // battery SOH word at 0x2016.
  float battVoltage = 0, battCurrent = 0, battPower = 0;
  float battSoc = 0, battSoh = 0, battTempC = 0;
  float battChargeTotalKwh = 0, battDischargeTotalKwh = 0;  // 0x200D/2011 /100 kWh
  float bmsChargeLimitVoltage = 0, bmsChargeLimitCurrent = 0;
  float bmsDischargeLimitVoltage = 0, bmsDischargeLimitCurrent = 0;
  uint16_t bmsStatus = 0, bmsWarning = 0, bmsProtect = 0;
  uint16_t batteryCount = 0;
  uint16_t batteryErrorCode = 0, bmsErrorBits = 0;
  uint32_t currentAlarm = 0;
  uint16_t newCurrentAlarm = 0;
  float selfConsumptionPercent = 0, selfSufficiencyPercent = 0;  // 0x2160/2161

  bool gridConnected = false;   // 0x104A bit 13: 0 = WORKING, 1 = NONE
  bool pv2Present = true;       // SVE inverter has two PV inputs
  uint8_t workMode = 0xFF;      // SVE hybrid work mode code (0xFF = unknown)
  uint16_t deviceType = 0;      // legacy; SVE uses platform/model string
  uint16_t ratedWatts = 0;
  char model[24] = {0};
  char serial[24] = {0};
  char firmware[24] = {0};

  // provenance
  uint64_t validMask = 0;
  uint32_t uptimeMs = 0;
  uint32_t inverterAgeMs = 0;  // ms since last good inverter frame (0 = never)

  void set(uint64_t bit, float& dst, float v) { dst = v; validMask |= bit; }

  const char* manufacturer() const {
    return model[0] ? model : "Inverter";
  }
};

struct SourceStatus {
  const char* name;
  bool connected;
  uint32_t frames;
  uint32_t errors;
  uint32_t lastFrameMs;
};
