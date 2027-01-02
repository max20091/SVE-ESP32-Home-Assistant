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

constexpr size_t kModelNameBaseBytes = 16;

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

// MODEL_NAME_2 only continues a MODEL_NAME_1 that filled its 16-byte field.
void append_model_suffix(char* model, size_t cap, const char* suffix) {
  if (!model || !suffix || !suffix[0]) return;
  const size_t base = strlen(model);
  if (base != kModelNameBaseBytes || base + 1 >= cap) return;
  const size_t room = cap - 1 - base;
  size_t n = strlen(suffix);
  if (n > room) n = room;
  memcpy(model + base, suffix, n);
  model[base + n] = 0;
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

bool read_phases_u16(const View& v, const uint16_t regs[3], float div, float out[3]) {
  bool ok = true;
  for (uint8_t i = 0; i < kGridPowerPhases; ++i) {
    uint16_t raw;
    if (!v.u16(regs[i], &raw)) { ok = false; continue; }
    out[i] = (float)raw / div;
  }
  return ok;
}

bool read_phases_s32(const View& v, const uint16_t regs[3], float div, float out[3]) {
  bool ok = true;
  for (uint8_t i = 0; i < kGridPowerPhases; ++i) {
    int32_t raw;
    if (!v.s32(regs[i], &raw)) { ok = false; continue; }
    out[i] = (float)raw / div;
  }
  return ok;
}

}  // namespace

bool decode_base_info(const uint8_t* data, size_t nbytes, Telemetry& tel, Identity* id) {
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kRegModelName};
  bool any = false;

  // MODEL_NAME_1: the app reads a 16-byte ASCII chunk at 0x1A00 (507711-509100).
  // MODEL_NAME_2 at 0x1B10 may continue it (see decode_model_name2).
  if (v.has(kRegModelName, 8)) {
    copy_ascii(tel.model, sizeof tel.model, v.at(kRegModelName), kModelNameBaseBytes);
    if (id) copy_ascii(id->model, sizeof id->model, v.at(kRegModelName), kModelNameBaseBytes);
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

bool decode_model_name2(const uint8_t* data, size_t nbytes, Telemetry& tel, Identity* id) {
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kAddrModelName2};
  if (!v.has(kRegModelName2)) return false;
  char suffix[sizeof tel.model] = {0};
  const size_t max_bytes = nbytes < 48 ? nbytes : 48;
  copy_ascii(suffix, sizeof suffix, v.at(kRegModelName2), max_bytes);
  if (!suffix[0]) return true;
  append_model_suffix(tel.model, sizeof tel.model, suffix);
  if (id) append_model_suffix(id->model, sizeof id->model, suffix);
  return true;
}

bool decode_mppt(const uint8_t* data, size_t nbytes, Telemetry& tel) {
  // At least one complete PV triplet (V, I, P = 8 bytes).
  if (!data || nbytes < 8 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kRegPv1Base};
  bool any = false;

  uint16_t vu;
  int16_t is;
  uint32_t pu;
  int32_t ps;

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
  if (v.s16(kRegPowerFactor, &is)) {
    tel.powerFactor = (float)is / 1000.0f;
    tel.validMask |= TF_POWER_FACTOR;
    any = true;
  }
  if (v.s32(kRegReactivePower, &ps)) {
    tel.reactivePower = (float)ps / kPowerDiv;
    tel.validMask |= TF_REACTIVE_POWER;
    any = true;
  }
  if (v.u32(kRegPeakPower, &pu)) {
    tel.peakPowerToday = (float)pu / kPowerDiv;
    tel.validMask |= TF_PEAK_POWER;
    any = true;
  }
  if (v.u32(kRegCurrentAlarm, &pu)) {
    tel.currentAlarm = pu;
    any = true;
  }
  if (v.u16(kRegNewCurrentAlarm, &vu)) {
    tel.newCurrentAlarm = vu;
    any = true;
  }
  if (v.has(kRegCurrentAlarm, 2) && v.has(kRegNewCurrentAlarm)) {
    tel.validMask |= TF_CURRENT_ALARM;
  }
  if (v.u16(kRegHybStatus, &vu)) {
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
  // Backup/EPS powers are not evenly spaced: phases start at +0, +6 and +11.
  const uint16_t backup_power_addr[3] = {kRegBackupPower, (uint16_t)(kRegBackupPower + 6),
                                         (uint16_t)(kRegBackupPower + 11)};
  int64_t backup_sum = 0;
  bool backup_power_ok = true;
  for (uint8_t i = 0; i < kGridPowerPhases; ++i) {
    int32_t raw;
    if (!v.s32(backup_power_addr[i], &raw)) { backup_power_ok = false; continue; }
    tel.backupPhasePower[i] = (float)raw / kPowerDiv;
    backup_sum += raw < 0 ? -(int64_t)raw : (int64_t)raw;
  }
  if (backup_power_ok) {
    tel.set(TF_BACKUP_POWER, tel.backupPower, (float)backup_sum / kPowerDiv);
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

  // Per-phase load/grid/inverter powers and grid phase voltage/current.
  const uint16_t grid_power_addr[3] = {kRegGridPower, (uint16_t)(kRegGridPower + 2),
                                       (uint16_t)(kRegGridPower + 4)};
  const uint16_t load_power_addr[3] = {kRegNormalLoadPower, (uint16_t)(kRegNormalLoadPower + 2),
                                       (uint16_t)(kRegNormalLoadPower + 4)};
  const uint16_t inverter_power_addr[3] = {kRegInverterPower, (uint16_t)(kRegInverterPower + 2),
                                           (uint16_t)(kRegInverterPower + 4)};
  const uint16_t grid_current_addr[3] = {kRegGridCurrent, (uint16_t)(kRegGridCurrent + 2),
                                         (uint16_t)(kRegGridCurrent + 4)};
  bool phases_ok = read_phases_s32(v, grid_power_addr, kPowerDiv, tel.gridPhasePower);
  phases_ok = read_phases_s32(v, load_power_addr, kPowerDiv, tel.loadPhasePower) && phases_ok;
  phases_ok = read_phases_s32(v, inverter_power_addr, kPowerDiv, tel.inverterPhasePower) && phases_ok;
  phases_ok = read_phases_s32(v, grid_current_addr, kCurrDiv, tel.gridPhaseCurrent) && phases_ok;
  phases_ok = phases_ok && v.has(kRegGridVoltage);
  bool grid_l2_ok = v.u16((uint16_t)(kRegGridVoltage + 1), &u16);
  if (grid_l2_ok) {
    tel.gridVoltageL2 = (float)u16 / kVoltDiv;
    any = true;
  }
  bool grid_l3_ok = v.u16((uint16_t)(kRegGridVoltage + 2), &u16);
  if (grid_l3_ok) {
    tel.gridVoltageL3 = (float)u16 / kVoltDiv;
    any = true;
  }
  if (phases_ok && grid_l2_ok && grid_l3_ok) tel.validMask |= TF_AC_PHASES;

  // Generator detail (voltages, currents, powers, frequency and energy).
  const uint16_t gen_voltage_addr[3] = {kRegGenVoltage, (uint16_t)(kRegGenVoltage + 5),
                                        (uint16_t)(kRegGenVoltage + 10)};
  const uint16_t gen_current_addr[3] = {kRegGenCurrent, (uint16_t)(kRegGenCurrent + 5),
                                        (uint16_t)(kRegGenCurrent + 10)};
  const uint16_t gen_power_addr[3] = {kRegGenPower, (uint16_t)(kRegGenPower + 5),
                                      (uint16_t)(kRegGenPower + 10)};
  bool gen_ok = read_phases_u16(v, gen_voltage_addr, kVoltDiv, tel.genPhaseVoltage);
  gen_ok = read_phases_s32(v, gen_current_addr, kCurrDiv, tel.genPhaseCurrent) && gen_ok;
  gen_ok = read_phases_s32(v, gen_power_addr, kPowerDiv, tel.genPhasePower) && gen_ok;
  bool gen_freq_ok = v.u16(kRegGenFrequency, &u16);
  if (gen_freq_ok) tel.genFrequency = (float)u16 / kFreqDiv;
  bool gen_today_ok = v.u32(kRegGenTodayEnergy, &u32);
  if (gen_today_ok) tel.genEnergyTodayKwh = (float)u32 / kEnergyDiv;
  bool gen_total_ok = v.u32(kRegGenTotalEnergy, &u32);
  if (gen_total_ok) tel.genEnergyTotalKwh = (float)u32 / kEnergyDiv;
  if (gen_ok && gen_freq_ok && gen_today_ok && gen_total_ok) {
    tel.validMask |= TF_GENERATOR_DETAIL;
  }
  any = any || gen_ok || gen_freq_ok || gen_today_ok || gen_total_ok;

  // Backup/EPS detail. Voltage/current offsets mirror the backup powers.
  const uint16_t backup_voltage_addr[3] = {kRegBackupVoltage, (uint16_t)(kRegBackupVoltage + 6),
                                          (uint16_t)(kRegBackupVoltage + 11)};
  const uint16_t backup_current_addr[3] = {kRegBackupCurrent, (uint16_t)(kRegBackupCurrent + 6),
                                          (uint16_t)(kRegBackupCurrent + 11)};
  bool backup_ok = read_phases_u16(v, backup_voltage_addr, kVoltDiv, tel.backupPhaseVoltage);
  backup_ok = read_phases_s32(v, backup_current_addr, kCurrDiv, tel.backupPhaseCurrent) && backup_ok;
  if (v.s32(kRegBackupLoadApparent, &ps)) {
    tel.backupApparentPower = (float)ps / kPowerDiv;
  } else {
    backup_ok = false;
  }
  bool backup_freq_ok = v.u16(kRegBackupFrequency, &u16);
  if (backup_freq_ok) tel.backupFrequency = (float)u16 / kFreqDiv;
  bool backup_today_ok = v.u32(kRegBackupTodayEnergy, &u32);
  if (backup_today_ok) tel.backupTodayKwh = (float)u32 / kEnergyDiv;
  bool backup_total_ok = v.u32(kRegBackupTotalEnergy, &u32);
  if (backup_total_ok) tel.backupTotalKwh = (float)u32 / kEnergyDiv;
  if (backup_power_ok && backup_ok && backup_freq_ok && backup_today_ok && backup_total_ok) {
    tel.validMask |= TF_BACKUP_DETAIL;
  }
  any = any || backup_power_ok || backup_ok || backup_freq_ok || backup_today_ok || backup_total_ok;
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
  if (v.u32(kRegBatteryChargeTotal, &u32)) {
    tel.battChargeTotalKwh = (float)u32 / kEnergyDiv;
    any = true;
  }
  if (v.u32(kRegBatteryDischargeTotal, &u32)) {
    tel.battDischargeTotalKwh = (float)u32 / kEnergyDiv;
    any = true;
  }
  if (v.has(kRegBatteryChargeTotal, 2) && v.has(kRegBatteryDischargeTotal, 2)) {
    tel.validMask |= TF_BATT_TOTAL_ENERGY;
  }
  if (v.s16(kRegBatteryTemperature, &s16)) {
    // BATTERY_TEMPTER at 0x201B is a raw signed degrees-C value.
    tel.set(TF_BATT_TEMP, tel.battTempC, (float)s16);
    any = true;
  }
  // BMS1 status and charge/discharge limits (SolarTouch 6.17.9).
  bool bms_ok = true;
  if (v.u16(kRegBmsStatus, &u16)) { tel.bmsStatus = u16; } else { bms_ok = false; }
  if (v.u16(kRegBmsWarning, &u16)) { tel.bmsWarning = u16; } else { bms_ok = false; }
  if (v.u16(kRegBmsProtect, &u16)) { tel.bmsProtect = u16; } else { bms_ok = false; }
  if (v.u16(kRegBmsChargeVoltage, &u16)) { tel.bmsChargeLimitVoltage = (float)u16 / kVoltDiv; } else { bms_ok = false; }
  if (v.u16(kRegBmsDischargeVoltage, &u16)) { tel.bmsDischargeLimitVoltage = (float)u16 / kVoltDiv; } else { bms_ok = false; }
  if (v.u32(kRegBmsChargeCurrent, &u32)) { tel.bmsChargeLimitCurrent = (float)u32 / kCurrDiv; } else { bms_ok = false; }
  if (v.u32(kRegBmsDischargeCurrent, &u32)) { tel.bmsDischargeLimitCurrent = (float)u32 / kCurrDiv; } else { bms_ok = false; }
  if (bms_ok) {
    tel.validMask |= TF_BMS;
    any = true;
  }
  bool err_ok = true;
  if (v.u16(kRegBatteryErrorCode, &u16)) { tel.batteryErrorCode = u16; } else { err_ok = false; }
  if (v.u16(kRegBmsError, &u16)) { tel.bmsErrorBits = u16; } else { err_ok = false; }
  if (err_ok) {
    tel.validMask |= TF_BMS_ERROR;
    any = true;
  }
  return any;
}

bool decode_ac_output(const uint8_t* data, size_t nbytes, Telemetry& tel) {
  // Three phases, 5 words each: u16 V/10, s16 I/100, s32 P/10, u16 Hz/100.
  if (!data || nbytes < 30 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kAddrAcOutput};
  bool any = false;
  for (uint8_t i = 0; i < 3; ++i) {
    const uint16_t base = (uint16_t)(kAddrAcOutput + i * 5u);
    uint16_t vu, fu;
    int16_t is;
    int32_t ps;
    if (v.u16(base, &vu)) { tel.acOutputVoltage[i] = (float)vu / kVoltDiv; any = true; }
    if (v.s16(base + 1, &is)) { tel.acOutputCurrent[i] = (float)is / kCurrDiv; any = true; }
    if (v.s32(base + 2, &ps)) { tel.acOutputPower[i] = (float)ps / kPowerDiv; any = true; }
    if (v.u16(base + 4, &fu)) {
      if (i == 0) tel.acOutputFrequency = (float)fu / kFreqDiv;
      any = true;
    }
  }
  if (any) tel.validMask |= TF_AC_OUTPUT;
  return any;
}

bool decode_hybrid(const uint8_t* data, size_t nbytes, Telemetry& tel) {
  // 0x2100..0x2161: work mode 0x2100, self-use percentages 0x2160/0x2161.
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kAddrHybrid};
  bool any = false;
  uint16_t u16;
  if (v.u16(kRegHybridWorkMode, &u16)) {
    // The app maps the 0xFFFF sentinel to 0; other values above the enum
    // range are reported as unknown (0xFF).
    tel.workMode = (u16 == 0xFFFF) ? 0 : (u16 > 0xFF ? 0xFF : (uint8_t)u16);
    tel.validMask |= TF_WORK_MODE;
    any = true;
  }
  bool self_ok = true;
  if (v.u16(kRegSelfConsumption, &u16)) { tel.selfConsumptionPercent = (float)u16; } else { self_ok = false; }
  if (v.u16(kRegSelfSufficiency, &u16)) { tel.selfSufficiencyPercent = (float)u16; } else { self_ok = false; }
  if (self_ok) {
    tel.validMask |= TF_SELF_USE;
    any = true;
  }
  return any;
}

bool decode_battery_count(const uint8_t* data, size_t nbytes, Telemetry& tel) {
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  const View v{data, nbytes, kAddrBatteryCount};
  uint16_t u16;
  if (!v.u16(kRegBatteryCount, &u16)) return false;
  tel.batteryCount = u16;
  tel.validMask |= TF_BATTERY_COUNT;
  return true;
}

bool decode_block(uint16_t start, const uint8_t* data, size_t nbytes, Telemetry& tel,
                  Identity* id) {
  if (!data || nbytes < 2 || (nbytes & 1u)) return false;
  switch (start) {
    case kAddrBaseInfo:
      return decode_base_info(data, nbytes, tel, id);
    case kAddrModelName2:
      return decode_model_name2(data, nbytes, tel, id);
    case kAddrMppt:
      return decode_mppt(data, nbytes, tel);
    case kAddrGridLoad:
      return decode_flow(data, nbytes, tel);
    case kAddrSoc:
      return decode_soc(data, nbytes, tel);
    case kAddrAcOutput:
      return decode_ac_output(data, nbytes, tel);
    case kAddrHybrid:
      return decode_hybrid(data, nbytes, tel);
    case kAddrBatteryCount:
      return decode_battery_count(data, nbytes, tel);
    default:
      // 0x1080 (PV5..PV15) has no Telemetry slot.  Unknown blocks are not guessed.
      return false;
  }
}

}  // namespace inverter
