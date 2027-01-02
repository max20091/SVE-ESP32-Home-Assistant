# SVE/Senergytec inverter BLE Modbus register map

Revision 2027-01-02: SolarTouch 6.17.9 maps battery SOH to `0x2016` in the readable `0x2000` block (second battery `0x2216`). SVE Tech's `0x2291` `BATTERY_SOH__1` read returns Modbus exception `0x02` on HB-SVE 1P/6K Plus (DSP 340404). See "SolarTouch 6.17.9 local SOH mapping" at the end.

Revision 2027-01-02 (model name): a live HB-SVE 1P/6K Plus returned `HB-SVE 1P/6K Plu` in the 16-byte `0x1A00` field and `s` in `0x1B10` (`0x7300`). The firmware reads both and exposes the combined `HB-SVE 1P/6K Plus`.

Generated 2026-12-29 from static analysis of SVE Tech APK (React Native/Hermes v96). Companion machine-readable file: sve-registers.json.

## Source and provenance

- Decompiled bundle: the decompiled SVE Tech bundle (analysis workspace) (1,609,438 lines, 65,284,906 bytes).
- WARNING: there is a second copy of the BLE decoder after ~line 563000 (getInverterInfo at 569139, getNewInverterInfo at 576495, getParamterInfo at 598486). All line ranges below are from the FIRST copy.
- SolarTouch 6.17.9: `APK/SolarTouch_6.17.9_APKPure.apk` (`com.cloudinverter.e`), plain React Native bundle `assets/index.android.bundle` (11,591,957 bytes); used for the `0x2016`/`0x2216` SOH mapping.
- Cloud API module is separate at line 1363xxx+.
- Rows are proven by the app code unless marked scaling-ambiguous, unproven, or unused.

## Transport / framing

- BLE GATT: service FF10, write FF11, notify FF12; optional service F3C9 triggers MTU 256 on Android (449118-449142).
- Modbus RTU, slave 1. Read = FC03 [01 03 ah al wh wl crcL crcH]; response addr,func,bytecount,data[2N],crc(2); data starts at offset 3. CRC16-Modbus little-endian.
- Types big-endian: UINT/INT=1 word, UINT32/INT32=2 words, ASCII=byte slice with NUL stripped.
- Evidence: readDirective 490983, addCrc 490819, checkCrc 490757, parseReadResult 490246-490264, parseResult 490044-490242, BLE_DATA_TYPES 447051.

## 1. PV inputs

| PV | Voltage (u16 /10 V) | Current (s16 /100 A) | Power (u32 /10 W) |
|---|---|---|---|
| PV1 | 0x1010 | 0x1011 | 0x1012-0x1013 |
| PV2 | 0x1014 | 0x1015 | 0x1016-0x1017 |
| PV3 | 0x1018 | 0x1019 | 0x101A-0x101B |
| PV4 | 0x103E | 0x103F | 0x1040-0x1041 |
| PV5..PV15 | 0x1080+4k | 0x1081+4k | 0x1082+4k (2 words) |

k = PV-5 (0..10). Evidence: getParamterInfo MPPTInfo 547627-547805; getNewInverterInfo 518690-518760, 519584-519753; descriptor arrays 515013-515722 and 515738-515999.

## 2. Total solar power and PV energy

- Total solar power: 0x1048-0x1049 UINT32 /10 = W (CURRENT_POWER / POWER.DIAGRAM.SOLAR). getNewInverterInfo 518079, 519270-519294; getInverterInfo request 5.
- PV energy words: 0x1021, 0x1023, 0x1025, 0x1027 (four UINT32 from 0x1021, 8-word read). getNewInverterInfo uses 0x1021*1000 as total (so raw 0x1021 is kWh) and 0x1027 as today (raw Wh); getParamterInfo uses 0x1021 unscaled and 0x1023/1000 as today. Live validation on 2026-12-30: firmware reads 0x1021 as kWh and 0x1027 as Wh then divides by 1000 to kWh; firmware values matched the inverter's own totals (total 32 kWh, today 18.408 kWh).
- App fields pv1/pv2 are NOT MPPT inputs: pv2 = AC-coupled power (r64[2]=0x1503, r64[5]=0x1508, r64[8]=0x150D sum /10 on non-Eagle; 518476-518510), pv1 = 0x1048/10 - pv2 (519270-519294).

## 3. 0x1300 block decoding

getNewInverterInfo reads 126 words at 0x1300 (513654-513676), 69 descriptors (514050-514596). r4 = parsed array.

- gridpower = (|r4[0]|+|r4[1]|+|r4[2]|)/10 = (|0x1300|+|0x1302|+|0x1304|)/10 (518512-518526); may become r132 - generatorpower in balance mode (519216-519256).
- normalLoadpower = (|r4[5]|+|r4[6]|+|r4[7]|)/10 = (|0x130A|+|0x130C|+|0x130E|)/10 (518548-518565).
- backuppower = (|r4[44]|+|r4[48]|+|r4[51]|)/10 = (|0x1353|+|0x1359|+|0x135E|)/10 (518530-518547).
- smartpower = 3-element array: [0] = (|0x136D|+|0x1372|+|0x1377|)/10 when genMode==SMART_LOAD else 0; [1] = (|0x2524|+|0x2529|+|0x252E|)/10 if r6[11]==2 (port B type); [2] = (|0x2544|+|0x2549|+|0x254E|)/10 (518190-518328).
- generator: r87 = r4[57..68] = 0x136A..0x137D; getInverterInfo exposes generatorpower from GEN 0x136D block when GEN_MODE.GENERATOR (508091-508103, 510074-510077).
- Grid import/export total: 0x1306 / 0x1308 UINT32 (520208-520213); firmware decodes /100 = kWh (live 5.81 / 0.03 kWh on 2026-12-30). Grid today import/export: 0x1332 / 0x1334 (521034-521039); firmware /100 = kWh (live 5.20 / 0.02 kWh).
- Normal load today/total: 0x1336 / 0x1310 (520293-520298); firmware decodes both as /100 = kWh. Total was live-validated on 2026-12-31 (first live reading 49.48 kWh; exposed as `sensor.sve_load_energy_total`).
- Backup today/total: 0x1360 / 0x1362 x10 (520380-520385). SmartToday/SmartTotal are assigned from the same r81[10]/r81[11] (520800-520805) - likely app bug; SMART_LOAD_ENERGY=0x137A and GenToday/GenTotal use 0x137A/0x137C (520531-520536).
- Backup AC V/I/P/F 3 phases: 0x1350-0x135F. GEN/SmartLoad 3-phase V/I/P/F: 0x136A-0x1379.

### The six INT32 read at 0x1300 by getInverterFlow

getInverterFlow reads 12 words at 0x1300 (521249-521272), 6 descriptors INT32,INT32,INT32,UINT32,UINT32,INT32 all offset 4 bytes (522053-522101).

| Register | Type | Meaning |
|---|---|---|
| 0x1300-0x1301 | INT32 | grid phase A power |
| 0x1302-0x1303 | INT32 | grid phase B power |
| 0x1304-0x1305 | INT32 | grid phase C power |
| 0x1306-0x1307 | UINT32 | grid total import energy |
| 0x1308-0x1309 | UINT32 | grid total export energy |
| 0x130A-0x130B | INT32 | normal load phase A power |

Returned gridAndNormalLoadpower = [r3[0], r3[1], r3[2], "", r3[5]] = [0x1300,0x1302,0x1304,"",0x130A] (522161-522178); getHybflows sums elements 0..2 as grid power. 0x1306/0x1308 are skipped in the final array.

## 4. 0x2000 and 0x2100 blocks

| Register | Words | Type | Scale | Meaning |
|---|---|---|---|---|
| 0x2000 | 1 | u16 | 1 % | Battery SOC |
| 0x2001 | 1 | s16 | 1 degC? | Battery temperature word 1 |
| 0x2002 | 1 | u16 | 1 ? | Battery status word (BMS_STATUS_1 constant) |
| 0x2003 | 1 | u16 | 1 bitfield | BMS warning word 1 |
| 0x2004 | 1 | u16 | 1 bitfield | BMS warning word 2 |
| 0x2005 | 1 | u16 | 1 ? | (unused) 0x2000 idx5 |
| 0x2006 | 1 | u16 | 0.1 V | Battery voltage |
| 0x2007 | 2 | s32 | 0.01 A | Battery current |
| 0x2009 | 2 | s32 | 0.1 W | Battery power |
| 0x200B | 2 | u32 | 10 energy | Battery charge today |
| 0x200D | 2 | u32 | 10 energy | Battery charge total |
| 0x200F | 2 | u32 | 10 energy | Battery discharge today |
| 0x2011 | 2 | u32 | 10 energy | Battery discharge total |
| 0x2013 | 1 | u16 | 1 bitfield/error | BATTERY_ERROR_CODE |
| 0x2016 | 1 | u16 | 1 % | Battery SOH (SolarTouch 6.17.9; unused in SVE Tech; live-validated) |

Battery 2 mirror at 0x2200-0x2236 (55-word read; 517482-517856): SOC 0x2200, voltage 0x2206, current 0x2207, power 0x2209, charge/discharge energies 0x220B/0x220D/0x220F/0x2211, error 0x2213, SOH 0x2216 (SolarTouch 6.17.9; not live-verified), temp 0x221B.

getInverterFlow reads 0x2013 (1 word) as the fourth warning-code word. getNewInverterInfo warningCode order = 0x101F,0x101E,0x1020,0x2013,0x2213,0x2027; bmswarningCode = 0x2003,0x2004,0x2203,0x2204 (518843-518966).

0x2100 block (98-word read at 0x2100, parse 516406-517163): work mode 0x2100, battery type 0x2110, grid charge enable 0x2115, max grid charge power 0x2116, SOC grid charge end 0x2117, max charge/discharge power 0x2118/0x211A, SOC end 0x2119/0x211B, GEN type 0x2122, capacity mode 0x2124, parallel mode 0x2143, time control 0x214A, support three-phase 0x214E, self-consumption 0x2160, self-sufficiency 0x2161. Full list in the register table and JSON.
WORK_MODE_LIST (447115): 0 SELF_USED, 1 FEED_TO_GRID, 2 TIME_BASED_CONTROL, 3 BACKUP_CHARGE, 4 BATTERY_DISCHARGE, 5 BACKUP_LOAD.

## 5. 0x1A00 base info

getBaseInfo reads 0x1A00 for 48 words (506538-506640), 11 descriptors (506618-506636). Layout: 0x1A00 modelName ASCII16, 0x1A08 itemNumber ASCII16, 0x1A10 serialNo ASCII16, 0x1A18 u16 modbusVer, 0x1A19 ASCII6 firmVer, 0x1A1C ASCII6 firmVerMaster (M_DSP_NUMBER), 0x1A1F ASCII8 firmVerMasterPart, 0x1A23 ASCII6 firmVerMasterBuildDate, 0x1A26 ASCII6 firmVerSlave (S_DSP_NUMBER), 0x1A29 ASCII8 firmVerSlavePart, 0x1A2D ASCII6 firmVerSlaveBuildDate.

Also: 0x1B10 MODEL_NAME_2 24 words = 3 x 16-byte ASCII (getInverterInfo request 1, parse 508495-508511); 0x1A3B PV_ACCOUNT; 0x1A48 AC_ACCOUNT; 0x1A57 HYB_PLATPRODUCT; 0x1A5A PRODCUTION_TYPE; 0x1A5B HYB_PCBAPRODUCT; 0x1A60 CSB_NUMBER 3 words ASCII; 0x1A6E DCDC_VER; 0x1A6F DCDC_NUMBER; 0x1A79 AFCI_NUMBER; 0x2091 BMS_VERSION.

Live read (2027-01-02): `0x1A00`..`0x1A0F` = `HB-SVE 1P/6K Plu` (16 bytes, no NUL), `0x1B10` = `s` followed by zeros. The full model name is the concatenation. The firmware appends `MODEL_NAME_2` only when `MODEL_NAME_1` fills all 16 bytes, and repeated reads do not duplicate the suffix.
getModbusVer (490704-490753): if v<1000 -> round(v/256) + "." + (v%256), each zero padded to 2; else decimal string split 2+2 with a dot.

## 6. Status/fault bits

- 0x104A WORK_MODE / HybStatus (UINT16): status bitfield (see JSON status_bits and below), passed to getInverterStatus(ProductType, 0x104A, 0x101D) at 520832-520835.
- 0x101D WORK_MODE_FOR_INVERTER (UINT16).
- Error words: 0x101E, 0x101F, 0x1020; battery error 0x2013; battery warning 0x2027; battery2 error 0x2213; BMS warnings 0x2003/0x2004/0x2203/0x2204.
- Warning encoding: 16-bit word -> int2binaryStr(w,16) -> chars reversed -> joined; chunks concatenated. getInverterFlow order: 0x101F,0x101E,0x1020,0x2013. NewInfo order: 0x101F,0x101E,0x1020,0x2013,0x2213,0x2027.
- ERRORCODE table exists at 447151 but has no static reference in the bundle (UI probably maps bits dynamically); table is embedded in the JSON.
- 0x104A bit layout (proven parts): bits 2..0 INVERTER state (0 POWER_ON,1 STAND_BY,2 RESERVED,3 GRID_ON,4 GRID_OFF,5 FAULT_MODE); bit 3 BACKUP; bits 5..4 BATTERY (0 NONE,1 FROM_INVERTER,2 TO_INVERTER,3 FULL); bits 11..9 GEN (0 NONE_1,1 GENERATOR,2 SMART_LOAD,3 INVERTER,4 NONE_2,5 GENERATE_TO_INVERTER,6 INVERT_TO_SMART_LOAD,7 SECONDARY_INVERTER_TO_INVERTER); bit 12 MPPT (0 PV_TO_INVERTER,1 NONE); bit 13 GRID (0 WORKING,1 NONE). getHybflows uses int2binaryStr(w,16) MSB-first substring indices; bit weight = 2^(15-index).

## 7. Recommended FC03 read batches (max 125 words/read, slave 1)

| # | Start | Words | End | Covers |
|---|---|---|---|---|
| 1 | 0x1010 | 59 | 0x104A | PV1-3 0x1010-0x101A, inverter temperature 0x101C, work_mode_for_inverter 0x101D, error words 0x101E-0x1020, energy words 0x1021-0x1027, PV4 0x103E-0x1041, total solar 0x1048, WORK_MODE 0x104A |
| 2 | 0x1050 | 40 | 0x1077 | 20 strings V/I |
| 3 | 0x1080 | 44 | 0x10AB | PV5..PV15 |
| 4 | 0x1300 | 100 | 0x1363 | grid/load/backup powers, voltages, currents, frequencies, energies, apparent powers |
| 5 | 0x136A | 20 | 0x137D | GEN/SmartLoad 3-phase V/I/P/F and today/total energy |
| 6 | 0x2000 | 55 | 0x2036 | SOC, SOH 0x2016, temp, voltage, current, power, charge/discharge energies, error/warning words |
| 7 | 0x2100 | 98 | 0x2161 | work mode, time-control slots, battery settings, grid-charge enable, gen/smartload settings, percentages |
| 8 | 0x2200 | 55 | 0x2236 | second battery mirror |
| 9 | 0x1A00 | 48 | 0x1A2F | model, item number, serial, modbus/DSP versions/build dates |
| 10 | 0x1500 | 22 | 0x1515 | ACCOUPLE block |
| 11 | 0x2500 | 80 | 0x254F | ports A/B/C |
| 12 | 0x1396 | 4 | 0x1399 | 2 x UINT32 |
| 13 | 0x5101 | 1 | 0x5101 | standard code |
| 14 | 0x2700 | 30 | 0x271D | 15 x UINT32 |

Minimum poll set for a read-only dashboard (2-PV): 0x1010 x59, 0x1300 x100, 0x2000 x55, 0x2100 x98. 0x1010 x59 is still the best single read because it also carries 0x101C inverter temperature, 0x1048 total solar, 0x104A work mode, 0x101D, and error words 0x101E-0x1020.

## 8. Cloud path

Cloud status/info calls use a fixed ModbusArr: ["1A18","1A44","1A45","1A46","1A4E","214C","2143"] (1363627, 1364190, 1364255). 0x214C = TIME_CONTROL_CONTROL, 0x2143 = PARALLEL_MODE, 0x1A18 = MODBUS_VERSION. It does NOT poll PV/battery settings. getDeviceShadow_v2 builds ModbusArr dynamically from descriptor lists (address+length expanded to uppercase hex) at 1365760-1365837 and sends ModbusArr/defaultValueArr (1365869-1366013). No network calls were made.

## Ambiguities / caveats

- Energy scaling was initially inconsistent between app decoders: getNewInverterInfo multiplies registers by 10, getParamterInfo divides the same fields by 100 (or 1000 for 0x1023). Live validation on 2026-12-30 established the firmware scaling: 0x1021 is kWh, 0x1027 is raw Wh (/1000 = kWh), and grid/load/battery energy registers 0x1306, 0x1308, 0x1332, 0x1334, 0x1336, 0x200B and 0x200F are /100 kWh. Normal-load total 0x1310 was live-validated as /100 kWh on 2026-12-31. Other energy registers (0x1023, generator/AC-coupled etc.) remain scaling-ambiguous.
- Several 0x1300/0x2000 block fields are parsed but never used by the app field builder; marked unused and semantics not proven.
- 0x1346-0x134B is 12 bytes ASCII inside the 0x1300 block but is never read by the decoder; purpose unknown.
- getNewInverterInfo app fields pv1/pv2 are NOT PV1/PV2 MPPT inputs: pv2 is AC-coupled power (derived from r64[2]=0x1503, r64[5]=0x1508, r64[8]=0x150D on non-Eagle platforms), pv1 = total solar 0x1048/10 - pv2.
- 0x2001 vs 0x201B battery temperature selection depends on battery brand with convoluted branch logic; 0x201B is what getParamterInfo exposes as BatteryTemperature.
- Cloud path only polls 0x1A18,0x1A44,0x1A45,0x1A46,0x1A4E,0x214C,0x2143 for status/info; getDeviceShadow_v2 is dynamic.
- getInverterInfo old path requests 0x1A18 17 words and treats its 6-byte ASCII chunks as modbus/dsp/slaveDsp strings, while getBaseInfo 0x1A00 48-word read gives the clean model/serial/version layout; both agree on 0x1A18 modbus version.
- getParamterInfo MPPT_INFO_3 read is 44 words (confirmed 545123-545125), same as getNewInverterInfo; working notes said 22 words.

## Full register table

| Address | Words | Type | Scale | Unit | Name | App field / use | Confidence | Evidence |
|---|---|---|---|---|---|---|---|---|
| 0x1010 | 1 | u16 | 0.1 | V | PV1 voltage | MPPTInfo[0].Voltage | proven | getParamterInfo 547627-547661; getNewInverterInfo 519584-519616 |
| 0x1011 | 1 | s16 | 0.01 | A | PV1 current | MPPTInfo[0].Current | proven | getParamterInfo 547627-547661; getNewInverterInfo 519587-519615 |
| 0x1012 | 2 | u32 | 0.1 | W | PV1 power | MPPTInfo[0].Power | proven | getParamterInfo 547627-547661; getNewInverterInfo 519589-519615 |
| 0x1014 | 1 | u16 | 0.1 | V | PV2 voltage | MPPTInfo[1].Voltage | proven | getParamterInfo 547627-547661; getNewInverterInfo 519584-519616 |
| 0x1015 | 1 | s16 | 0.01 | A | PV2 current | MPPTInfo[1].Current | proven | getParamterInfo 547627-547661; getNewInverterInfo 519587-519615 |
| 0x1016 | 2 | u32 | 0.1 | W | PV2 power | MPPTInfo[1].Power | proven | getParamterInfo 547627-547661; getNewInverterInfo 519589-519615 |
| 0x1018 | 1 | u16 | 0.1 | V | PV3 voltage | MPPTInfo[2].Voltage | proven | getParamterInfo 547627-547661; getNewInverterInfo 519584-519616 |
| 0x1019 | 1 | s16 | 0.01 | A | PV3 current | MPPTInfo[2].Current | proven | getParamterInfo 547627-547661; getNewInverterInfo 519587-519615 |
| 0x101A | 2 | u32 | 0.1 | W | PV3 power | MPPTInfo[2].Power | proven | getParamterInfo 547627-547661; getNewInverterInfo 519589-519615 |
| 0x103E | 1 | u16 | 0.1 | V | PV4 voltage | MPPTInfo[3].Voltage | proven | getParamterInfo 547662-547672; getNewInverterInfo 519617-519627 |
| 0x103F | 1 | s16 | 0.01 | A | PV4 current | MPPTInfo[3].Current | proven | getParamterInfo 547662-547672; getNewInverterInfo 519620-519624 |
| 0x1040 | 2 | u32 | 0.1 | W | PV4 power | MPPTInfo[3].Power | proven | getParamterInfo 547662-547672; getNewInverterInfo 519624-519627 |
| 0x1080 | 1 | u16 | 0.1 | V | PV5 voltage | MPPTInfo[4].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x1081 | 1 | s16 | 0.01 | A | PV5 current | MPPTInfo[4].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x1082 | 2 | u32 | 0.1 | W | PV5 power | MPPTInfo[4].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x1084 | 1 | u16 | 0.1 | V | PV6 voltage | MPPTInfo[5].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x1085 | 1 | s16 | 0.01 | A | PV6 current | MPPTInfo[5].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x1086 | 2 | u32 | 0.1 | W | PV6 power | MPPTInfo[5].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x1088 | 1 | u16 | 0.1 | V | PV7 voltage | MPPTInfo[6].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x1089 | 1 | s16 | 0.01 | A | PV7 current | MPPTInfo[6].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x108A | 2 | u32 | 0.1 | W | PV7 power | MPPTInfo[6].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x108C | 1 | u16 | 0.1 | V | PV8 voltage | MPPTInfo[7].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x108D | 1 | s16 | 0.01 | A | PV8 current | MPPTInfo[7].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x108E | 2 | u32 | 0.1 | W | PV8 power | MPPTInfo[7].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x1090 | 1 | u16 | 0.1 | V | PV9 voltage | MPPTInfo[8].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x1091 | 1 | s16 | 0.01 | A | PV9 current | MPPTInfo[8].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x1092 | 2 | u32 | 0.1 | W | PV9 power | MPPTInfo[8].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x1094 | 1 | u16 | 0.1 | V | PV10 voltage | MPPTInfo[9].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x1095 | 1 | s16 | 0.01 | A | PV10 current | MPPTInfo[9].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x1096 | 2 | u32 | 0.1 | W | PV10 power | MPPTInfo[9].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x1098 | 1 | u16 | 0.1 | V | PV11 voltage | MPPTInfo[10].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x1099 | 1 | s16 | 0.01 | A | PV11 current | MPPTInfo[10].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x109A | 2 | u32 | 0.1 | W | PV11 power | MPPTInfo[10].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x109C | 1 | u16 | 0.1 | V | PV12 voltage | MPPTInfo[11].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x109D | 1 | s16 | 0.01 | A | PV12 current | MPPTInfo[11].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x109E | 2 | u32 | 0.1 | W | PV12 power | MPPTInfo[11].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x10A0 | 1 | u16 | 0.1 | V | PV13 voltage | MPPTInfo[12].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x10A1 | 1 | s16 | 0.01 | A | PV13 current | MPPTInfo[12].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x10A2 | 2 | u32 | 0.1 | W | PV13 power | MPPTInfo[12].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x10A4 | 1 | u16 | 0.1 | V | PV14 voltage | MPPTInfo[13].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x10A5 | 1 | s16 | 0.01 | A | PV14 current | MPPTInfo[13].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x10A6 | 2 | u32 | 0.1 | W | PV14 power | MPPTInfo[13].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x10A8 | 1 | u16 | 0.1 | V | PV15 voltage | MPPTInfo[14].Voltage | proven | getParamterInfo 547673-547804; getNewInverterInfo 519628-519753 |
| 0x10A9 | 1 | s16 | 0.01 | A | PV15 current | MPPTInfo[14].Current | proven | getParamterInfo 547673-547804; getNewInverterInfo 519640-519753 |
| 0x10AA | 2 | u32 | 0.1 | W | PV15 power | MPPTInfo[14].Power | proven | getParamterInfo 547673-547804; getNewInverterInfo 519635-519753 |
| 0x101C | 1 | s16 | 1 | °C | BasicTemperature (inverter temperature) | InverterStatus.BasicTemperature | live-validated | getNewInverterInfo 518696-518716,520001-520008 (r77[9], -30 sentinel); field 9 descriptor 515079-515086; live 55 °C 2026-12-31 |
| 0x101D | 1 | u16 | 1 | code | WORK_MODE_FOR_INVERTER | getInverterStatus arg | proven | getInverterInfo request 3 (507810); getInverterStatus 507088-507147 |
| 0x101E | 1 | u16 | 1 | bitfield | Error/warning word 1 | warningCode chunk 2 | proven | getInverterFlow 522109-522160 (r4[11]); getNewInverterInfo 518855-518863 (r77[11]) |
| 0x101F | 1 | u16 | 1 | bitfield | Error/warning word 2 | warningCode chunk 1 | proven | getInverterFlow 522109-522160 (r4[12]); getNewInverterInfo 518843-518851 (r77[12]) |
| 0x1020 | 1 | u16 | 1 | bitfield | Error/warning word 3 | warningCode chunk 3 | proven | getInverterFlow 522126-522160 (r4[13]); getNewInverterInfo 518868-518876 (r77[13]) |
| 0x1021 | 2 | u32 | 1 | kWh | Total PV energy | BasicE_Total (solar component) | live-validated | getNewInverterInfo 518166-518172,519940-519945; getParamterInfo 547980 |
| 0x1023 | 2 | u32 | 0.001 | kWh? | PV energy word 2 | BasicE_Today in getParamterInfo | scaling-ambiguous | getParamterInfo 547981-547984 |
| 0x1025 | 2 | u32 | 10 | ? | PV energy word 3 | (old path r40[2]) | unused/ambiguous | getInverterInfo 510126-510130 |
| 0x1027 | 2 | u32 | 0.001 | kWh | PV today energy (raw Wh; /1000 = kWh) | BasicE_Today (solar component) | live-validated | getNewInverterInfo 518157-518158,519953-519963; getInverterInfo request 26 SOLAR |
| 0x1037 | 2 | s32 | 0.1 | W | CURRENT_POWER_FOR_INVERTER | power for production type 0 | proven | getInverterInfo request 6 (507869); 510096-510100 |
| 0x103B | 2 | s32 | 0.1 | W | PEAK_POWER | BasicPeakPower | proven | getParamterInfo request 7 (0x103B 2 words); 547977-547978 |
| 0x1048 | 2 | u32 | 0.1 | W | Total solar power | CURRENT_POWER / InverterStatus power, solar | proven | getNewInverterInfo 518079 (r77[42]), 519270-519294; getInverterInfo 510090-510116 |
| 0x104A | 1 | u16 | 1 | bitfield/status | WORK_MODE (HybStatus) | HybStatus / getInverterStatus input | proven | getInverterFlow 522172-522176 (r4[43]); getNewInverterInfo 518031 (r77[43]); getInverterInfo request 2 |
| 0x1050 | 40 | u16/s16 pairs | 0.1,0.01 | V,A | String diagnostic info (20 strings x V/I) | StringInfo | proven | getNewInverterInfo 518710-518714,519754-519919; ADDRESS STRING_INFO=0x1050 |
| 0x1300 | 2 | s32 | 0.1 | W | Grid power phase A | GridInfo[0].Power | proven | getNewInverterInfo 514050 idx0; 518512-518526,520009-520115; getInverterFlow 522053-522101 |
| 0x1302 | 2 | s32 | 0.1 | W | Grid power phase B | GridInfo[1].Power | proven | getNewInverterInfo 514050 idx1; 520045-520079 |
| 0x1304 | 2 | s32 | 0.1 | W | Grid power phase C | GridInfo[2].Power | proven | getNewInverterInfo 514050 idx2; 520080-520114 |
| 0x1306 | 2 | u32 | 0.01 | kWh | Grid total import energy | GridTotalImportEnergy | live-validated | getNewInverterInfo 514050 idx3; 520208-520210 |
| 0x1308 | 2 | u32 | 0.01 | kWh | Grid total export energy | GridTotalExportEnergy | live-validated | getNewInverterInfo 514050 idx4; 520211-520213 |
| 0x130A | 2 | s32 | 0.1 | W | Normal load power phase A | NormalLoadInfo[0].Power | proven | getNewInverterInfo 514050 idx5; 520220-520232; getInverterFlow 522161-522178 |
| 0x130C | 2 | s32 | 0.1 | W | Normal load power phase B | NormalLoadInfo[1].Power | proven | getNewInverterInfo 514050 idx6; 520233-520248 |
| 0x130E | 2 | s32 | 0.1 | W | Normal load power phase C | NormalLoadInfo[2].Power | proven | getNewInverterInfo 514050 idx7; 520249-520262 |
| 0x1310 | 2 | u32 | 0.01 | kWh | Normal load total energy | NormalLoadTotalEnergy | live-validated | getNewInverterInfo 514050 idx8; 520296-520298; live 49.48 kWh 2026-12-31 |
| 0x1312 | 2 | u32 | 10 | energy? | (unused) 0x1300 idx9 | (parsed only) | unused | getNewInverterInfo 514050 idx9 |
| 0x1314 | 2 | u32 | 10 | energy? | (unused) 0x1300 idx10 | (parsed only) | unused | getNewInverterInfo 514050 idx10 |
| 0x1316 | 2 | u32 | 10 | energy? | (unused) 0x1300 idx11 | (parsed only) | unused | getNewInverterInfo 514050 idx11 |
| 0x1318 | 2 | u32 | 10 | energy? | (unused) 0x1300 idx12 | (parsed only) | unused | getNewInverterInfo 514050 idx12 |
| 0x131A | 1 | u16 | 0.1 | V | Grid voltage phase A | GridInfo[0].Voltage | proven | getNewInverterInfo 514050 idx13; 520009-520012 |
| 0x131B | 1 | u16 | 0.1 | V | Grid voltage phase B | GridInfo[1].Voltage | proven | getNewInverterInfo 514050 idx14; 520045-520048 |
| 0x131C | 1 | u16 | 0.1 | V | Grid voltage phase C | GridInfo[2].Voltage | proven | getNewInverterInfo 514050 idx15; 520080-520082 |
| 0x131D | 2 | s32 | 0.01 | A | Grid current phase A | GridInfo[0].Current | proven | getNewInverterInfo 514050 idx16; 520013-520015 |
| 0x131F | 2 | s32 | 0.01 | A | Grid current phase B | GridInfo[1].Current | proven | getNewInverterInfo 514050 idx17; 520049-520051 |
| 0x1321 | 2 | s32 | 0.01 | A | Grid current phase C | GridInfo[2].Current | proven | getNewInverterInfo 514050 idx18; 520083-520086 |
| 0x1323 | 1 | u16 | 0.1 | V | Normal load voltage phase A | NormalLoadInfo[0].Voltage | proven | getNewInverterInfo 514050 idx19; 520221-520223 |
| 0x1324 | 1 | u16 | 0.1 | V | Normal load voltage phase B | NormalLoadInfo[1].Voltage | proven | getNewInverterInfo 514050 idx20; 520236-520238 |
| 0x1325 | 1 | u16 | 0.1 | V | Normal load voltage phase C | NormalLoadInfo[2].Voltage | proven | getNewInverterInfo 514050 idx21; 520250-520252 |
| 0x1326 | 2 | s32 | 0.01 | A | Normal load current phase A | NormalLoadInfo[0].Current | proven | getNewInverterInfo 514050 idx22; 520224-520226 |
| 0x1328 | 2 | s32 | 0.01 | A | Normal load current phase B | NormalLoadInfo[1].Current | proven | getNewInverterInfo 514050 idx23; 520239-520241 |
| 0x132A | 2 | s32 | 0.01 | A | Normal load current phase C | NormalLoadInfo[2].Current | proven | getNewInverterInfo 514050 idx24; 520253-520255 |
| 0x132C | 2 | s32 | 0.1 | ? | (unused) 0x1300 idx25 | (parsed only) | unused | getNewInverterInfo 514050 idx25 |
| 0x132E | 2 | s32 | 0.1 | ? | (unused) 0x1300 idx26 | (parsed only) | unused | getNewInverterInfo 514050 idx26 |
| 0x1330 | 2 | s32 | 0.1 | ? | (unused) 0x1300 idx27 | (parsed only) | unused | getNewInverterInfo 514050 idx27 |
| 0x1332 | 2 | u32 | 0.01 | kWh | Grid today import energy | GridTodayImportEnergy | live-validated | getNewInverterInfo 521034-521036 (r4[28]) |
| 0x1334 | 2 | u32 | 0.01 | kWh | Grid today export energy | GridTodayExportEnergy | live-validated | getNewInverterInfo 521037-521039 (r4[29]); getInverterInfo request 15 CLIENT_HOME_DAILY.GRID |
| 0x1336 | 2 | u32 | 0.01 | kWh | Normal load today energy | NormalLoadTodayEnergy; also part of home | live-validated | getNewInverterInfo 520293-520295, 518132-518133 |
| 0x1338 | 1 | u16 | 0.01 | Hz | Grid frequency | GridInfo[*].Frequency | proven | getNewInverterInfo 514050 idx31; 520040-520042,520230-520231 |
| 0x1339 | 1 | u16 | 0.01 | Hz | Normal load frequency | NormalLoadInfo[*].Frequency | proven | getNewInverterInfo 514050 idx32; 520231-520232,520245-520247 |
| 0x133A | 2 | u32 | 10 | ? | (unused) 0x1300 idx33 | (parsed only) | unused | getNewInverterInfo 514050 idx33 |
| 0x133C | 2 | u32 | 10 | ? | (unused) 0x1300 idx34 | (parsed only) | unused | getNewInverterInfo 514050 idx34 |
| 0x133E | 2 | u32 | 10 | ? | (unused) 0x1300 idx35 | (parsed only) | unused | getNewInverterInfo 514050 idx35 |
| 0x1340 | 2 | u32 | 10 | ? | (unused) 0x1300 idx36 | (parsed only) | unused | getNewInverterInfo 514050 idx36 |
| 0x1342 | 2 | u32 | 10 | ? | (unused) 0x1300 idx37 | (parsed only) | unused | getNewInverterInfo 514050 idx37 |
| 0x1344 | 2 | u32 | 10 | ? | (unused) 0x1300 idx38 | (parsed only) | unused | getNewInverterInfo 514050 idx38 |
| 0x1346 | 6 | ASCII | 1 | text | 12-byte ASCII (serial/identifier?) | (parsed only) | unproven | getNewInverterInfo 514050 idx39 (offset 12B) |
| 0x134C | 2 | s32 | 0.1 | VA | Smart load apparent power | SmartLoadApperent | proven | getNewInverterInfo 518802 (r4[40]); 520456-520457 |
| 0x134E | 2 | s32 | 0.1 | VA | Backup load apparent power | BackUpLoadApperent | proven | getNewInverterInfo 518801 (r4[41]); 520305-520306 |
| 0x1350 | 1 | u16 | 0.1 | V | Backup load voltage A | BackUpLoadInfo[0].Voltage | proven | getNewInverterInfo 520307-520310 |
| 0x1351 | 2 | s32 | 0.01 | A | Backup load current A | BackUpLoadInfo[0].Current | proven | getNewInverterInfo 520311-520313 |
| 0x1353 | 2 | s32 | 0.1 | W | Backup load power A | BackUpLoadInfo[0].Power; sum into backuppower | proven | getNewInverterInfo 520314-520316, 518530-518547 |
| 0x1355 | 1 | u16 | 0.01 | Hz | Backup load frequency | BackUpLoadInfo[*].Frequency | proven | getNewInverterInfo 520317-520319 |
| 0x1356 | 1 | u16 | 0.1 | V | Backup load voltage B | BackUpLoadInfo[1].Voltage | proven | getNewInverterInfo 520323-520325 |
| 0x1357 | 2 | s32 | 0.01 | A | Backup load current B | BackUpLoadInfo[1].Current | proven | getNewInverterInfo 520326-520328 |
| 0x1359 | 2 | s32 | 0.1 | W | Backup load power B | BackUpLoadInfo[1].Power | proven | getNewInverterInfo 520329-520331 |
| 0x135B | 1 | u16 | 0.1 | V | Backup load voltage C | BackUpLoadInfo[2].Voltage | proven | getNewInverterInfo 520336-520338 |
| 0x135C | 2 | s32 | 0.01 | A | Backup load current C | BackUpLoadInfo[2].Current | proven | getNewInverterInfo 520339-520341 |
| 0x135E | 2 | s32 | 0.1 | W | Backup load power C | BackUpLoadInfo[2].Power | proven | getNewInverterInfo 520342-520344 |
| 0x1360 | 2 | u32 | 10 | energy | Backup load today energy | BackUpLoadTodayEnergy (app also assigns SmartToday) | scaling-ambiguous | getNewInverterInfo 520380-520382, 520800-520802 |
| 0x1362 | 2 | u32 | 10 | energy | Backup load total energy | BackUpLoadTotalEnergy (app also assigns SmartTotal) | scaling-ambiguous | getNewInverterInfo 520383-520385, 520803-520805 |
| 0x1364 | 2 | s32 | 0.1 | ? | (unused) 0x1300 idx54 | (parsed only) | unused | getNewInverterInfo 514050 idx54 |
| 0x1366 | 2 | u32 | 10 | ? | (unused) 0x1300 idx55 | (parsed only) | unused | getNewInverterInfo 514050 idx55 |
| 0x1368 | 2 | u32 | 10 | ? | (unused) 0x1300 idx56 | (parsed only) | unused | getNewInverterInfo 514050 idx56 |
| 0x136A | 1 | u16 | 0.1 | V | GEN/SmartLoad voltage A | GenInfo[0].Voltage / SmartLoadPortAInfo[0].Voltage | proven | getNewInverterInfo 518761-518783; 520458-520501, 520674-520729 |
| 0x136B | 2 | s32 | 0.01 | A | GEN/SmartLoad current A | GenInfo[0].Current | proven | getNewInverterInfo 520462-520464 |
| 0x136D | 2 | s32 | 0.1 | W | GEN/SmartLoad power A | GenInfo[0].Power; getInverterInfo generatorpower | proven | getNewInverterInfo 520465-520467; getInverterInfo 508091-508103 |
| 0x136F | 1 | u16 | 0.01 | Hz | GEN/SmartLoad frequency | GenInfo[*].Frequency | proven | getNewInverterInfo 520468-520470 |
| 0x1370 | 2 | s32 | 0.1 | V | GEN/SmartLoad voltage B | GenInfo[1].Voltage | proven | getNewInverterInfo 520474-520476 |
| 0x1372 | 2 | s32 | 0.01 | A | GEN/SmartLoad current B | GenInfo[1].Current | proven | getNewInverterInfo 520477-520479 |
| 0x1374 | 1 | u16 | 0.1 | W | GEN/SmartLoad power B | GenInfo[1].Power | proven | getNewInverterInfo 520480-520482 |
| 0x1375 | 2 | s32 | 0.1 | V | GEN/SmartLoad voltage C | GenInfo[2].Voltage | proven | getNewInverterInfo 520488-520490 |
| 0x1377 | 2 | s32 | 0.01 | A | GEN/SmartLoad current C | GenInfo[2].Current | proven | getNewInverterInfo 520491-520493 |
| 0x1379 | 1 | u16 | 0.1 | W | GEN/SmartLoad power C | GenInfo[2].Power | proven | getNewInverterInfo 520494-520496 |
| 0x137A | 2 | u32 | 10 | energy | GEN/SmartLoad today energy | GenToday; ADDRESS SMART_LOAD_ENERGY=0x137A | scaling-ambiguous | getNewInverterInfo 520531-520533 |
| 0x137C | 2 | u32 | 10 | energy | GEN/SmartLoad total energy | GenTotal | scaling-ambiguous | getNewInverterInfo 520534-520536 |
| 0x2000 | 1 | u16 | 1 | % | Battery SOC | InverterStatus.BatterySoc; batteryinfo.soc | proven | getNewInverterInfo 516016 idx0; 520392-520393; getInverterInfo 519969; getParamterInfo 548139-548140 |
| 0x2001 | 1 | s16 | 1 | degC? | Battery temperature word 1 | battery temp candidate (brand dependent) | unproven | getNewInverterInfo 518785-518799,520392-520419 |
| 0x2002 | 1 | u16 | 1 | ? | Battery status word (BMS_STATUS_1 constant) | (not read by new decoder) | unproven | getNewInverterInfo 516016 idx2; ADDRESS BMS_STATUS_1=0x2002 |
| 0x2003 | 1 | u16 | 1 | bitfield | BMS warning word 1 | bmswarningCode chunk 1 | proven | getNewInverterInfo 518920-518927 (r61[3]) |
| 0x2004 | 1 | u16 | 1 | bitfield | BMS warning word 2 | bmswarningCode chunk 2 | proven | getNewInverterInfo 518932-518940 (r61[4]) |
| 0x2005 | 1 | u16 | 1 | ? | (unused) 0x2000 idx5 | (parsed only) | unused | getNewInverterInfo 516016 idx5 |
| 0x2006 | 1 | u16 | 0.1 | V | Battery voltage | InverterStatus.BatteryVoltage | proven | getNewInverterInfo 520420-520422 (r99[3]=r61[6]) |
| 0x2007 | 2 | s32 | 0.01 | A | Battery current | InverterStatus.BatteryCurrent | proven | getNewInverterInfo 520423-520425 (r99[4]=r61[7]) |
| 0x2009 | 2 | s32 | 0.1 | W | Battery power | InverterStatus.BatteryPower; batteryinfo.power; batteryP | proven | getNewInverterInfo 520426-520428; getInverterInfo 509959-509968 |
| 0x200B | 2 | u32 | 0.01 | kWh | Battery charge today | InverterStatus.BatteryChargeToday | live-validated | getNewInverterInfo 520432-520434 |
| 0x200D | 2 | u32 | 10 | energy | Battery charge total | InverterStatus.BatteryChargeTotal | scaling-ambiguous | getNewInverterInfo 520435-520437 |
| 0x200F | 2 | u32 | 0.01 | kWh | Battery discharge today | InverterStatus.BatteryDisChargeToday | live-validated | getNewInverterInfo 520438-520440 |
| 0x2011 | 2 | u32 | 10 | energy | Battery discharge total | InverterStatus.BatteryDisChargeTotal | scaling-ambiguous | getNewInverterInfo 520441-520443 |
| 0x2013 | 1 | u16 | 1 | bitfield/error | BATTERY_ERROR_CODE | battery error; warningCode chunk 4 in getInverterFlow | proven | getInverterFlow 521234-522160; getNewInverterInfo 518881-518889; ADDRESS BATTERY_ERROR_CODE=0x2013 |
| 0x2014 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2015 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2016 | 1 | u16 | 1 | % | Battery SOH (SolarTouch 6.17.9; unused in SVE Tech) | SolarTouch batterySOH = T[147] | live-validated | SolarTouch bundle 7,982,865 (base 8192 / 0x2000, target 8214 / 0x2016), assigned at 7,995,724; live 100% on HB-SVE 1P/6K Plus DSP 340404; SVE Tech getNewInverterInfo 516016 leaves it unused |
| 0x2017 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2018 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2019 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x201A | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x201B | 1 | s16 | 1 | degC | Battery temperature word 2 (BATTERY_TEMPTER) | InverterStatus.BatteryTemperature (getParamterInfo) | proven | getParamterInfo 547296 (BATTERY_TEMPTER 0x201B),548141; getNewInverterInfo 518785-518799 (r61[21]) |
| 0x201C | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x201D | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x201E | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x201F | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2020 | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2021 | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2022 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2023 | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2024 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2025 | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2026 | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2027 | 1 | u16 | 1 | bitfield | Battery warning word | warningCode chunk 6 | proven | getNewInverterInfo 518908-518916 (r61[37]) |
| 0x2028 | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2029 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x202A | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x202B | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x202C | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x202D | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x202E | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x202F | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2030 | 1 | s16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2031 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 |
| 0x2032 | 2 | u32 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 idx44 |
| 0x2034 | 2 | u32 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 idx45 |
| 0x2036 | 1 | u16 | 1 | ? | (battery block unused) | (parsed only) | unused | getNewInverterInfo 516016 idx46 |
| 0x2200 | 1 | u16 | 1 | % | Battery 2 SOC | batteryinfo2.soc | proven | getNewInverterInfo 518350-518351,517482 idx0 |
| 0x2201 | 1 | s16 | 1 | degC? | Battery 2 temperature word | (mirror of 0x2001) | unproven | getNewInverterInfo 517482 idx1 |
| 0x2203 | 1 | u16 | 1 | bitfield | Battery 2 BMS warning word 1 | bmswarningCode chunk 3 | proven | getNewInverterInfo 518945-518953 (r43[3]) |
| 0x2204 | 1 | u16 | 1 | bitfield | Battery 2 BMS warning word 2 | bmswarningCode chunk 4 | proven | getNewInverterInfo 518958-518966 (r43[4]) |
| 0x2206 | 1 | u16 | 0.1 | V | Battery 2 voltage | (mirror of 0x2006) | proven | getNewInverterInfo 517482 idx6 |
| 0x2207 | 2 | s32 | 0.01 | A | Battery 2 current | (mirror of 0x2007) | proven | getNewInverterInfo 517482 idx7 |
| 0x2209 | 2 | s32 | 0.1 | W | Battery 2 power | batteryinfo2.power | proven | getNewInverterInfo 518331-518332,518349 |
| 0x220B | 2 | u32 | 10 | energy | Battery 2 charge today | battery2chargeIntoday | scaling-ambiguous | getNewInverterInfo 521022-521024 |
| 0x220D | 2 | u32 | 10 | energy | Battery 2 charge total | battery2chargeIntotal | scaling-ambiguous | getNewInverterInfo 521025-521027 |
| 0x220F | 2 | u32 | 10 | energy | Battery 2 discharge today | battery2dischargeOuttoday | scaling-ambiguous | getNewInverterInfo 521028-521030 |
| 0x2211 | 2 | u32 | 10 | energy | Battery 2 discharge total | battery2dischargeOuttotal | scaling-ambiguous | getNewInverterInfo 521031-521033 |
| 0x2213 | 1 | u16 | 1 | bitfield/error | Battery 2 error code | warningCode chunk 5 | proven | getNewInverterInfo 518894-518902 (r43[13]) |
| 0x221B | 1 | s16 | 1 | degC | Battery 2 temperature word 2 | (mirror of 0x201B) | proven | getNewInverterInfo 517482 idx21 |
| 0x2100 | 1 | u16 | 1 | enum | Hybrid/Storage work mode | InverterStatus.workMode (r70[0]) | proven | getNewInverterInfo 518080,519307,520836; WORK_MODE_LIST 447115; ADDRESS HYBRID_WORK_MODE=0x2100 |
| 0x2101 | 1 | u16 | 1 |  | Time control period type 1 | STORAGE_TIMEBASECONTROL_TYPE1 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2102 | 1 | u16 | 1 |  | Charge start time 1 | STORAGE_CHARGE_STARTTIME1 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2103 | 1 | u16 | 1 |  | Charge end time 1 | STORAGE_CHARGE_ENDTIME1 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2104 | 1 | u16 | 1 |  | Discharge start time 1 | STORAGE_DISCHARGE_STARTTIME1 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2105 | 1 | u16 | 1 |  | Discharge end time 1 | STORAGE_DISCHARGE_ENDTIME1 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2106 | 1 | u16 | 1 |  | Time control period type 2 | STORAGE_TIMEBASECONTROL_TYPE2 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2107 | 1 | u16 | 1 |  | Charge start time 2 | STORAGE_CHARGE_STARTTIME2 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2108 | 1 | u16 | 1 |  | Charge end time 2 | STORAGE_CHARGE_ENDTIME2 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2109 | 1 | u16 | 1 |  | Discharge start time 2 | STORAGE_DISCHARGE_STARTTIME2 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x210A | 1 | u16 | 1 |  | Discharge end time 2 | STORAGE_DISCHARGE_ENDTIME2 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x210B | 1 | u16 | 1 |  | Time control period type 3 | STORAGE_TIMEBASECONTROL_TYPE3 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x210C | 1 | u16 | 1 |  | Charge start time 3 | STORAGE_CHARGE_STARTTIME3 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x210D | 1 | u16 | 1 |  | Charge end time 3 | STORAGE_CHARGE_ENDTIME3 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x210E | 1 | u16 | 1 |  | Discharge start time 3 | STORAGE_DISCHARGE_STARTTIME3 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x210F | 1 | u16 | 1 |  | Discharge end time 3 | STORAGE_DISCHARGE_ENDTIME3 | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2110 | 1 | u16 | 1 |  | Battery type / brand | BATTERY_TYPE (r70[16]) | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2111 | 1 | u16 | 1 |  | Battery BMS address | BATTERY_BMS_ADDRESS | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2112 | 1 | u16 | 1 |  | Battery capacity (Ah) | BATTERY_AH | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2113 | 1 | u16 | 1 |  | Battery discharge-end voltage | BATTERY_VOLTAGE_DISCHARGE_END | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2114 | 1 | u16 | 1 |  | Battery charge-end voltage | BATTERY_VOLTAGE_CHARGE_END | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2115 | 1 | u16 | 1 |  | Grid charge enable | BATTERY_GRID_CHARGE_ENABLE | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2116 | 1 | u16 | 1 |  | Max grid charge power | BATTERY_MAX_GRIDCHARGE_POWER | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2117 | 1 | u16 | 1 |  | SOC at end of grid charge | BATTERY_SOC_GRIDCHARGE_END | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2118 | 1 | u16 | 1 |  | Max charge power | BATTERY_MAX_CHARGE_POWER | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2119 | 1 | u16 | 1 |  | SOC at end of charge | BATTERY_SOC_CHARGE_END | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x211A | 1 | u16 | 1 |  | Max discharge power | BATTERY_MAX_DISCHARGE_POWER | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x211B | 1 | u16 | 1 |  | SOC at end of discharge | BATTERY_SOC_DISCHARGE_END | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x211C | 1 | u16 | 1 |  | Backup enable | BACKUP_ENABLE | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x211D | 1 | u16 | 1 |  | Backup rated voltage | BACKUP_RATED_VOLTAGE | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x211F | 1 | u16 | 1 |  | Backup start SOC | BACKUP_START_SOC | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2122 | 1 | u16 | 1 |  | GEN/port mode | GEN_TYPE (r70[34]) | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2124 | 1 | u16 | 1 |  | Battery capacity mode | BATTERY_CAPPACITY_MODE (r70[36]) | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2129 | 1 | u16 | 1 |  | GEN start SOC | GEN_START_SOC | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x212A | 1 | u16 | 1 |  | GEN end SOC | GEN_END_SOC | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x212B | 1 | u16 | 1 |  | Smart load start min PV power | SMARTLOAD_START_MIN_POWER | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x212C | 1 | u16 | 1 |  | Smart load start SOC | SMARTLOAD_START_SOC | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x212D | 1 | u16 | 1 |  | Smart load end SOC | SMARTLOAD_END_SOC | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x212E | 1 | u16 | 1 |  | Smart load always on-grid | SMARTLOAD_ALWAYS_ONGRID | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x212F | 1 | u16 | 1 |  | Backup start voltage | BACKUP_START_VOLTAGE | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2143 | 1 | u16 | 1 |  | Parallel mode | PARALLEL_MODE (r70[65]==1 -> parallelmode) | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x214A | 1 | u16 | 1 |  | Time-base control | TIME_CONTROL_CONTROL (r70[74]==1 -> TimeBasecontrol) | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x214E | 1 | u16 | 1 |  | Parallel single-to-system / support three-phase | PARALLE_SINGLE_TO_SYSTEM (r70[76]!=0 -> Supportthreephase) | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x215F | 1 | u16 | 1 |  | (second-battery/battery count indicator) | r70[92], compared to 3 for hasSecondBattery | unproven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2160 | 1 | u16 | 1 |  | Self consumption percent | selfConsumptionPercent | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x2161 | 1 | u16 | 1 |  | Self sufficiency percent | selfSufficiencyPercent | proven | ADDRESS constants 447072/447096; getBatteryInfo request list 534219-534431; getNewInverterInfo 518026-518184,520836-520842 |
| 0x1A00 | 8 | ASCII(16B) | 1 |  | Model name (block 1) | BaseInfo.modelName | proven | getBaseInfo 506538-506640; parse array 506618-506636; getInverterInfo request 0 (0x1A00 24 words) |
| 0x1A08 | 8 | ASCII(16B) | 1 |  | Item number / model part | BaseInfo.itemNumber | proven | getBaseInfo parse array 506618-506636; getInverterInfo request 0 |
| 0x1A10 | 8 | ASCII(16B) | 1 |  | Serial number (SN_1) | BaseInfo.serialNo; getInverterInfo sn part | proven | getBaseInfo; ADDRESS SN_1=0x1A10; getInverterInfo 509863-509871 |
| 0x1A18 | 1 | u16 | 1 |  | Modbus version (raw; getModbusVer formats) | BaseInfo.modbusVer | proven | getBaseInfo 506716-506721; getInverterInfo request 10; getModbusVer 490704-490753 |
| 0x1A19 | 3 | ASCII(6B) | 1 |  | Firmware version | BaseInfo.firmVer | proven | getBaseInfo 506722-506723 |
| 0x1A1C | 3 | ASCII(6B) | 1 |  | Master DSP version (M_DSP_NUMBER) | BaseInfo.firmVerMaster; getInverterInfo dsp | proven | getBaseInfo 506724-506726; ADDRESS M_DSP_NUMBER=0x1A1C |
| 0x1A1F | 4 | ASCII(8B) | 1 |  | Master DSP part | BaseInfo.firmVerMasterPart | proven | getBaseInfo 506727-506728 |
| 0x1A23 | 3 | ASCII(6B) | 1 |  | Master DSP build date | BaseInfo.firmVerMasterBuildDate | proven | getBaseInfo 506729-506731 |
| 0x1A26 | 3 | ASCII(6B) | 1 |  | Slave DSP version (S_DSP_NUMBER) | BaseInfo.firmVerSlave; getInverterInfo slaveDsp | proven | getBaseInfo 506732-506733; ADDRESS S_DSP_NUMBER=0x1A26 |
| 0x1A29 | 4 | ASCII(8B) | 1 |  | Slave DSP part | BaseInfo.firmVerSlavePart | proven | getBaseInfo 506734-506736 |
| 0x1A2D | 3 | ASCII(6B) | 1 |  | Slave DSP build date | BaseInfo.firmVerSlaveBuildDate | proven | getBaseInfo 506737-506739 |
| 0x1A3B | 1 | u16 | 1 |  | PV account (number of PV inputs) | Maintain.PV_ACCOUNT; getParamterInfo request 0 | proven | ADDRESS PV_ACCOUNT=0x1A3B; getParamterInfo 545034-545039 |
| 0x1A48 | 1 | u16 | 1 |  | AC account | Maintain.AC_ACCOUNT; getParamterInfo request 1 | proven | ADDRESS AC_ACCOUNT=0x1A48; getParamterInfo 545058-545061 |
| 0x1A57 | 1 | ASCII(2B) | 1 |  | Platform product code | HYB_PLATPRODUCT; getInverterInfo request 13 | proven | getInverterInfo request list 507993-508003; ADDRESS HYB_PLATPRODUCT=0x1A57 |
| 0x1A5A | 1 | u16 | 1 |  | Production type | PRODCUTION_TYPE; getInverterInfo r43 | proven | getInverterInfo request 4 (507829); 510084-510116 |
| 0x1A5B | 1 | ASCII(2B) | 1 |  | Platform PCA product code | HYB_PCBAPRODUCT; getInverterInfo request 14 | proven | ADDRESS HYB_PCBAPRODUCT=0x1A5B; getInverterInfo request 14 |
| 0x1A60 | 3 | ASCII(6B) | 1 |  | CSB/EMS version | CSB_NUMBER; getInverterInfo csbOrEms | proven | getInverterInfo request 11; ADDRESS CSB_NUMBER=0x1A60 |
| 0x1A6E | 1 | u16 | 1 |  | DCDC version | ADDRESS DCDC_VER=0x1A6E | unproven | ADDRESS const 447082 |
| 0x1A6F | 1 | u16 | 1 |  | DCDC number | ADDRESS DCDC_NUMBER=0x1A6F | unproven | ADDRESS const 447082 |
| 0x1A79 | 1 | u16 | 1 |  | AFCI number | ADDRESS AFCI_NUMBER=0x1A79 | unproven | ADDRESS const 447082 |
| 0x1B10 | 24 | ASCII(3x16B) | 1 |  | Model name block 2 | MODEL_NAME_2; getInverterInfo model2 | proven | getInverterInfo request 1; parse 508495-508511; getInverterInfo 509863-509871 |
| 0x2091 | 1 | u16 | 1 |  | BMS version | BMS_VERSION; getInverterInfo request 12 | proven | ADDRESS BMS_VERSION=0x2091; getInverterInfo request 12 |
| 0x1500 | 22 | block |  |  | AC-coupled PV block (ACCOUPLE) | dict | proven | getNewInverterInfo request 0 (513628-513653); parse array 513931-514028 |
| 0x1503 | 2 | s32 | 0.1 | W | AC-coupled power (CURRENT_POWER_FOR_ACCOUPLE) | pv2 component | proven | ADDRESS CURRENT_POWER_FOR_ACCOUPLE=0x1503; getInverterInfo request 7; getNewInverterInfo 518476-518510 |
| 0x1510 | 2 | u32 | 1 | energy? | AC-coupled energy word 1 | TOTAL_ENERGY_FOR_ACCOUPLE; ACCOUPLE today heuristic input | scaling-ambiguous | getNewInverterInfo 518159-518184; getInverterInfo request 9 (0x1510 6 words) |
| 0x1512 | 2 | u32 | 1 | energy? | AC-coupled energy word 2 | ACCOUPLE total heuristic input | scaling-ambiguous | getNewInverterInfo 518173-518179 |
| 0x1514 | 2 | u32 | 1 | energy? | AC-coupled energy word 3 | ACCOUPLE today (if nonzero) | scaling-ambiguous | getNewInverterInfo 518159-518163 |
| 0x1396 | 2 | u32 | 10 | energy | Grid-to-battery today energy | gridtobattery | scaling-ambiguous | getNewInverterInfo request 8 (513809-513831); parse 517451-517465 |
| 0x1398 | 2 | u32 | 10 | energy | Grid-to-battery second UINT32 | (parsed only) | unused | getNewInverterInfo 517451-517465 idx1 |
| 0x2500 | 80 | block |  |  | SMARTLOAD_PORT_A_NEW block | SmartLoadPortAInfo / Port100AInfo | proven | getNewInverterInfo request 7 (513787-513808); parse 517180-517431; getParamterInfo ports at 0x2500/0x2520/0x2541 15 words each |
| 0x2700 | 30 | u32[15] | 10 | energy | Energy distribution block (15 UINT32) | ENERGY_DISTRIBUTE | unproven | getNewInverterInfo request 11 (513873-513894); parse 517900-518018 |
| 0x5101 | 1 | u16 | 1 | enum | Grid standard code | GRID.STANDARD_CODE; InverterStatus.standardcode | proven | getNewInverterInfo request 10 (513851-513872); parse 517878-517886; ADDRESS STANDARD_CODE=0x5101 |

## Appendix: address constant maps (first copy)

POWER.DIAGRAM (447065): SOLAR=0x1048, SOC=0x2000, BATTERY=0x2009, BACKUP=0x1353, GRID_AND_NORMAL_LOAD=0x1300, GRID_AND_NORMAL_LOAD_2=0x134C, GEN=0x136D, ACCOUPLE=0x1500.
ENERGY.CLIENT_HOME_DAILY (447069): SOLAR=0x1027, GRID=0x1334, NORMAL_LOAD=0x1336, BACKUP=0x1360, SOLAR_TO_LOAD=0x1368, SMART_LOAD=0x137A, SELF_SUFFICIENCY_PERCENT=0x2161, GRID_IMPORT_AND_EXPORT=0x1332, BATTERY_CHARGE_AND_DISCHARGE=0x200B, GRID_TO_BATTERY=0x1396.
BATTERY/STORAGE (447072/447096): HYBRID_WORK_MODE=0x2100, TIME_CONTROL_PERIOD_REPEAT_START=0x2101, TIME_CONTROL_PERIOD_TIME_START=0x2102, TIME_CONTROL_PERIOD_PARAM_START=0x2168, TIME_CONTROL_CONTROL=0x214C, GRID_CHARGE_ABLE=0x2115, GRID_CHARGE_STOPPING_SOC=0x2117, DISCHARGE_REMAINING_SOC=0x211B, BATTERY_TYPE=0x2110, BATTERY_TYPE_2=0x21A0, BMS_STATUS_1=0x2002, BMS_BMS_VER_1=0x2091, BMS_BMS_VER_2=0x2291, BATTERY_SOH__1=0x2291, FORCE_CHARGE_SOC_START=0x2144, FORCE_CHARGE_SOC_END=0x2145, GRID_FORCE_CHARGE_POWER=0x2150, WORK_VOLTAGE_OFF_GRID=0x212F.
MAINTAIN (447082): MODEL_NAME_1=0x1A00, MODEL_NAME_2=0x1B10, SN_1=0x1A10, SN_2=0x1B20, M_DSP_NUMBER=0x1A1C, S_DSP_NUMBER=0x1A26, CSB_NUMBER=0x1A60, DCDC_NUMBER=0x1A6F, AFCI_NUMBER=0x1A79, PV_ACCOUNT=0x1A3B, AC_ACCOUNT=0x1A48, MPPT_INFO_1=0x1010, MPPT_INFO_2=0x103E, MPPT_INFO_3=0x1080, STRING_INFO=0x1050, CURRENT_POWER=0x1048, CURRENT_POWER_FOR_INVERTER=0x1037, CURRENT_POWER_FOR_ACCOUPLE=0x1503, PEAK_POWER=0x103B, TOTAL_ENERGY=0x1021, TOTAL_ENERGY_FOR_ACCOUPLE=0x1510, GRID_POWER=0x1300, GRID_VOLTAGE=0x131A, NORMAL_TODAY=0x1336, BACKUPLOAD_VOLTAGE=0x1350, PARALLEL_INFO=0x13A0, GEN_INFO=0x136A, BATTERY_TEMPTER=0x201B, BACKUPLOAD_APPARENT=0x134E, SMARTLOAD_APPARENT=0x134C, SMARTLOAD_PORT_A_NEW=0x2500, SMARTLOAD_PORT_A=0x2501, SMARTLOAD_PORT_B=0x2520, SMARTLOAD_PORT_C=0x2541, BATTERY_ERROR_CODE=0x2013.
GRID (447084): STANDARD_CODE=0x5101, ENERGY_DISTRIBUTE=0x2700.

## Appendix: enums

WORK_MODE_LIST: {"SELF_USED":0,"FEED_TO_GRID":1,"TIME_BASED_CONTROL":2,"BACKUP_CHARGE":3,"BATTERY_DISCHARGE":4,"BACKUP_LOAD":5}

GEN_MODE: {"DISABLED":0,"GENERATOR":1,"SMART_LOAD":2,"SECONDARY_INVERTER":3}

HYB_WORK_MODE: {"GEN":{"NONE_1":0,"GENERATOR":1,"SMART_LOAD":2,"INVERTER":3,"NONE_2":4,"GENERATE_TO_INVERTER":5,"INVERT_TO_SMART_LOAD":6,"SECONDARY_INVERTER_TO_INVERTER":7},"GRID":{"WORKING":0,"NONE":1},"MPPT":{"PV_TO_INVERTER":0,"NONE":1},"BATTERY":{"NONE":0,"FROM_INVERTER":1,"TO_INVERTER":2,"FULL":3},"BACKUP":{"NONE":0,"FROM_INVERTER":1},"INVERTER":{"POWER_ON":0,"STAND_BY":1,"GRID_ON":3,"GRID_OFF":4,"RESERVED_2":2,"FAULT_MODE":5,"RESERVED_4":6,"RESERVED_5":7}}

BATTERY_TYPE: {"Unavailable":0,"Lead_Acid":1,"PYLON":2,"Dyness":3,"Aobo":4,"UZ":5,"VestWoods":6,"XinYi":7,"Pure_Drive":8,"STELTEC":9,"PYLON_Force_H1":10,"BST":11,"RS_BATLIO_5120":12,"ONESTO":13,"BYD":14,"CPS_ESSR_L1_Series":15,"CYG":16,"Lithium_Valley":17,"RS_BATLIO_4800":18,"Sunwoda":19,"Pomega":20,"CPS_ESS_KS1_16":21,"Midea":22,"HQSOL":23,"BPE_Batteries":24,"DMEGC":25,"PrimeX_LV":26,"SET_LV":27,"WECO_HV":129,"UZ_HV":130,"VestWoods_HV":131,"BYD_HV":132,"Dyness_HV":133,"iPotisEdge_HV":134,"RS_BATLIO_5300_T":135,"CPS_ESSR_H1_Series":136,"Powerwalker":137,"PrimeX_HV":138,"HQSOL_GST":139}

ERRORCODE: {"ErrorCode0":"A0-Grid over voltage","ErrorCode1":"A1-Grid under voltage","ErrorCode2":"A2-Grid absent","ErrorCode3":"A3-Grid over frequency","ErrorCode4":"A4-Grid under frequency","ErrorCode5":"B0-PV over voltage","ErrorCode6":"B1-PV insulation abnormal","ErrorCode7":"B2-Leakage current abnormal","ErrorCode8":"CL-Inverter in power limit state","ErrorCode9":"C0-Internal power supply abnormal","ErrorCode10":"B3-PV string abnormal","ErrorCode11":"B4-PV under voltage","ErrorCode12":"B5-PV irradiation weak","ErrorCode13":"A6-Grid abnormal","ErrorCode14":"C1-Arc fault detection","ErrorCode15":"A7-Grid over mean voltage","ErrorCode16":"C2-Inverter over dc-bias current","ErrorCode17":"C3-Inverter relay abnormal","ErrorCode18":"CN-Remote off","ErrorCode19":"C5-Inverter over temperature","ErrorCode20":"C6-GFCI abnormal","ErrorCode21":"B7-PV string reverse","ErrorCode22":"C7-System type error","ErrorCode23":"C8-Fan abnormal","ErrorCode24":"C9-Unbalance Dc-link voltage","ErrorCode25":"CA-Dc-link over voltage","ErrorCode26":"CB-Internal communication error","ErrorCode27":"CC-Software incompatibility","ErrorCode28":"CD-Internal storage error","ErrorCode29":"CE-Data inconsistency","ErrorCode30":"CF-Inverter abnormal","ErrorCode31":"CG-BOOST abnormal","ErrorCode32":"Reserved","ErrorCode33":"Logger/E-Display EEPROM fail","ErrorCode34":"Arc fault detection","ErrorCode35":"PID device abnormal","ErrorCode36":"CP-AFCI lost","ErrorCode37":"CH-Data logger lost","ErrorCode38":"CJ-Meter lost","ErrorCode39":"Inverter lost","ErrorCode40":"A8-Grid N abnormal","ErrorCode41":"Surge Protection Devices (SPD) defective","ErrorCode42":"Parallel ID warning","ErrorCode43":"Parallel SYN signal warning","ErrorCode44":"Parallel BAT abnormal","ErrorCode45":"Parallel GRID abnormal","ErrorCode46":"GEN voltage abnormal","ErrorCode47":"Reserved","ErrorCode48":"D1-Battery absent","ErrorCode49":"D2-Battery over volt","ErrorCode50":"D3-Battery under volt","ErrorCode51":"D4-Battery discharge over current","ErrorCode52":"D5-Battery over tempreture","ErrorCode53":"D6-Battery under tempreture","ErrorCode54":"A8-Neutral live wire reversed","ErrorCode55":"D7-Backup output voltage abnormal","ErrorCode56":"D8-Communication loss(Inverter-BMS)","ErrorCode57":"D9-Internal communication loss(E-M)","ErrorCode58":"DA-Internal communication loss(M-D)","ErrorCode59":"CU-Dc-dc abnormal","ErrorCode60":"CP-Backup over dc-bias voltage","ErrorCode61":"DB-Backup short circuit","ErrorCode62":"DC-Backup over load","ErrorCode63":"Reserved"}

## SolarTouch 6.17.9 local SOH mapping

Source: `APK/SolarTouch_6.17.9_APKPure.apk` (`com.cloudinverter.e`, versionName 6.17.9). Its `assets/index.android.bundle` is plain minified React Native JavaScript (11,591,957 bytes), not Hermes. The BLE code uses the same service `FF10`, write `FF11`, notify `FF12`; no separate battery-BMS BLE service was found.

The local hybrid parser builds its results array `T` at bundle char ~7,970,526. It reads SOH directly from the battery blocks:

- `T[147] = returnpkgData(t[2], UINT, 8192, 8214, 1)` (char 7,982,865): base `0x2000`, target `0x2016`, 1 word.
- `T[148] = returnpkgData(t[15], UINT, 8704, 8726, 1)` (char 7,982,935): base `0x2200`, target `0x2216`, 1 word (second battery; not verified on a single-battery unit).

At char 7,995,724 the app assigns `battery.batterySOH = T[147]` and `battery2.batterySOH = T[148]`. `batteryType` is `T[149]` = register `0x2110`; the UI at char ~8,026,216 includes the SOH row only when `batteryType !== 1` (lead-acid hides it). The app also has cloud SOH labels (`CloudHybDetail.Battery.SOH`), not used here.

Live check on an HB-SVE 1P/6K Plus (DSP 340404, Modbus version 1049): the 55-word `0x2000` read succeeds and `0x2016` decodes as 100 %. The firmware publishes `battery.soh = 100`, `inverter.batt_soh = 100`, valid-mask bit 34, with `inv_errors = 0` over 58 frames.

In contrast, SVE Tech's `BATTERY_SOH__1` at `0x2291` (and counts 2 and 4, plus every tested read covering `0x2280`-`0x22BF`) returns Modbus exception `0x02` (illegal data address) on this inverter. Use `0x2016`, not `0x2291`, for SOH on this model.
