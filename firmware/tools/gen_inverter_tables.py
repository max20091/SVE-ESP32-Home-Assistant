#!/usr/bin/env python3
"""Generate src/sve_regs.h from the SVE/Senergytec register table.

Single source of truth for the constants the SVE inverter decoder uses. The
addresses/scales were recovered from the SVE Tech app (React Native/Hermes,
env/work/extract/sve/decompiled.js); the battery SOH word at 0x2016 and the
new local telemetry fields come from SolarTouch 6.17.9
(env/work/extract/solartouch/assets/index.android.bundle).
Every entry is documented next to its definition.

Run from anywhere:
    python3 tools/gen_inverter_tables.py
The output is deterministic and safe to re-run; commit the generated header.
"""
from pathlib import Path

# (constant, address, comment)
REGS = [
    # ---- 0x1A00 base info (getInverterInfo, decompiled.js 507711-509100) ----
    ("ModelName", 0x1A00, "MODEL_NAME_1: ASCII model name, first 16-byte chunk (8 words, NUL padded)"),
    ("ModelName2", 0x1B10, "MODEL_NAME_2: ASCII model-name continuation (24 words / 3 x 16 B, NUL padded)"),
    ("Serial", 0x1A10, "SN_1: ASCII serial (8 words / 16 B)"),
    ("ModbusVersion", 0x1A18, "MODBUS_VERSION: u16; start of the 17-word version block"),
    ("DspVersion", 0x1A1C, "M_DSP_NUMBER: ASCII 6 B software version (field 2 of the version block)"),
    ("PvAccount", 0x1A3B, "PV_ACCOUNT: u16 number of PV inputs (outside the 48-word base block)"),
    ("AcAccount", 0x1A48, "AC_ACCOUNT: u16 number of AC phases (outside the base block)"),

    # ---- 0x1010 MPPT block (getParamterInfo 545003-547805, getInverterFlow 521177) ----
    ("Pv1Base", 0x1010, "PV1: u16 V/10, s16 I/100, u32 P/10 at +0,+1,+2"),
    ("Pv2Base", 0x1014, "PV2: u16 V/10, s16 I/100, u32 P/10"),
    ("Pv3Base", 0x1018, "PV3: u16 V/10, s16 I/100, u32 P/10"),
    ("BasicTemperature", 0x101C, "BasicTemperature: inverter temperature, signed raw degC (-30 = unavailable)"),
    ("WorkModeForInverter", 0x101D, "WORK_MODE_FOR_INVERTER: status bitfield (also warningCode[0] in flow)"),
    ("Pv4Base", 0x103E, "PV4 (MPPT_INFO_2): u16 V/10, s16 I/100, u32 P/10"),
    ("PvTotalPower", 0x1048, "CURRENT_POWER: u32 total solar power /10 W"),
    ("PvEnergyTotal", 0x1021, "TOTAL_ENERGY: u32 PV lifetime energy in kWh (getParamterInfo raw; getNewInverterInfo *1000 -> Wh)"),
    ("PvEnergyToday", 0x1027, "SOLAR daily PV energy in Wh (getNewInverterInfo BasicE_Today raw; /1000 -> kWh)"),
    ("HybStatus", 0x104A, "HYB_STATUS: u16 status bitfield (bit 13 grid state; not the work-mode enum)"),
    ("PowerFactor", 0x103D, "OUTPUT_POWER_FACTOR: s16 /1000 (SolarTouch acSide.summary.powerRate)"),
    ("ReactivePower", 0x1039, "OUTPUT_REACTIVE_POWER: s32 /10 var (SolarTouch acSide.summary.reactivePower)"),
    ("CurrentAlarm", 0x101E, "CURRENT_ALARM: 32-bit alarm bitfield (SolarTouch T[0] HYBBIT32)"),
    ("NewCurrentAlarm", 0x1020, "NEW_CURRENT_ALARM: u16 alarm bitfield (SolarTouch T[39] HYBBIT16)"),
    ("PvExtBase", 0x1080, "PV5..PV15 (MPPT_INFO_3): 11 x (u16 V/10, s16 I/100, u32 P/10)"),
    ("PeakPower", 0x103B, "PEAK_POWER: u32 /10 W"),

    # ---- 0x1300 grid / normal load block (getParamterInfo 547988-548086) ----
    ("GridPower", 0x1300, "3 x s32 phase active power (import/export), /10 W; words 0-5"),
    ("GridPowerPhaseWords", 2, "stride in words between the three s32 phase powers"),
    ("GridImportEnergy", 0x1306, "u32 total grid import energy /100 kWh"),
    ("GridExportEnergy", 0x1308, "u32 total grid export energy /100 kWh"),
    ("NormalLoadPower", 0x130A, "3 x s32 normal-load phase active power, /10 W; words 10-15"),
    ("NormalLoadTotalEnergy", 0x1310, "u32 normal load total energy /100 kWh"),
    ("GridVoltage", 0x131A, "3 x u16 grid phase voltage /10 V; words 0-2 of GRID_VOLTAGE"),
    ("GridCurrent", 0x131D, "3 x s32 grid phase current /100 A; words 3-8 of GRID_VOLTAGE"),
    ("InverterPower", 0x1312, "3 x s32 inverter output phase power /10 W (app grid.L1..L3Outputpower)"),
    ("NormalLoadVoltage", 0x1323, "3 x u16 normal-load phase voltage /10 V; words 9-11"),
    ("NormalLoadCurrent", 0x1326, "3 x s32 normal-load phase current /100 A; words 12-17"),
    ("NormalLoadTodayEnergy", 0x1336, "u32 normal load today energy /100 kWh (NORMAL_TODAY)"),
    ("GridTodayImportEnergy", 0x1332, "u32 grid today import energy /100 kWh (CLIENT_HOME_DAILY.GRID_IMPORT_AND_EXPORT)"),
    ("GridTodayExportEnergy", 0x1334, "u32 grid today export energy /100 kWh"),
    ("GridFrequency", 0x1338, "u16 grid frequency /100 Hz (NORMAL_TODAY word 2)"),
    ("NormalLoadFrequency", 0x1339, "u16 normal-load frequency /100 Hz"),
    ("SmartLoadApparent", 0x134C, "s32 smart-load apparent power /10 (SMARTLOAD_APPARENT) - VA-like"),
    ("BackupLoadApparent", 0x134E, "s32 backup-load apparent power /10 (BACKUPLOAD_APPARENT)"),
    ("BackupVoltage", 0x1350, "BACKUPLOAD_VOLTAGE: u16 V0/10; V1 at +6, V2 at +11"),
    ("BackupCurrent", 0x1351, "BACKUPLOAD_CURRENT: s32 I0/100; V1 at +6, V2 at +11"),
    ("BackupPower", 0x1353, "s32 backup P0 /10 W; P1 at +6 words, P2 at +11 words"),
    ("BackupFrequency", 0x1355, "u16 backup frequency /100 Hz"),
    ("BackupTodayEnergy", 0x1360, "u32 backup load today energy /100 kWh"),
    ("BackupTotalEnergy", 0x1362, "u32 backup load total energy /100 kWh"),
    ("GenVoltage", 0x136A, "GEN_INFO: u16 V0/10; V1 at +5, V2 at +10"),
    ("GenCurrent", 0x136B, "GEN_INFO: s32 I0/100; I1 at +5, I2 at +10"),
    ("GenPower", 0x136D, "s32 gen P0 /10 W; P1 at +5 words, P2 at +10 words"),
    ("GenFrequency", 0x1379, "u16 generator frequency /100 Hz"),
    ("GenTodayEnergy", 0x137A, "u32 generator today energy /100 kWh"),
    ("GenTotalEnergy", 0x137C, "u32 generator total energy /100 kWh"),

    # ---- 0x2000 battery / SOC block (getParamterInfo 548139-548162, 547087-547164) ----
    ("BatterySoc", 0x2000, "BATTRERY_INFO word 0: u16 SOC percent"),
    ("BatteryVoltage", 0x2006, "u16 battery voltage /10 V (BATTRERY_INFO field 3)"),
    ("BatteryCurrent", 0x2007, "s32 battery current /100 A (field 4, + = charge)"),
    ("BatteryPower", 0x2009, "s32 battery power /10 W (field 5)"),
    ("BatteryChargeToday", 0x200B, "u32 battery charge today /100 kWh"),
    ("BatteryChargeTotal", 0x200D, "u32 battery charge total /100 kWh"),
    ("BatteryDischargeToday", 0x200F, "u32 battery discharge today /100 kWh"),
    ("BatteryDischargeTotal", 0x2011, "u32 battery discharge total /100 kWh"),
    ("BatteryErrorCode", 0x2013, "BATTERY_ERROR_CODE (1 word, fault code - mapping not decoded)"),
    ("BatterySoh", 0x2016, "BATTERY_SOH: u16 health percent (SolarTouch 6.17.9 T[147], battery block 0x2000)"),
    ("BatteryTemperature", 0x201B, "BATTERY_TEMPTER: s16 degrees C, raw (getParamterInfo field 16)"),
    ("BatteryAh", 0x2112, "STORAGE.BATTERY_AH (1 word; in optional 0x2100 block, scale unverified)"),
    ("BatteryCount", 0x209A, "battery count (SolarTouch getBatteryNumber; separate one-word read)"),
    ("BmsStatus", 0x2002, "BMS status word (SolarTouch bms1.status)"),
    ("BmsWarning", 0x2003, "BMS warning/error bitfield (SolarTouch bms1.warning)"),
    ("BmsProtect", 0x2004, "BMS protect bitfield (SolarTouch bms1.protect)"),
    ("BmsError", 0x202B, "BMS error bitfield (SolarTouch longmsg11 HYBBIT16)"),
    ("BmsChargeVoltage", 0x2030, "BMS charge limit voltage /10 V"),
    ("BmsDischargeVoltage", 0x2031, "BMS discharge limit voltage /10 V"),
    ("BmsChargeCurrent", 0x2032, "BMS charge limit current u32 /100 A"),
    ("BmsDischargeCurrent", 0x2034, "BMS discharge limit current u32 /100 A"),
    ("HybridWorkMode", 0x2100, "STORAGE.WORK_MODE: u16 hybrid work-mode enum (SolarTouch T[42])"),
    ("SelfConsumption", 0x2160, "self-consumption percent (u16)"),
    ("SelfSufficiency", 0x2161, "self-sufficiency percent (u16)"),
]

# (constant, address, words, comment)
BLOCKS = [
    ("kAddrBaseInfo", 0x1A00, 48, "base info: model, serial, modbus + DSP version"),
    ("kAddrModelName2", 0x1B10, 24, "MODEL_NAME_2: model-name continuation (getInverterInfo request 1)"),
    ("kAddrMppt", 0x1010, 104, "MPPT_INFO_1 big block: PV1-4, total power, temperature"),
    ("kAddrAcOutput", 0x1001, 15, "AC output phase V/I/P/F (SolarTouch AC_V_C)"),
    ("kAddrMpptExt", 0x1080, 44, "MPPT_INFO_3: PV5..PV15"),
    ("kAddrGridLoad", 0x1300, 126, "POWER.DIAGRAM.GRID_AND_NORMAL_LOAD (getNewInverterInfo reads 126 words)"),
    ("kAddrSoc", 0x2000, 55, "POWER.DIAGRAM.SOC / BATTRERY_INFO block"),
    ("kAddrHybrid", 0x2100, 98, "hybrid work mode, self-use percentages"),
    ("kAddrBatteryCount", 0x209A, 1, "battery count (SolarTouch getBatteryNumber)"),
]

def main() -> int:
    out = Path(__file__).resolve().parents[1] / "src" / "sve_regs.h"
    lines = [
        "// AUTO-GENERATED by tools/gen_inverter_tables.py - do not edit by hand.",
        "// Provenance: SVE Tech app for most fields; SolarTouch 6.17.9 for 0x2016 SOH and local stats.",
        "// Regenerate with: python3 tools/gen_inverter_tables.py",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "namespace inverter {",
        "",
        "// Register block reads used by the BLE task.",
    ]
    for name, addr, words, comment in BLOCKS:
        lines.append(f"constexpr uint16_t {name} = 0x{addr:04X};  // {comment}")
        lines.append(f"constexpr uint16_t {name}Words = {words};")
    lines += [
        "",
        "// Individual registers (absolute Modbus addresses).",
    ]
    for name, addr, comment in REGS:
        lines.append(f"constexpr uint16_t kReg{name} = 0x{addr:04X};  // {comment}")
    lines += [
        "",
        "// Scaling factors used by the app decoders.",
        "constexpr float kVoltDiv = 10.0f;     // u16 /10 V",
        "constexpr float kCurrDiv = 100.0f;    // s16/s32 /100 A",
        "constexpr float kPowerDiv = 10.0f;    // u32/s32 /10 W",
        "constexpr float kFreqDiv = 100.0f;    // u16 /100 Hz",
        "constexpr float kEnergyDiv = 100.0f;  // u32 /100 kWh (battery/load/gen/grid energy)",
        "constexpr float kPvEnergyTodayDiv = 1000.0f;  // u32 Wh -> kWh (0x1027)",
        "constexpr uint16_t kPvStrideWords = 4;  // PV5..PV15 stride in MPPT_INFO_3",
        "constexpr uint8_t kGridPowerPhases = 3;",
        "constexpr uint8_t kGridVoltagePhases = 3;",
        "",
        "}  // namespace inverter",
        "",
    ]
    out.write_text("\n".join(lines))
    print(f"wrote {out} ({len(REGS)} registers, {len(BLOCKS)} blocks)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
