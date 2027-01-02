#pragma once
#include <stddef.h>
#include <stdint.h>

#include "../../src/telemetry.h"

// SVE / Senergytec inverter decoder - Modbus RTU over BLE GATT FF10/FF11/FF12,
// slave id 1, function 0x03.  Response data starts after the 3-byte response
// header (modbus::Response::data); CRC/framing is handled by modbus.cpp.
//
// Register map provenance (SVE Tech app, decompiled.js in env/work/extract/sve):
//  - 0x1010 MPPT block (104 words): getParamterInfo 545003-547805,
//    getInverterFlow 521177-522185 (HybStatus = 0x104A, field 43).
//  - 0x1A00 base info (48 words): getInverterInfo 507711-509100.
//  - 0x1300 grid/normal-load block (126 words in the app): getParamterInfo
//    547988-548086; single-value power fields use the app's own aggregation
//    (sum of |phase power| / 10; getNewInverterInfo 518512-518595).
//  - 0x2000 battery block (55 words): getParamterInfo 548139-548162 and
//    547087-547164; 0x201B temperature from block 16 (547284).  SOH at 0x2016
//    is from SolarTouch 6.17.9, where it is mapped to batterySOH/T[147].
//  - SolarTouch 6.17.9 local telemetry: 0x1001 AC output block (15 words),
//    0x2100 hybrid work-mode block (98 words, work mode 0x2100 and self-use
//    percentages 0x2160/0x2161), 0x209A battery count, plus additional
//    AC/BMS fields inside the 0x1010/0x1300/0x2000 blocks.
//
// Fields that the app does not prove are left untouched (valid bit clear):
//   * battery state (charge/discharge) - no decoded status register,
//   * grid-to/from-battery and flow directions,
//   * PV3/PV4 and PV5..PV15 voltage/current (only 2 PV inputs exist in
//     Telemetry; PV1/PV2 + the firmware total register 0x1048 are exposed),
//   * energy fields other than normal-load today and battery charge/discharge
//     today (grid "today" registers were not traced to a proven scale).
namespace inverter {

struct Identity {
  char model[24];
  char serial[24];
  char firmware[24];
  uint16_t modbus_ver;
};

// Block starts / lengths (words) from src/sve_regs.h.  The BLE task reads:
//   0x1A00 x 48, 0x1B10 x 24, 0x1001 x 15, 0x1010 x 104, 0x1300 x 126,
//   0x2000 x 55, 0x2100 x 98, 0x209A x 1.  (The 0x1300 block is 126 words in
//   the app; the last word completes the 0x137C generator total-energy pair.)
//
// Dispatches by register start address:
//   0x1A00 -> decode_base_info
//   0x1B10 -> decode_model_name2
//   0x1001 -> decode_ac_output
//   0x1010 -> decode_mppt
//   0x1300 -> decode_flow
//   0x2000 -> decode_soc
//   0x2100 -> decode_hybrid
//   0x209A -> decode_battery_count
// Returns false for an unknown block start, null data, or an odd/short payload
// (a Modbus 0x03 data payload always has an even number of bytes).
bool decode_block(uint16_t start, const uint8_t* data, size_t nbytes, Telemetry& tel,
                  Identity* id = nullptr);

// data starts at register 0x1A00.  Decodes ASCII model (0x1A00 first 16-byte
// chunk; MODEL_NAME_2 at 0x1B10 may extend it), serial (0x1A10, 16 B), DSP
// firmware string (0x1A1C, 6 B) and modbus version (0x1A18, u16).  Sets
// tel.model/serial/firmware and TF_DEVICE_INFO.
bool decode_base_info(const uint8_t* data, size_t nbytes, Telemetry& tel, Identity* id);

// data starts at register 0x1B10 (24 words).  Appends the MODEL_NAME_2 suffix
// when the first 16-byte MODEL_NAME_1 value fills its field and the suffix is
// non-empty.  Re-reading the block is idempotent.  Updates tel.model and model.
bool decode_model_name2(const uint8_t* data, size_t nbytes, Telemetry& tel, Identity* id);

// data starts at register 0x1010.  PV1 (0x1010), PV2 (0x1014) and total solar
// power (0x1048 u32/10 W); power factor/reactive/peak power, current alarms
// and HYB_STATUS grid state (0x104A).  Work mode comes from 0x2100.
bool decode_mppt(const uint8_t* data, size_t nbytes, Telemetry& tel);

// data starts at register 0x1300.  Grid power (sum |3 phase s32| /10 W),
// grid voltage/frequency, normal-load power (sum |3 phases| /10 W),
// backup-load power (phases at 0x1353/0x1359/0x135E), per-phase load/grid/
// inverter powers, grid phase V/I, smart-load apparent power
// (0x134C s32/10, VA-like as reported by the app), generator power
// (phases at 0x136D/0x1372/0x1377), generator/backup per-phase detail and
// energy, normal-load today/total energy, and grid today/total import/export
// energy.
bool decode_flow(const uint8_t* data, size_t nbytes, Telemetry& tel);

// data starts at register 0x2000.  SOC (0x2000), voltage (0x2006 u16/10 V),
// current (0x2007 s32/100 A), power (0x2009 s32/10 W), charge/discharge today
// energy (0x200B/0x200F u32/100 kWh), battery SOH (0x2016, u16 percent) and
// battery temperature (0x201B, s16 C), charge/discharge totals (0x200D/2011),
// and BMS1 status/limits/error words (0x2002-0x2004, 0x202B, 0x2030-0x2035).
bool decode_soc(const uint8_t* data, size_t nbytes, Telemetry& tel);

// data starts at register 0x1001.  Three AC output phases (5 words each):
// u16 V/10, s16 I/100, s32 P/10, u16 Hz/100.
bool decode_ac_output(const uint8_t* data, size_t nbytes, Telemetry& tel);

// data starts at register 0x2100.  Hybrid work mode 0x2100 (0xFFFF -> 0,
// values above 0xFF -> 0xFF) and self-consumption/self-sufficiency at
// 0x2160/0x2161.
bool decode_hybrid(const uint8_t* data, size_t nbytes, Telemetry& tel);

// data starts at register 0x209A.  Battery count word.
bool decode_battery_count(const uint8_t* data, size_t nbytes, Telemetry& tel);

}  // namespace inverter
