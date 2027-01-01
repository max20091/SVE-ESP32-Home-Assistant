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
  m.set32(0x1336, 1234);  // normal load today 12.34 kWh
  m.set32(0x1310, 56789); // normal load total 567.89 kWh
  m.set32(0x1306, 11111); // grid total import 111.11 kWh
  m.set32(0x1308, 22222); // grid total export 222.22 kWh
  m.set32(0x1332, 321);   // grid today import 3.21 kWh
  m.set32(0x1334, 123);   // grid today export 1.23 kWh
  m.set(0x1338, 5000);  // grid frequency 50.00 Hz
  m.setS32(0x134C, 1500);  // smart load apparent 150.0
  // backup phases: +100.0, +20.0, 0.0 W -> 120.0 W (P stride 6 words)
  m.setS32(0x1353, 1000);
  m.setS32(0x1359, 200);
  m.setS32(0x135F, 0);
  // generator phases: +300.0, +100.0, 0.0 W -> 400.0 W (P stride 5 words)
  m.setS32(0x136D, 3000);
  m.setS32(0x1372, 1000);
  m.setS32(0x1377, 0);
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

}  // namespace svefix
