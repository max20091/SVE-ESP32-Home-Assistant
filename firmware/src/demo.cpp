// Demo feed: replays synthetic SVE/Senergytec inverter Modbus frames through the
// production inverter decoder (two PV inputs with different values). Every
// register value is documented in src/sve_regs.h and the SVE protocol notes.
#include "demo_fixtures.h"

#include <stdio.h>
#include <string.h>

#include "../lib/protocol/inverter.h"
#include "../lib/protocol/modbus.h"
#include "sve_regs.h"

namespace {

// Small synthetic register-block builder -> Modbus 0x03 response -> decoder.
struct SynthBlock {
  uint16_t start = 0, count = 0;
  uint16_t regs[128] = {0};

  void init(uint16_t s, uint16_t c) { start = s; count = c; memset(regs, 0, sizeof regs); }
  void set(uint16_t addr, uint16_t v) {
    if (addr >= start && addr < (uint16_t)(start + count)) regs[addr - start] = v;
  }
  void setS16(uint16_t addr, int16_t v) { set(addr, (uint16_t)v); }
  void set32(uint16_t addr, uint32_t v) {
    set(addr, (uint16_t)(v >> 16));
    set((uint16_t)(addr + 1), (uint16_t)(v & 0xFFFFu));
  }
  void setS32(uint16_t addr, int32_t v) { set32(addr, (uint32_t)v); }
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

  bool replay(Telemetry& tel, inverter::Identity* id = nullptr) const {
    uint8_t frame[512];
    size_t n = (size_t)count * 2;
    if (n > 255 || n + 5 > sizeof frame) return false;
    frame[0] = modbus::kAddr;
    frame[1] = 0x03;
    frame[2] = (uint8_t)n;
    for (size_t i = 0; i < count; ++i) {
      frame[3 + i * 2] = (uint8_t)(regs[i] >> 8);
      frame[4 + i * 2] = (uint8_t)(regs[i] & 0xFF);
    }
    uint16_t crc = modbus::crc16(frame, n + 3);
    frame[n + 3] = (uint8_t)(crc & 0xFF);
    frame[n + 4] = (uint8_t)(crc >> 8);
    modbus::Response r{};
    if (modbus::parse_response(frame, n + 5, 0x03, &r) != modbus::ParseError::Ok) return false;
    return inverter::decode_block(start, r.data, r.data_len, tel, id);
  }
};

bool g_built = false;
Telemetry g_demo;

void build() {
  if (g_built) return;
  g_built = true;

  // ---- SVE identity: 0x1A00 x 48 ----------------------------------------
  SynthBlock base;
  base.init(inverter::kAddrBaseInfo, inverter::kAddrBaseInfoWords);
  base.setAscii(0x1A00, "SVE-HYB-5K", 16);
  base.setAscii(0x1A10, "SVE240001234567", 16);
  base.set(0x1A18, 2);  // modbus version
  base.setAscii(0x1A1C, "V1.23", 6);
  inverter::Identity id{};
  base.replay(g_demo, &id);

  // ---- SVE MPPT: 0x1010 x 104 (PV1 != PV2) ------------------------------
  SynthBlock mppt;
  mppt.init(inverter::kAddrMppt, inverter::kAddrMpptWords);
  // PV1: 352.4 V, 8.45 A, 2980.0 W
  mppt.set(0x1010, 3524);
  mppt.setS16(0x1011, 845);
  mppt.set32(0x1012, 29800);
  // PV2: 289.1 V, 5.12 A, 1479.0 W
  mppt.set(0x1014, 2891);
  mppt.setS16(0x1015, 512);
  mppt.set32(0x1016, 14790);
  // Total solar: 4459.0 W; work mode 3
  mppt.set32(0x1048, 44590);
  mppt.set(0x104A, 3);
  mppt.replay(g_demo);

  // ---- SVE grid / load / backup / smart / gen: 0x1300 x 126 -------------
  SynthBlock flow;
  flow.init(inverter::kAddrGridLoad, 126);
  flow.setS32(0x1300, 1200);   // +120.0 W
  flow.setS32(0x1302, -300);   // -30.0 W
  flow.setS32(0x1304, 0);
  flow.setS32(0x130A, 2000);   // normal load +200.0 W
  flow.setS32(0x130C, 500);    // +50.0 W
  flow.setS32(0x130E, -100);   // -10.0 W
  flow.set(0x131A, 2305);      // 230.5 V
  flow.set32(0x1336, 1234);    // normal load today 12.34 kWh
  flow.set(0x1338, 5000);      // 50.00 Hz
  flow.setS32(0x134C, 1500);   // smart load apparent 150.0
  flow.setS32(0x1353, 1000);   // backup 100.0 + 20.0 + 0.0 = 120.0 W
  flow.setS32(0x1359, 200);
  flow.setS32(0x135F, 0);
  flow.setS32(0x136D, 3000);   // generator 300.0 + 100.0 + 0.0 = 400.0 W
  flow.setS32(0x1372, 1000);
  flow.setS32(0x1377, 0);
  flow.replay(g_demo);

  // ---- SVE battery block: 0x2000 x 55 -----------------------------------
  SynthBlock soc;
  soc.init(inverter::kAddrSoc, inverter::kAddrSocWords);
  soc.set(0x2000, 78);          // SOC 78 %
  soc.set(0x2006, 512);         // 51.2 V
  soc.setS32(0x2007, -1250);    // -12.50 A
  soc.setS32(0x2009, -6400);    // -640.0 W
  soc.set32(0x200B, 450);       // charge today 4.50 kWh
  soc.set32(0x200F, 320);       // discharge today 3.20 kWh
  soc.setS16(0x201B, 27);       // 27 C
  soc.replay(g_demo);

  g_demo.uptimeMs = 1;
  g_demo.inverterAgeMs = 1;
}

bool g_on = false;

}  // namespace

void demo_set(bool on) { g_on = on; }
bool demo_active() { return g_on; }

bool demo_telemetry(Telemetry* out) {
  build();
  *out = g_demo;
  return g_on;
}
