// SVE/Senergytec inverter decoder tests.
//
// No real captures exist yet: fixtures.h builds synthetic Modbus 0x03 responses
// from the documented register values (src/sve_regs.h).  These tests check the
// documented PV1/PV2/total mapping, the grid/load/backup/smart/gen and battery
// mappings traced from the app, identity fields, and that valid bits are only
// set for fields the decoder actually proved.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../lib/protocol/inverter.h"
#include "../lib/protocol/modbus.h"
#include "../src/sve_regs.h"
#include "fixtures.h"

static int failures = 0;
#define CHECK(cond, msg)                                   \
  do {                                                     \
    if (!(cond)) {                                         \
      printf("FAIL: %s\n", msg);                           \
      ++failures;                                          \
    } else {                                               \
      printf("ok: %s\n", msg);                            \
    }                                                      \
  } while (0)

static bool nearf(float a, float b, float eps = 0.011f) { return fabsf(a - b) <= eps; }

static bool decode_regmap(const svefix::RegMap& m, uint16_t start, Telemetry& tel,
                          inverter::Identity* id = nullptr) {
  uint8_t frame[512];
  size_t len = m.build(frame, sizeof frame);
  if (!len) return false;
  modbus::Response r{};
  if (modbus::parse_response(frame, len, 0x03, &r) != modbus::ParseError::Ok) return false;
  return inverter::decode_block(start, r.data, r.data_len, tel, id);
}

int main() {
  // ---- 0x1010 MPPT block: PV1, PV2 and total solar power -----------------
  {
    svefix::RegMap m = svefix::make_mppt_block();
    uint8_t frame[512];
    size_t len = m.build(frame, sizeof frame);
    CHECK(len == 213, "synthetic 0x1010 x 104 response is 213 bytes");
    modbus::Response r{};
    CHECK(modbus::parse_response(frame, len, 0x03, &r) == modbus::ParseError::Ok,
          "MPPT response frame has a valid CRC and parses");
    CHECK(r.data_len == 208 && r.data_len / 2 == 104,
          "MPPT payload is 208 bytes = 104 registers");

    Telemetry tel{};
    inverter::Identity id{};
    CHECK(inverter::decode_block(0x1010, r.data, r.data_len, tel, &id),
          "decode_block(0x1010) accepts the MPPT block");

    // PV1: 0x1010 u16/10 V, 0x1011 s16/100 A, 0x1012 u32/10 W
    CHECK(nearf(tel.pvVoltage, 352.4f), "PV1 voltage 352.4 V");
    CHECK(nearf(tel.pvCurrent, 8.45f), "PV1 current 8.45 A");
    CHECK(nearf(tel.pvPower, 2980.0f, 0.02f), "PV1 power 2980.0 W");
    // PV2: 0x1014 u16/10 V, 0x1015 s16/100 A, 0x1016 u32/10 W
    CHECK(nearf(tel.pv2Voltage, 289.1f), "PV2 voltage 289.1 V");
    CHECK(nearf(tel.pv2Current, 5.12f), "PV2 current 5.12 A");
    CHECK(nearf(tel.pv2Power, 1479.0f, 0.02f), "PV2 power 1479.0 W");
    // 0x1048 u32/10 W
    CHECK(nearf(tel.pvTotalPower, 4459.0f, 0.02f), "total solar power 4459.0 W");
    CHECK(nearf(tel.energyTotalKwh, 12345.0f, 0.02f), "PV lifetime energy 12345 kWh");
    CHECK(nearf(tel.energyTodayKwh, 4.567f, 0.001f), "PV today energy 4567 Wh = 4.567 kWh");
    CHECK(nearf(tel.inverterTempC, 51.0f, 0.01f), "inverter temperature 51 C");
    CHECK(tel.workMode == 0xFF && (tel.validMask & TF_WORK_MODE) == 0,
          "work mode is not derived from 0x104A");
    CHECK(nearf(tel.powerFactor, 0.999f, 0.001f), "power factor 0.999");
    CHECK(nearf(tel.reactivePower, -12.0f), "reactive power -12.0 var");
    CHECK(nearf(tel.peakPowerToday, 1234.5f, 0.02f), "peak power today 1234.5 W");
    CHECK(tel.currentAlarm == 1 && tel.newCurrentAlarm == 2,
          "current alarm and new current alarm bitfields decode");
    CHECK(tel.gridConnected, "grid connected from 0x104A bit 13 clear");
    CHECK((tel.validMask & (TF_PV_VOLTAGE | TF_PV_CURRENT | TF_PV_POWER | TF_PV2_VOLTAGE |
                            TF_PV2_CURRENT | TF_PV2_POWER | TF_PV_TOTAL_POWER |
                            TF_ENERGY_TOTAL | TF_ENERGY_TODAY | TF_INVERTER_TEMP |
                            TF_GRID_CONNECTED | TF_POWER_FACTOR | TF_REACTIVE_POWER |
                            TF_PEAK_POWER | TF_CURRENT_ALARM)) ==
              (TF_PV_VOLTAGE | TF_PV_CURRENT | TF_PV_POWER | TF_PV2_VOLTAGE | TF_PV2_CURRENT |
               TF_PV2_POWER | TF_PV_TOTAL_POWER | TF_ENERGY_TOTAL | TF_ENERGY_TODAY |
               TF_INVERTER_TEMP | TF_GRID_CONNECTED | TF_POWER_FACTOR | TF_REACTIVE_POWER |
               TF_PEAK_POWER | TF_CURRENT_ALARM),
          "all PV/work-mode/energy/temperature/grid valid bits set");
    CHECK((tel.validMask & TF_GRID_POWER) == 0 && tel.gridPower == 0.0f,
          "unproven grid power stays unset after MPPT decode");
    CHECK((tel.validMask & TF_BATT_SOC) == 0, "unproven battery SOC stays unset after MPPT decode");

    Telemetry direct{};
    CHECK(inverter::decode_mppt(r.data, r.data_len, direct), "decode_mppt direct call succeeds");
    CHECK(nearf(direct.pvVoltage, 352.4f) && nearf(direct.pv2Power, 1479.0f),
          "decode_mppt direct call decodes PV1 and PV2");

    // The app treats -30 in BasicTemperature as "not available"; it must not
    // produce a valid reading.
    svefix::RegMap no_temp = svefix::make_mppt_block();
    no_temp.setS16(0x101C, -30);
    uint8_t ntf[512];
    size_t ntlen = no_temp.build(ntf, sizeof ntf);
    modbus::Response nr{};
    CHECK(ntlen == 213 && modbus::parse_response(ntf, ntlen, 0x03, &nr) == modbus::ParseError::Ok,
          "sentinel-temperature response parses");
    Telemetry t30{};
    CHECK(inverter::decode_block(0x1010, nr.data, nr.data_len, t30), "sentinel block decodes");
    CHECK((t30.validMask & TF_INVERTER_TEMP) == 0,
          "BasicTemperature -30 is unavailable, not a reading");

    // Live 0x104A status word: 99 = 0x0063 -> inverter GRID_ON, grid WORKING.
    svefix::RegMap live_status = svefix::make_mppt_block();
    live_status.set(0x104A, 0x0063);
    uint8_t lsf[512];
    size_t lslen = live_status.build(lsf, sizeof lsf);
    modbus::Response lr{};
    CHECK(lslen == 213 && modbus::parse_response(lsf, lslen, 0x03, &lr) == modbus::ParseError::Ok,
          "live-status response parses");
    Telemetry live{};
    CHECK(inverter::decode_block(0x1010, lr.data, lr.data_len, live), "live-status block decodes");
    CHECK((live.validMask & TF_GRID_CONNECTED) != 0 && live.gridConnected,
          "0x0063 status reports grid connected");

    // Bit 13 set means GRID = NONE; it must not be inferred from voltage.
    svefix::RegMap no_grid = svefix::make_mppt_block();
    no_grid.set(0x104A, 0x2003);
    uint8_t ngf[512];
    size_t nglen = no_grid.build(ngf, sizeof ngf);
    modbus::Response ngr{};
    CHECK(nglen == 213 && modbus::parse_response(ngf, nglen, 0x03, &ngr) == modbus::ParseError::Ok,
          "no-grid-status response parses");
    Telemetry ng{};
    CHECK(inverter::decode_block(0x1010, ngr.data, ngr.data_len, ng), "no-grid-status block decodes");
    CHECK((ng.validMask & TF_GRID_CONNECTED) != 0 && !ng.gridConnected,
          "0x104A bit 13 set reports grid disconnected");

    // A short block without 0x104A cannot claim a grid state.
    svefix::RegMap short_mppt;
    short_mppt.init(0x1010, 4);
    short_mppt.set(0x1010, 3524);
    short_mppt.setS16(0x1011, 845);
    short_mppt.set32(0x1012, 29800);
    Telemetry unknown;
    CHECK(decode_regmap(short_mppt, 0x1010, unknown), "short MPPT block decodes");
    CHECK((unknown.validMask & TF_GRID_CONNECTED) == 0,
          "grid state remains unknown without the 0x104A status word");

    // A frame with a corrupted payload byte must be rejected by the Modbus layer.
    uint8_t bad[512];
    memcpy(bad, frame, len);
    bad[20] ^= 0xFF;
    CHECK(modbus::parse_response(bad, len, 0x03, &r) == modbus::ParseError::BadCrc,
          "corrupted MPPT response rejected as BadCrc");
  }

  // ---- 0x1A00 base info: model, serial, firmware, modbus version ----------
  {
    svefix::RegMap m = svefix::make_base_block();
    Telemetry tel{};
    inverter::Identity id{};
    CHECK(decode_regmap(m, 0x1A00, tel, &id), "base-info block decodes");
    CHECK(strcmp(tel.model, "SVE-HYB-5K") == 0, "tel.model = SVE-HYB-5K");
    CHECK(strcmp(tel.serial, "SVE240001234567") == 0, "tel.serial = SVE240001234567");
    CHECK(strcmp(tel.firmware, "V1.23") == 0, "tel.firmware = V1.23 (DSP string 0x1A1C)");
    CHECK(strcmp(id.model, "SVE-HYB-5K") == 0 && strcmp(id.serial, "SVE240001234567") == 0 &&
              strcmp(id.firmware, "V1.23") == 0,
          "Identity mirrors model/serial/firmware");
    CHECK(id.modbus_ver == 2, "modbus version 0x1A18 = 2");
    CHECK((tel.validMask & TF_DEVICE_INFO) != 0, "TF_DEVICE_INFO set");
  }

  // ---- 0x1B10 MODEL_NAME_2 completes a full 16-byte model name ------------
  {
    svefix::RegMap base = svefix::make_base_block();
    base.setAscii(0x1A00, "HB-SVE 1P/6K Plu", 16);
    Telemetry tel{};
    inverter::Identity id{};
    CHECK(decode_regmap(base, 0x1A00, tel, &id), "full 16-byte model field decodes");
    CHECK(strcmp(tel.model, "HB-SVE 1P/6K Plu") == 0 &&
              strcmp(id.model, "HB-SVE 1P/6K Plu") == 0,
          "16-byte model field is preserved as reported");
    svefix::RegMap name2;
    name2.init(inverter::kAddrModelName2, inverter::kAddrModelName2Words);
    name2.setAscii(inverter::kRegModelName2, "s", 16);
    CHECK(decode_regmap(name2, inverter::kAddrModelName2, tel, &id),
          "MODEL_NAME_2 block decodes");
    CHECK(strcmp(tel.model, "HB-SVE 1P/6K Plus") == 0,
          "MODEL_NAME_2 completes the model name");
    CHECK(strcmp(id.model, "HB-SVE 1P/6K Plus") == 0,
          "Identity model receives the continuation");
    CHECK(decode_regmap(name2, inverter::kAddrModelName2, tel, &id),
          "MODEL_NAME_2 can be read again");
    CHECK(strcmp(tel.model, "HB-SVE 1P/6K Plus") == 0,
          "repeated MODEL_NAME_2 read does not duplicate the suffix");

    svefix::RegMap short_base = svefix::make_base_block();
    Telemetry short_tel{};
    inverter::Identity short_id{};
    CHECK(decode_regmap(short_base, 0x1A00, short_tel, &short_id),
          "short base model decodes");
    CHECK(decode_regmap(name2, inverter::kAddrModelName2, short_tel, &short_id),
          "MODEL_NAME_2 decodes for a short base model");
    CHECK(strcmp(short_tel.model, "SVE-HYB-5K") == 0 &&
              strcmp(short_id.model, "SVE-HYB-5K") == 0,
          "MODEL_NAME_2 is ignored when MODEL_NAME_1 is not full");
  }

  // ---- 0x1300 grid / normal load / backup / smart / generator -------------
  {
    svefix::RegMap m = svefix::make_flow_block();
    Telemetry tel{};
    CHECK(decode_regmap(m, 0x1300, tel), "flow block (126-word read) decodes");
    CHECK(nearf(tel.gridPower, 150.0f), "grid power = sum|3 phases|/10 = 150.0 W");
    CHECK(nearf(tel.gridVoltage, 230.5f), "grid voltage phase A = 230.5 V");
    CHECK(nearf(tel.gridFreq, 50.0f), "grid frequency = 50.00 Hz");
    CHECK(nearf(tel.loadPower, 260.0f), "normal load power = 260.0 W");
    CHECK(nearf(tel.backupPower, 125.0f), "backup load power = 125.0 W (L3 at 0x135E)");
    CHECK(nearf(tel.generatorPower, 400.0f), "generator power = 400.0 W");
    CHECK(nearf(tel.smartPower, 150.0f), "smart load apparent power = 150.0");
    CHECK(nearf(tel.loadPhasePower[0], 200.0f) && nearf(tel.loadPhasePower[1], 50.0f) &&
              nearf(tel.loadPhasePower[2], -10.0f),
          "load phase powers decode");
    CHECK(nearf(tel.gridPhasePower[0], 120.0f) && nearf(tel.gridPhasePower[1], -30.0f) &&
              nearf(tel.gridPhasePower[2], 0.0f),
          "grid phase powers decode");
    CHECK(nearf(tel.inverterPhasePower[0], 220.0f) && nearf(tel.inverterPhasePower[1], 40.0f) &&
              nearf(tel.inverterPhasePower[2], 0.0f),
          "inverter phase powers decode");
    CHECK(nearf(tel.gridVoltageL2, 231.0f) && nearf(tel.gridVoltageL3, 229.5f),
          "grid phase B/C voltages decode");
    CHECK(nearf(tel.gridPhaseCurrent[0], 1.5f) && nearf(tel.gridPhaseCurrent[1], -0.5f) &&
              nearf(tel.gridPhaseCurrent[2], 0.0f),
          "grid phase currents decode");
    CHECK(nearf(tel.backupPhaseVoltage[0], 231.0f) && nearf(tel.backupPhaseVoltage[1], 231.5f) &&
              nearf(tel.backupPhaseVoltage[2], 230.0f),
          "backup phase voltages decode");
    CHECK(nearf(tel.backupPhaseCurrent[0], 2.5f) && nearf(tel.backupPhaseCurrent[1], 1.0f),
          "backup phase currents decode");
    CHECK(nearf(tel.backupPhasePower[0], 100.0f) && nearf(tel.backupPhasePower[1], 20.0f) &&
              nearf(tel.backupPhasePower[2], 5.0f),
          "backup phase powers decode");
    CHECK(nearf(tel.backupApparentPower, 850.0f) && nearf(tel.backupFrequency, 50.0f),
          "backup apparent power and frequency decode");
    CHECK(nearf(tel.backupTodayKwh, 12.34f) && nearf(tel.backupTotalKwh, 56.78f),
          "backup today/total energy decode");
    CHECK(nearf(tel.genPhaseVoltage[0], 240.0f) && nearf(tel.genPhaseVoltage[1], 241.0f) &&
              nearf(tel.genPhaseVoltage[2], 239.0f),
          "generator phase voltages decode");
    CHECK(nearf(tel.genPhaseCurrent[0], 5.0f) && nearf(tel.genPhaseCurrent[1], 3.0f),
          "generator phase currents decode");
    CHECK(nearf(tel.genPhasePower[0], 300.0f) && nearf(tel.genPhasePower[1], 100.0f) &&
              nearf(tel.genPhasePower[2], 0.0f),
          "generator phase powers decode");
    CHECK(nearf(tel.genFrequency, 50.0f) && nearf(tel.genEnergyTodayKwh, 43.21f) &&
              nearf(tel.genEnergyTotalKwh, 87.65f),
          "generator frequency and energy decode");
    CHECK(nearf(tel.loadTodayKwh, 12.34f), "normal load today energy = 12.34 kWh");
    CHECK(nearf(tel.loadTotalKwh, 567.89f), "normal load total energy = 567.89 kWh");
    CHECK(nearf(tel.gridImportTotalKwh, 111.11f), "grid total import energy = 111.11 kWh");
    CHECK(nearf(tel.gridExportTotalKwh, 222.22f), "grid total export energy = 222.22 kWh");
    CHECK(nearf(tel.gridImportTodayKwh, 3.21f), "grid today import energy = 3.21 kWh");
    CHECK(nearf(tel.gridExportTodayKwh, 1.23f), "grid today export energy = 1.23 kWh");
    CHECK((tel.validMask & (TF_GRID_POWER | TF_GRID_VOLTAGE | TF_GRID_FREQ | TF_LOAD_POWER |
                            TF_BACKUP_POWER | TF_SMART_POWER | TF_GEN_POWER | TF_LOAD_ENERGY |
                            TF_GRID_ENERGY | TF_AC_PHASES | TF_GENERATOR_DETAIL |
                            TF_BACKUP_DETAIL)) ==
              (TF_GRID_POWER | TF_GRID_VOLTAGE | TF_GRID_FREQ | TF_LOAD_POWER | TF_BACKUP_POWER |
               TF_SMART_POWER | TF_GEN_POWER | TF_LOAD_ENERGY | TF_GRID_ENERGY | TF_AC_PHASES |
               TF_GENERATOR_DETAIL | TF_BACKUP_DETAIL),
          "all flow valid bits set");
    CHECK((tel.validMask & TF_PV_POWER) == 0, "flow decode does not set PV bits");

    // A truncated 125-word read (one short of the app's 126) must still
    // decode every field that fits before the missing 0x137D word.
    svefix::RegMap m125 = m;
    m125.count = 125;
    Telemetry tel125{};
    CHECK(decode_regmap(m125, 0x1300, tel125), "125-word flow block decodes");
    CHECK(nearf(tel125.generatorPower, 400.0f), "generator power works with a 125-word read");
    CHECK(nearf(tel125.loadTodayKwh, 12.34f), "load energy works with a 125-word read");
    CHECK(nearf(tel125.loadTotalKwh, 567.89f), "load total energy works with a 125-word read");
    CHECK(nearf(tel125.gridImportTodayKwh, 3.21f), "grid today energy works with a 125-word read");
    CHECK(nearf(tel125.gridExportTodayKwh, 1.23f), "grid export energy works with a 125-word read");
    CHECK((tel125.validMask & TF_GENERATOR_DETAIL) == 0,
          "generator total energy valid bit stays clear without the 126th word");

    // A truncated flow block must only fill fields that are actually present.
    svefix::RegMap partial;
    partial.init(0x1300, 6);
    partial.setS32(0x1300, 1200);
    partial.setS32(0x1302, -300);
    partial.setS32(0x1304, 0);
    Telemetry tp{};
    CHECK(decode_regmap(partial, 0x1300, tp), "partial flow block (grid powers only) decodes");
    CHECK(nearf(tp.gridPower, 150.0f), "partial flow block fills grid power");
    CHECK((tp.validMask & TF_LOAD_POWER) == 0 && tp.loadPower == 0.0f,
          "partial flow block leaves missing normal-load power unset");
    CHECK((tp.validMask & TF_GRID_ENERGY) == 0 && tp.gridImportTodayKwh == 0.0f,
          "partial flow block leaves missing grid energy unset");
    CHECK((tp.validMask & TF_LOAD_ENERGY) == 0 && tp.loadTotalKwh == 0.0f,
          "partial flow block leaves missing load total energy unset");
  }

  // ---- 0x2000 battery / SOC block ----------------------------------------
  {
    svefix::RegMap m = svefix::make_soc_block();
    Telemetry tel{};
    CHECK(decode_regmap(m, 0x2000, tel), "SOC/battery block decodes");
    CHECK(nearf(tel.battSoc, 78.0f), "battery SOC 78%");
    CHECK(nearf(tel.battSoh, 97.0f), "battery SOH 97%");
    CHECK(nearf(tel.battVoltage, 51.2f), "battery voltage 51.2 V");
    CHECK(nearf(tel.battCurrent, -12.5f), "battery current -12.50 A (discharging, signed)");
    CHECK(nearf(tel.battPower, -640.0f), "battery power -640.0 W (signed s32)");
    CHECK(nearf(tel.battTempC, 27.0f), "battery temperature 27 C");
    CHECK(nearf(tel.battChargeTodayKwh, 4.5f), "battery charge today 4.50 kWh");
    CHECK(nearf(tel.battDischargeTodayKwh, 3.2f), "battery discharge today 3.20 kWh");
    CHECK(nearf(tel.battChargeTotalKwh, 47.6f) && nearf(tel.battDischargeTotalKwh, 41.4f),
          "battery total charge/discharge 47.60/41.40 kWh");
    CHECK(nearf(tel.bmsChargeLimitVoltage, 56.8f) && nearf(tel.bmsDischargeLimitVoltage, 44.0f),
          "BMS charge/discharge limit voltages decode");
    CHECK(nearf(tel.bmsChargeLimitCurrent, 200.0f) && nearf(tel.bmsDischargeLimitCurrent, 150.0f),
          "BMS charge/discharge limit currents decode");
    CHECK(tel.bmsStatus == 192 && tel.bmsWarning == 1 && tel.bmsProtect == 2,
          "BMS status/warning/protect decode");
    CHECK(tel.batteryErrorCode == 7 && tel.bmsErrorBits == 9,
          "battery error code and BMS error bits decode");
    CHECK((tel.validMask & (TF_BATT_SOC | TF_BATT_SOH | TF_BATT_VOLTAGE | TF_BATT_CURRENT |
                            TF_BATT_POWER | TF_BATT_TEMP | TF_BATT_ENERGY | TF_BATT_TOTAL_ENERGY |
                            TF_BMS | TF_BMS_ERROR)) ==
              (TF_BATT_SOC | TF_BATT_SOH | TF_BATT_VOLTAGE | TF_BATT_CURRENT | TF_BATT_POWER |
               TF_BATT_TEMP | TF_BATT_ENERGY | TF_BATT_TOTAL_ENERGY | TF_BMS | TF_BMS_ERROR),
          "all battery valid bits set");
    CHECK((tel.validMask & TF_PV_POWER) == 0, "SOC decode does not set PV bits");

    svefix::RegMap bad = svefix::make_soc_block();
    bad.set(inverter::kRegBatterySoh, 0xFFFF);
    Telemetry rejected{};
    CHECK(decode_regmap(bad, 0x2000, rejected),
          "SOC block with out-of-range SOH still decodes");
    CHECK((rejected.validMask & TF_BATT_SOH) == 0,
          "out-of-range SOH leaves its valid bit clear");
  }

  // ---- rejection paths ---------------------------------------------------
  // ---- 0x1001 AC output, 0x2100 hybrid and 0x209A battery count ----------
  {
    svefix::RegMap ac = svefix::make_ac_output_block();
    Telemetry tel{};
    CHECK(decode_regmap(ac, 0x1001, tel), "AC output block decodes");
    CHECK(nearf(tel.acOutputVoltage[0], 235.4f) && nearf(tel.acOutputCurrent[0], 3.34f) &&
              nearf(tel.acOutputPower[0], 788.0f, 0.02f),
          "AC output L1 235.4 V / 3.34 A / 788.0 W");
    CHECK(nearf(tel.acOutputVoltage[1], 236.1f) && nearf(tel.acOutputVoltage[2], 234.8f),
          "AC output L2/L3 voltages decode");
    CHECK(nearf(tel.acOutputFrequency, 50.08f, 0.001f), "AC output frequency 50.08 Hz");
    CHECK((tel.validMask & TF_AC_OUTPUT) != 0, "TF_AC_OUTPUT set");

    svefix::RegMap hyb = svefix::make_hybrid_block();
    Telemetry ht{};
    CHECK(decode_regmap(hyb, 0x2100, ht), "hybrid 0x2100 block decodes");
    CHECK(ht.workMode == 0 && (ht.validMask & TF_WORK_MODE) != 0,
          "work mode from 0x2100 = 0 (Self-used)");
    CHECK(nearf(ht.selfConsumptionPercent, 5.0f) && nearf(ht.selfSufficiencyPercent, 99.0f),
          "self-consumption 5 % and self-sufficiency 99 %");
    CHECK((ht.validMask & TF_SELF_USE) != 0, "TF_SELF_USE set");

    svefix::RegMap sentinel = svefix::make_hybrid_block();
    sentinel.set(0x2100, 0xFFFF);
    Telemetry st{};
    CHECK(decode_regmap(sentinel, 0x2100, st) && st.workMode == 0,
          "0x2100 0xFFFF sentinel maps to work mode 0");
    svefix::RegMap high = svefix::make_hybrid_block();
    high.set(0x2100, 0x1234);
    Telemetry hi{};
    CHECK(decode_regmap(high, 0x2100, hi) && hi.workMode == 0xFF,
          "out-of-range work mode maps to 0xFF");

    svefix::RegMap bc = svefix::make_battery_count_block();
    Telemetry bt{};
    CHECK(decode_regmap(bc, 0x209A, bt), "battery count block decodes");
    CHECK(bt.batteryCount == 1 && (bt.validMask & TF_BATTERY_COUNT) != 0,
          "battery count = 1 with TF_BATTERY_COUNT");
  }

  // ---- rejection paths ---------------------------------------------------
  {
    svefix::RegMap m = svefix::make_mppt_block();
    uint8_t frame[512];
    size_t len = m.build(frame, sizeof frame);
    modbus::Response r{};
    CHECK(modbus::parse_response(frame, len, 0x03, &r) == modbus::ParseError::Ok, "fixture parses");
    Telemetry tel{};
    CHECK(!inverter::decode_block(0x1234, r.data, r.data_len, tel), "unknown block start rejected");
    CHECK(!inverter::decode_block(0x1010, r.data, 3, tel), "odd-length payload rejected");
    CHECK(!inverter::decode_block(0x1010, nullptr, r.data_len, tel), "null payload rejected");
    CHECK(!inverter::decode_mppt(r.data, 6, tel), "6-byte payload (PV1 V+I only) rejected");
    CHECK(!inverter::decode_flow(r.data, 0, tel), "empty flow payload rejected");
    CHECK(!inverter::decode_soc(r.data, 1, tel), "1-byte SOC payload rejected");
    CHECK(!inverter::decode_ac_output(r.data, 28, tel), "short AC output payload rejected");
    CHECK(!inverter::decode_hybrid(r.data, 0, tel), "empty hybrid payload rejected");
    CHECK(!inverter::decode_battery_count(r.data, 1, tel), "1-byte battery count rejected");

    uint8_t shortframe[512];
    memcpy(shortframe, frame, len);
    CHECK(modbus::parse_response(shortframe, len - 2, 0x03, &r) != modbus::ParseError::Ok,
          "truncated frame rejected");
    CHECK(modbus::parse_response(frame, len, 0x04, &r) == modbus::ParseError::BadFunction,
          "wrong function code rejected");
    shortframe[0] = 0x02;
    CHECK(modbus::parse_response(shortframe, len, 0x03, &r) == modbus::ParseError::BadAddr,
          "wrong slave address rejected");
  }

  printf(failures ? "\n%d FAILURE(S)\n" : "\nall tests passed\n", failures);
  return failures ? 1 : 0;
}
