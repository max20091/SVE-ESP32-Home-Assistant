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
//   0x1A00 x 48, 0x1010 x 104, 0x1300 x 126, 0x2000 x 55, optionally
//   0x2100 x 98.  (The 0x1300 block is 126 words in the app; the
//   task's 125 words still covers every field decoded here.)
//
// Dispatches by register start address:
//   0x1A00 -> decode_base_info
//   0x1010 -> decode_mppt
//   0x1300 -> decode_flow
//   0x2000 -> decode_soc
// Returns false for an unknown block start, null data, or an odd/short payload
// (a Modbus 0x03 data payload always has an even number of bytes).
bool decode_block(uint16_t start, const uint8_t* data, size_t nbytes, Telemetry& tel,
                  Identity* id = nullptr);

// data starts at register 0x1A00.  Decodes ASCII model (0x1A00 first 16-byte
// chunk), serial (0x1A10, 16 B), DSP firmware string (0x1A1C, 6 B) and modbus
// version (0x1A18, u16).  Sets tel.model/serial/firmware and TF_DEVICE_INFO.
bool decode_base_info(const uint8_t* data, size_t nbytes, Telemetry& tel, Identity* id);

// data starts at register 0x1010.  PV1 (0x1010), PV2 (0x1014) and total solar
// power (0x1048 u32/10 W); work mode 0x104A -> tel.workMode.
bool decode_mppt(const uint8_t* data, size_t nbytes, Telemetry& tel);

// data starts at register 0x1300.  Grid power (sum |3 phase s32| /10 W),
// grid voltage/frequency, normal-load power (sum |3 phases| /10 W),
// backup-load power (sum |3 phases| /10 W), smart-load apparent power
// (0x134C s32/10, VA-like as reported by the app), generator power
// (sum |3 phases| /10 W), normal-load today/total energy, and grid
// today/total import/export energy.
bool decode_flow(const uint8_t* data, size_t nbytes, Telemetry& tel);

// data starts at register 0x2000.  SOC (0x2000), voltage (0x2006 u16/10 V),
// current (0x2007 s32/100 A), power (0x2009 s32/10 W), charge/discharge today
// energy (0x200B/0x200F u32/100 kWh), battery SOH (0x2016, u16 percent) and
// battery temperature (0x201B, s16 C).
bool decode_soc(const uint8_t* data, size_t nbytes, Telemetry& tel);

}  // namespace inverter
