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
    CHECK(tel.workMode == 3, "work mode 0x104A = 3");
    CHECK(tel.gridConnected, "grid connected from 0x104A bit 13 clear");
    CHECK((tel.validMask & (TF_PV_VOLTAGE | TF_PV_CURRENT | TF_PV_POWER | TF_PV2_VOLTAGE |
                            TF_PV2_CURRENT | TF_PV2_POWER | TF_PV_TOTAL_POWER | TF_WORK_MODE |
                            TF_ENERGY_TOTAL | TF_ENERGY_TODAY | TF_INVERTER_TEMP |
                            TF_GRID_CONNECTED)) ==
              (TF_PV_VOLTAGE | TF_PV_CURRENT | TF_PV_POWER | TF_PV2_VOLTAGE | TF_PV2_CURRENT |
               TF_PV2_POWER | TF_PV_TOTAL_POWER | TF_WORK_MODE | TF_ENERGY_TOTAL | TF_ENERGY_TODAY |
               TF_INVERTER_TEMP | TF_GRID_CONNECTED),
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

  // ---- 0x1300 grid / normal load / backup / smart / generator -------------
  {
    svefix::RegMap m = svefix::make_flow_block();
    Telemetry tel{};
    CHECK(decode_regmap(m, 0x1300, tel), "flow block (126-word read) decodes");
    CHECK(nearf(tel.gridPower, 150.0f), "grid power = sum|3 phases|/10 = 150.0 W");
    CHECK(nearf(tel.gridVoltage, 230.5f), "grid voltage phase A = 230.5 V");
    CHECK(nearf(tel.gridFreq, 50.0f), "grid frequency = 50.00 Hz");
    CHECK(nearf(tel.loadPower, 260.0f), "normal load power = 260.0 W");
    CHECK(nearf(tel.backupPower, 120.0f), "backup load power = 120.0 W");
    CHECK(nearf(tel.generatorPower, 400.0f), "generator power = 400.0 W");
    CHECK(nearf(tel.smartPower, 150.0f), "smart load apparent power = 150.0");
    CHECK(nearf(tel.loadTodayKwh, 12.34f), "normal load today energy = 12.34 kWh");
    CHECK(nearf(tel.loadTotalKwh, 567.89f), "normal load total energy = 567.89 kWh");
    CHECK(nearf(tel.gridImportTotalKwh, 111.11f), "grid total import energy = 111.11 kWh");
    CHECK(nearf(tel.gridExportTotalKwh, 222.22f), "grid total export energy = 222.22 kWh");
    CHECK(nearf(tel.gridImportTodayKwh, 3.21f), "grid today import energy = 3.21 kWh");
    CHECK(nearf(tel.gridExportTodayKwh, 1.23f), "grid today export energy = 1.23 kWh");
    CHECK((tel.validMask & (TF_GRID_POWER | TF_GRID_VOLTAGE | TF_GRID_FREQ | TF_LOAD_POWER |
                            TF_BACKUP_POWER | TF_SMART_POWER | TF_GEN_POWER | TF_LOAD_ENERGY |
                            TF_GRID_ENERGY)) ==
              (TF_GRID_POWER | TF_GRID_VOLTAGE | TF_GRID_FREQ | TF_LOAD_POWER | TF_BACKUP_POWER |
               TF_SMART_POWER | TF_GEN_POWER | TF_LOAD_ENERGY | TF_GRID_ENERGY),
          "all flow valid bits set");
    CHECK((tel.validMask & TF_PV_POWER) == 0, "flow decode does not set PV bits");

    // The BLE task reads 125 words (one short of the app's 126); all fields
    // decoded here must still be available.
    svefix::RegMap m125 = m;
    m125.count = 125;
    Telemetry tel125{};
    CHECK(decode_regmap(m125, 0x1300, tel125), "125-word flow block decodes");
    CHECK(nearf(tel125.generatorPower, 400.0f), "generator power works with a 125-word read");
    CHECK(nearf(tel125.loadTodayKwh, 12.34f), "load energy works with a 125-word read");
    CHECK(nearf(tel125.loadTotalKwh, 567.89f), "load total energy works with a 125-word read");
    CHECK(nearf(tel125.gridImportTodayKwh, 3.21f), "grid today energy works with a 125-word read");
    CHECK(nearf(tel125.gridExportTodayKwh, 1.23f), "grid export energy works with a 125-word read");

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
    CHECK((tel.validMask & (TF_BATT_SOC | TF_BATT_SOH | TF_BATT_VOLTAGE | TF_BATT_CURRENT |
                            TF_BATT_POWER | TF_BATT_TEMP | TF_BATT_ENERGY)) ==
              (TF_BATT_SOC | TF_BATT_SOH | TF_BATT_VOLTAGE | TF_BATT_CURRENT | TF_BATT_POWER |
               TF_BATT_TEMP | TF_BATT_ENERGY),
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
