#include "inverter.h"

#include <math.h>
#include <string.h>

#include "../../src/sve_regs.h"

namespace inverter {
namespace {

inline uint16_t be16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }

// Bounds-checked view of one response payload that starts at a known register.
struct View {
  const uint8_t* p;
  size_t nbytes;
  uint16_t base;

  bool has(uint16_t reg, size_t words = 1) const {
    if (reg < base) return false;
    size_t off = (size_t)(reg - base) * 2u;
    return off + words * 2u <= nbytes;
  }
  const uint8_t* at(uint16_t reg) const { return p + (size_t)(reg - base) * 2u; }

  bool u16(uint16_t reg, uint16_t* out) const {
    if (!has(reg)) return false;
    *out = be16(at(reg));
    return true;
  }
  bool s16(uint16_t reg, int16_t* out) const {
    uint16_t v;
    if (!u16(reg, &v)) return false;
    *out = (int16_t)v;
    return true;
  }
  bool u32(uint16_t reg, uint32_t* out) const {
    if (!has(reg, 2)) return false;
    const uint8_t* q = at(reg);
    *out = ((uint32_t)q[0] << 24) | ((uint32_t)q[1] << 16) | ((uint32_t)q[2] << 8) | q[3];
    return true;
  }
  bool s32(uint16_t reg, int32_t* out) const {
    uint32_t v;
    if (!u32(reg, &v)) return false;
    *out = (int32_t)v;
    return true;
  }
};

// Copy a NUL/space padded ASCII field and trim trailing blanks.
void copy_ascii(char* dst, size_t cap, const uint8_t* src, size_t n) {
  if (!dst || cap == 0) return;
  size_t m = n < cap - 1 ? n : cap - 1;
  size_t len = 0;
  for (size_t i = 0; i < m; ++i) {
    uint8_t c = src[i];
    if (c == 0) break;
    if (c < 0x20 || c > 0x7E) break;
    dst[len++] = (char)c;
  }
  while (len > 0 && (dst[len - 1] == ' ' || dst[len - 1] == '\t')) --len;
  dst[len] = 0;
}

// The app's summary decoders collapse a three-phase power into
// sum(abs(phase)) / 10 W (getNewInverterInfo 518512-518595).  Return false
// unless all three phases are present so a partial block never reports a
// misleading partial total.
bool sum_abs_phases(const View& v, uint16_t first_reg, uint16_t stride_words, float* out) {
  // Accumulate the three absolute phase values as integers; avoiding a
  // software-emulated double keeps this decoder on the fast path.
  int64_t sum = 0;
  for (uint8_t i = 0; i < kGridPowerPhases; ++i) {
    int32_t raw;
    uint16_t addr = (uint16_t)(first_reg + (uint16_t)i * stride_words);
    if (!v.s32(addr, &raw)) return false;
    sum += raw < 0 ? -(int64_t)raw : (int64_t)raw;
  }
  *out = (float)sum / kPowerDiv;
  return true;
}

}  // namespace

bool decode_base_info(const uint8_t* data, size_t nbytes, Telemetry& tel, Identity* id) {
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kRegModelName};
  bool any = false;

  // MODEL_NAME_1: the app reads a 16-byte ASCII chunk at 0x1A00 (507711-509100).
  if (v.has(kRegModelName, 8)) {
    copy_ascii(tel.model, sizeof tel.model, v.at(kRegModelName), 16);
    if (id) copy_ascii(id->model, sizeof id->model, v.at(kRegModelName), 16);
    any = true;
  }
  // SN_1: 8 words = 16 bytes at 0x1A10.
  if (v.has(kRegSerial, 8)) {
    copy_ascii(tel.serial, sizeof tel.serial, v.at(kRegSerial), 16);
    if (id) copy_ascii(id->serial, sizeof id->serial, v.at(kRegSerial), 16);
    any = true;
  }
  // M_DSP_NUMBER: 6-byte ASCII version at 0x1A1C (field 2 of MODBUS_VERSION).
  if (v.has(kRegDspVersion, 3)) {
    copy_ascii(tel.firmware, sizeof tel.firmware, v.at(kRegDspVersion), 6);
    if (id) copy_ascii(id->firmware, sizeof id->firmware, v.at(kRegDspVersion), 6);
    any = true;
  }
  uint16_t mv;
  if (v.u16(kRegModbusVersion, &mv)) {
    if (id) id->modbus_ver = mv;
    any = true;
  }
  if (any) tel.validMask |= TF_DEVICE_INFO;
  return any;
}

bool decode_mppt(const uint8_t* data, size_t nbytes, Telemetry& tel) {
  // At least one complete PV triplet (V, I, P = 8 bytes).
  if (!data || nbytes < 8 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kRegPv1Base};
  bool any = false;

  uint16_t vu;
  int16_t is;
  uint32_t pu;

  if (v.u16(kRegPv1Base, &vu)) {
    tel.set(TF_PV_VOLTAGE, tel.pvVoltage, (float)vu / kVoltDiv);
    any = true;
  }
  if (v.s16(kRegPv1Base + 1, &is)) {
    tel.set(TF_PV_CURRENT, tel.pvCurrent, (float)is / kCurrDiv);
    any = true;
  }
  if (v.u32(kRegPv1Base + 2, &pu)) {
    tel.set(TF_PV_POWER, tel.pvPower, (float)pu / kPowerDiv);
    any = true;
  }

  if (v.u16(kRegPv2Base, &vu)) {
    tel.set(TF_PV2_VOLTAGE, tel.pv2Voltage, (float)vu / kVoltDiv);
    any = true;
  }
  if (v.s16(kRegPv2Base + 1, &is)) {
    tel.set(TF_PV2_CURRENT, tel.pv2Current, (float)is / kCurrDiv);
    any = true;
  }
  if (v.u32(kRegPv2Base + 2, &pu)) {
    tel.set(TF_PV2_POWER, tel.pv2Power, (float)pu / kPowerDiv);
    any = true;
  }

  if (v.u32(kRegPvTotalPower, &pu)) {
    tel.set(TF_PV_TOTAL_POWER, tel.pvTotalPower, (float)pu / kPowerDiv);
    any = true;
  }
  // TOTAL_ENERGY (0x1021) is in kWh; SOLAR daily energy (0x1027) is in Wh.
  if (v.u32(kRegPvEnergyTotal, &pu)) {
    tel.set(TF_ENERGY_TOTAL, tel.energyTotalKwh, (float)pu);
    any = true;
  }
  if (v.u32(kRegPvEnergyToday, &pu)) {
    tel.set(TF_ENERGY_TODAY, tel.energyTodayKwh, (float)pu / kPvEnergyTodayDiv);
    any = true;
  }
  if (v.s16(kRegBasicTemperature, &is) && is != -30) {
    // BasicTemperature (0x101C): app getNewInverterInfo 520001-520008 reads
    // parsed MPPT_INFO_1 field 9; -30 is the app's "unavailable" sentinel.
    tel.set(TF_INVERTER_TEMP, tel.inverterTempC, (float)is);
    any = true;
  }
  if (v.u16(kRegWorkMode, &vu)) {
    tel.workMode = vu <= 0xFF ? (uint8_t)vu : 0xFF;
    tel.validMask |= TF_WORK_MODE;
    // WORK_MODE / HybStatus bit 13 is the grid state:
    // 0 = WORKING, 1 = NONE.  Do not infer it from grid voltage/power.
    tel.gridConnected = (vu & (1u << 13)) == 0;
    tel.validMask |= TF_GRID_CONNECTED;
    any = true;
  }
  // PV3 (0x1018) and PV4 (0x103E) are decoded by the app but Telemetry has
  // only pv/pv2 slots, so they are intentionally not mapped here.  The
  // firmware total (0x1048) already includes them.
  return any;
}

bool decode_flow(const uint8_t* data, size_t nbytes, Telemetry& tel) {
  // At least the three grid phase powers (3 x s32 = 12 bytes).
  if (!data || nbytes < 12 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kAddrGridLoad};
  bool any = false;
  float p;

  // Grid / normal load / backup / generator powers are three s32 phases;
  // the app aggregates them as sum(abs(phase)) / 10 W.
  if (sum_abs_phases(v, kRegGridPower, kRegGridPowerPhaseWords, &p)) {
    tel.set(TF_GRID_POWER, tel.gridPower, p);
    any = true;
  }
  if (sum_abs_phases(v, kRegNormalLoadPower, kRegGridPowerPhaseWords, &p)) {
    tel.set(TF_LOAD_POWER, tel.loadPower, p);
    any = true;
  }
  if (sum_abs_phases(v, kRegBackupPower, 6, &p)) {
    tel.set(TF_BACKUP_POWER, tel.backupPower, p);
    any = true;
  }
  if (sum_abs_phases(v, kRegGenPower, 5, &p)) {
    tel.set(TF_GEN_POWER, tel.generatorPower, p);
    any = true;
  }

  int32_t ps;
  if (v.s32(kRegSmartLoadApparent, &ps)) {
    // The app calls this SmartLoadApperent (apparent power, VA-like), not W.
    tel.set(TF_SMART_POWER, tel.smartPower, (float)ps / kPowerDiv);
    any = true;
  }

  uint16_t u16;
  if (v.u16(kRegGridVoltage, &u16)) {
    // Phase A voltage; the app exposes all three phases (GRID_VOLTAGE 0x131A).
    tel.set(TF_GRID_VOLTAGE, tel.gridVoltage, (float)u16 / kVoltDiv);
    any = true;
  }
  if (v.u16(kRegGridFrequency, &u16)) {
    tel.set(TF_GRID_FREQ, tel.gridFreq, (float)u16 / kFreqDiv);
    any = true;
  }
  uint32_t u32;
  if (v.u32(kRegNormalLoadTodayEnergy, &u32)) {
    // NormalLoadTodayEnergy (getParamterInfo 548081): /100 kWh.
    tel.set(TF_LOAD_ENERGY, tel.loadTodayKwh, (float)u32 / kEnergyDiv);
    any = true;
  }
  if (v.u32(kRegNormalLoadTotalEnergy, &u32)) {
    // NormalLoadTotalEnergy (0x1310): same 0.01 kWh raw unit as the other
    // energy registers in this block.
    tel.set(TF_LOAD_ENERGY, tel.loadTotalKwh, (float)u32 / kEnergyDiv);
    any = true;
  }
  // Grid energies use the same 0.01 kWh raw unit as load/battery energy.
  if (v.u32(kRegGridImportEnergy, &u32)) {
    tel.gridImportTotalKwh = (float)u32 / kEnergyDiv;
    tel.validMask |= TF_GRID_ENERGY;
    any = true;
  }
  if (v.u32(kRegGridExportEnergy, &u32)) {
    tel.gridExportTotalKwh = (float)u32 / kEnergyDiv;
    tel.validMask |= TF_GRID_ENERGY;
    any = true;
  }
  if (v.u32(kRegGridTodayImportEnergy, &u32)) {
    tel.gridImportTodayKwh = (float)u32 / kEnergyDiv;
    tel.validMask |= TF_GRID_ENERGY;
    any = true;
  }
  if (v.u32(kRegGridTodayExportEnergy, &u32)) {
    tel.gridExportTodayKwh = (float)u32 / kEnergyDiv;
    tel.validMask |= TF_GRID_ENERGY;
    any = true;
  }
  return any;
}

bool decode_soc(const uint8_t* data, size_t nbytes, Telemetry& tel) {
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kAddrSoc};
  bool any = false;

  uint16_t u16;
  int16_t s16;
  int32_t s32;
  uint32_t u32;

  if (v.u16(kRegBatterySoc, &u16)) {
    tel.set(TF_BATT_SOC, tel.battSoc, (float)u16);
    any = true;
  }
  if (v.u16(kRegBatterySoh, &u16)) {
    // SolarTouch 6.17.9 maps batterySOH to this word in the 0x2000 block.
    if (u16 <= 100) tel.set(TF_BATT_SOH, tel.battSoh, (float)u16);
    any = true;
  }
  if (v.u16(kRegBatteryVoltage, &u16)) {
    tel.set(TF_BATT_VOLTAGE, tel.battVoltage, (float)u16 / kVoltDiv);
    any = true;
  }
  if (v.s32(kRegBatteryCurrent, &s32)) {
    // The inverter's raw sign is positive while discharging; Telemetry uses
    // positive = charging.
    tel.set(TF_BATT_CURRENT, tel.battCurrent, (float)-s32 / kCurrDiv);
    any = true;
  }
  if (v.s32(kRegBatteryPower, &s32)) {
    tel.set(TF_BATT_POWER, tel.battPower, (float)-s32 / kPowerDiv);
    any = true;
  }
  if (v.u32(kRegBatteryChargeToday, &u32)) {
    tel.battChargeTodayKwh = (float)u32 / kEnergyDiv;
    tel.validMask |= TF_BATT_ENERGY;
    any = true;
  }
  if (v.u32(kRegBatteryDischargeToday, &u32)) {
    tel.battDischargeTodayKwh = (float)u32 / kEnergyDiv;
    tel.validMask |= TF_BATT_ENERGY;
    any = true;
  }
  if (v.s16(kRegBatteryTemperature, &s16)) {
    // BATTERY_TEMPTER at 0x201B is a raw signed degrees-C value.
    tel.set(TF_BATT_TEMP, tel.battTempC, (float)s16);
    any = true;
  }
  return any;
}

bool decode_block(uint16_t start, const uint8_t* data, size_t nbytes, Telemetry& tel,
                  Identity* id) {
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  switch (start) {
    case kAddrBaseInfo:
      return decode_base_info(data, nbytes, tel, id);
    case kAddrMppt:
      return decode_mppt(data, nbytes, tel);
    case kAddrGridLoad:
      return decode_flow(data, nbytes, tel);
    case kAddrSoc:
      return decode_soc(data, nbytes, tel);
    default:
      // 0x1080 (PV5..PV15) has no Telemetry slot; 0x2100 is optional and its
      // battery-Ah scale was not verified.  Unknown blocks are not guessed.
      return false;
  }
}

}  // namespace inverter
