// Synthetic SVE/Senergytec register fixtures for host tests.
//
// No real BLE captures exist yet for this inverter.  Every frame is built in
// memory from the documented register values (see src/sve_regs.h and
// env/work/findings/sve-working-notes.md), then wrapped in a standard Modbus
// 0x03 response so the production modbus + decoder paths are exercised.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../lib/protocol/modbus.h"
#include "../src/sve_regs.h"

namespace svefix {

// Enough for every documented block (largest is 0x1300 x 126 words).
constexpr size_t kMaxRegs = 160;

// A block of holding registers initialised to zero, with a builder for the
// complete RTU response [addr][03][byteCount][data...][crcLo][crcHi].
struct RegMap {
  uint16_t start = 0;
  uint16_t count = 0;
  uint16_t regs[kMaxRegs] = {0};

  void init(uint16_t start_, uint16_t count_) {
    start = start_;
    count = count_ <= kMaxRegs ? count_ : (uint16_t)kMaxRegs;
    memset(regs, 0, sizeof regs);
  }

  void set(uint16_t addr, uint16_t v) {
    if (addr >= start && addr < (uint16_t)(start + count)) regs[addr - start] = v;
  }
  void setS16(uint16_t addr, int16_t v) { set(addr, (uint16_t)v); }
  void set32(uint16_t addr, uint32_t v) {
    set(addr, (uint16_t)(v >> 16));
    set((uint16_t)(addr + 1), (uint16_t)(v & 0xFFFFu));
  }
  void setS32(uint16_t addr, int32_t v) { set32(addr, (uint32_t)v); }

  // Packs an ASCII string into consecutive registers, big-endian, padded with
  // NULs to maxBytes.
  void setAscii(uint16_t addr, const char* s, size_t maxBytes) {
    size_t n = strlen(s);
    if (n > maxBytes) n = maxBytes;
    for (size_t i = 0; i < maxBytes; i += 2) {
      uint16_t v = 0;
      if (i < n) v |= (uint16_t)((uint8_t)s[i] << 8);
      if (i + 1 < n) v |= (uint16_t)(uint8_t)s[i + 1];
      set((uint16_t)(addr + i / 2), v);
    }
  }

  size_t build(uint8_t* out, size_t cap) const {
    size_t n = (size_t)count * 2;
    if (n > 255 || cap < n + 5) return 0;
    out[0] = modbus::kAddr;
    out[1] = 0x03;
    out[2] = (uint8_t)n;
    for (size_t i = 0; i < count; ++i) {
      out[3 + i * 2] = (uint8_t)(regs[i] >> 8);
      out[4 + i * 2] = (uint8_t)(regs[i] & 0xFF);
    }
    uint16_t crc = modbus::crc16(out, n + 3);
    out[n + 3] = (uint8_t)(crc & 0xFF);
    out[n + 4] = (uint8_t)(crc >> 8);
    return n + 5;
  }
};

// Synthetic 0x1010 x 104 MPPT block: PV1 352.4 V / 8.45 A / 2980.0 W,
// PV2 289.1 V / 5.12 A / 1479.0 W, total 4459.0 W, inverter 51 C,
// status word 3 (inverter state GRID_ON, grid WORKING).
inline RegMap make_mppt_block() {
  RegMap m;
  m.init(inverter::kAddrMppt, inverter::kAddrMpptWords);
  m.set(0x1010, 3524);
  m.setS16(0x1011, 845);
  m.set32(0x1012, 29800);
  m.set(0x1014, 2891);
  m.setS16(0x1015, 512);
  m.set32(0x1016, 14790);
  m.set32(0x1048, 44590);
  m.set32(0x1021, 12345);  // PV lifetime 12345 kWh
  m.set32(0x1027, 4567);   // PV today 4567 Wh = 4.567 kWh
  m.setS16(0x101C, 51);    // BasicTemperature = inverter temperature 51 C
  m.set(0x104A, 3);  // HybStatus: inverter GRID_ON, grid working
  m.setS16(0x103D, 999);  // power factor 0.999
  m.setS32(0x1039, -120); // reactive power -12.0 var
  m.set32(0x103B, 12345); // peak power today 1234.5 W
  m.set32(0x101E, 1);     // current alarm bits
  m.set(0x1020, 2);       // new current alarm bits
  return m;
}

// Synthetic 0x1300 x 126 grid/load block.
inline RegMap make_flow_block() {
  RegMap m;
  m.init(inverter::kAddrGridLoad, inverter::kAddrGridLoadWords);
  // grid phases: +120.0, -30.0, 0.0 W -> app gridpower 150.0 W
  m.setS32(0x1300, 1200);
  m.setS32(0x1302, -300);
  m.setS32(0x1304, 0);
  // normal load phases: +200.0, +50.0, -10.0 W -> 260.0 W
  m.setS32(0x130A, 2000);
  m.setS32(0x130C, 500);
  m.setS32(0x130E, -100);
  m.set(0x131A, 2305);  // grid phase A 230.5 V
  m.set(0x131B, 2310);  // grid phase B 231.0 V
  m.set(0x131C, 2295);  // grid phase C 229.5 V
  m.setS32(0x131D, 150);  // grid current L1 1.50 A
  m.setS32(0x131F, -50);  // grid current L2 -0.50 A
  m.setS32(0x1321, 0);    // grid current L3 0 A
  m.setS32(0x1312, 2200); // inverter power L1 220.0 W
  m.setS32(0x1314, 400);  // inverter power L2 40.0 W
  m.setS32(0x1316, 0);    // inverter power L3 0 W
  m.set32(0x1336, 1234);  // normal load today 12.34 kWh
  m.set32(0x1310, 56789); // normal load total 567.89 kWh
  m.set32(0x1306, 11111); // grid total import 111.11 kWh
  m.set32(0x1308, 22222); // grid total export 222.22 kWh
  m.set32(0x1332, 321);   // grid today import 3.21 kWh
  m.set32(0x1334, 123);   // grid today export 1.23 kWh
  m.set(0x1338, 5000);  // grid frequency 50.00 Hz
  m.setS32(0x134C, 1500);  // smart load apparent 150.0
  // backup phases: +100.0, +20.0, +5.0 W -> 125.0 W (P at 1353/1359/135E)
  m.setS32(0x1353, 1000);
  m.setS32(0x1359, 200);
  m.setS32(0x135E, 50);
  m.set(0x1350, 2310);  // backup voltage L1 231.0 V
  m.set(0x1356, 2315);  // backup voltage L2 231.5 V
  m.set(0x135B, 2300);  // backup voltage L3 230.0 V
  m.setS32(0x1351, 250);  // backup current L1 2.50 A
  m.setS32(0x1357, 100);  // backup current L2 1.00 A
  m.setS32(0x135C, 0);    // backup current L3 0 A
  m.setS32(0x134E, 8500); // backup apparent 850.0 VA
  m.set(0x1355, 5000);    // backup frequency 50.00 Hz
  m.set32(0x1360, 1234);  // backup today 12.34 kWh
  m.set32(0x1362, 5678);  // backup total 56.78 kWh
  // generator phases: +300.0, +100.0, 0.0 W -> 400.0 W (P stride 5 words)
  m.setS32(0x136D, 3000);
  m.setS32(0x1372, 1000);
  m.setS32(0x1377, 0);
  m.set(0x136A, 2400);  // generator voltage L1 240.0 V
  m.set(0x136F, 2410);  // generator voltage L2 241.0 V
  m.set(0x1374, 2390);  // generator voltage L3 239.0 V
  m.setS32(0x136B, 500);  // generator current L1 5.00 A
  m.setS32(0x1370, 300);  // generator current L2 3.00 A
  m.setS32(0x1375, 0);    // generator current L3 0 A
  m.set(0x1379, 5000);    // generator frequency 50.00 Hz
  m.set32(0x137A, 4321);  // generator today 43.21 kWh
  m.set32(0x137C, 8765);  // generator total 87.65 kWh
  return m;
}

// Synthetic 0x2000 x 55 battery/SOC block.
inline RegMap make_soc_block() {
  RegMap m;
  m.init(inverter::kAddrSoc, inverter::kAddrSocWords);
  m.set(0x2000, 78);       // SOC 78 %
  m.set(0x2016, 97);       // SOH 97 %
  m.set(0x2006, 512);      // 51.2 V
  m.setS32(0x2007, 1250);  // raw +12.50 A = discharging; decoder flips sign
  m.setS32(0x2009, 6400);  // raw +640.0 W = discharging; decoder flips sign
  m.set32(0x200B, 450);    // 4.50 kWh charge today
  m.set32(0x200F, 320);    // 3.20 kWh discharge today
  m.set32(0x200D, 4760);   // 47.60 kWh charge total
  m.set32(0x2011, 4140);   // 41.40 kWh discharge total
  m.set(0x2002, 192);      // BMS status
  m.set(0x2003, 1);        // BMS warning
  m.set(0x2004, 2);        // BMS protect
  m.set(0x2030, 568);      // charge limit voltage 56.8 V
  m.set(0x2031, 440);      // discharge limit voltage 44.0 V
  m.set32(0x2032, 20000);  // charge limit current 200.00 A
  m.set32(0x2034, 15000);  // discharge limit current 150.00 A
  m.set(0x2013, 7);        // battery error code
  m.set(0x202B, 9);        // BMS error bits
  m.setS16(0x201B, 27);    // 27 C
  return m;
}

// Synthetic 0x1A00 x 48 base-info block.
inline RegMap make_base_block() {
  RegMap m;
  m.init(inverter::kAddrBaseInfo, inverter::kAddrBaseInfoWords);
  m.setAscii(0x1A00, "SVE-HYB-5K", 16);
  m.setAscii(0x1A10, "SVE240001234567", 16);
  m.set(0x1A18, 2);  // modbus version 2
  m.setAscii(0x1A1C, "V1.23", 6);
  return m;
}

// Synthetic 0x1001 x 15 AC output block: L1 235.4 V / 3.34 A / 788.0 W /
// 50.08 Hz, L2 236.1 V, L3 234.8 V.
inline RegMap make_ac_output_block() {
  RegMap m;
  m.init(inverter::kAddrAcOutput, inverter::kAddrAcOutputWords);
  m.set(0x1001, 2354);
  m.setS16(0x1002, 334);
  m.setS32(0x1003, 7880);
  m.set(0x1005, 5008);
  m.set(0x1006, 2361);
  m.set(0x1007, 0);
  m.setS32(0x1008, 0);
  m.set(0x100A, 5008);
  m.set(0x100B, 2348);
  m.set(0x100C, 0);
  m.setS32(0x100D, 0);
  m.set(0x100F, 5008);
  return m;
}

// Synthetic 0x2100 x 98 hybrid block: work mode 0 (Self-used),
// self-consumption 5 %, self-sufficiency 99 %.
inline RegMap make_hybrid_block() {
  RegMap m;
  m.init(inverter::kAddrHybrid, inverter::kAddrHybridWords);
  m.set(0x2100, 0);
  m.set(0x2160, 5);
  m.set(0x2161, 99);
  return m;
}

// Synthetic 0x209A x 1 battery count block.
inline RegMap make_battery_count_block() {
  RegMap m;
  m.init(inverter::kAddrBatteryCount, inverter::kAddrBatteryCountWords);
  m.set(0x209A, 1);
  return m;
}

}  // namespace svefix
