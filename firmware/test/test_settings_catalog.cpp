// Host tests for the generated SVE settings catalog and value encoding.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../lib/protocol/settings_catalog.h"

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

int main() {
  using namespace sve_settings;

  const Def* wm = find("work_mode");
  CHECK(wm && wm->addr == 0x2100 && wm->kind == Kind::Enum && wm->optionCount == 6,
        "work_mode preserved at 0x2100 with six options");

  const Def* bt = find("battery_type");
  CHECK(bt && bt->addr == 0x2110 && bt->kind == Kind::Enum && bt->optionCount == 39,
        "battery_type enum has 39 app options");

  const Def* be = find("backup_enable");
  CHECK(be && be->addr == 0x211C && be->kind == Kind::Bool,
        "backup_enable manual bool at 0x211C");

  const Def* v = find("battery_stop_discharge_voltage");
  uint16_t raw = 0;
  double d = 0.0;
  CHECK(v && v->scale == 10.0f && encode_value(*v, 51.2, &raw) && raw == 512,
        "scaled voltage encodes 51.2 V to raw 512");
  CHECK(decode_value(*v, 512, &d) && fabs(d - 51.2) < 1e-4,
        "scaled voltage decodes raw 512 to 51.2 V");
  CHECK(!encode_value(*v, 51.25, &raw), "unrepresentable 0.1 V step is rejected");
  CHECK(!encode_value(*v, 7000.0, &raw), "raw value above uint16 range is rejected");

  const Def* t = find("storage_charge_start_time1");
  CHECK(t && t->kind == Kind::Time, "time setting is Kind::Time");
  CHECK(encode_value(*t, 18 * 60 + 52, &raw) && raw == ((18u << 8) | 52u),
        "time 18:52 encodes as hour*256+minute");
  CHECK(decode_value(*t, (uint16_t)((18u << 8) | 52u), &d) && d == 1132.0,
        "time raw decodes to minutes since midnight");
  CHECK(!encode_value(*t, 1440, &raw), "time beyond 23:59 is rejected");
  CHECK(!decode_value(*t, (uint16_t)(24u << 8), &d), "invalid time raw is rejected");

  CHECK(bt && encode_value(*bt, 139, &raw) && raw == 139,
        "battery_type accepts option 139");
  CHECK(bt && !encode_value(*bt, 100, &raw), "battery_type rejects non-option 100");

  CHECK(be && encode_value(*be, 1, &raw) && raw == 1 && !encode_value(*be, 2, &raw),
        "bool accepts 0/1 and rejects 2");

  const Def* pf = find("reactive_power_factor");
  uint16_t words[2] = {0, 0};
  CHECK(pf && pf->words == 1 && pf->isSigned && pf->kind == Kind::Number,
        "reactive power factor is a signed 16-bit number");
  CHECK(pf && encode_words(*pf, -0.95, words) && words[0] == (uint16_t)(int16_t)-950,
        "signed power factor encodes -0.95 as -950");
  CHECK(pf && decode_words(*pf, words, &d) && fabs(d + 0.95) < 1e-6,
        "signed power factor decodes -950 as -0.95");
  CHECK(pf && !encode_words(*pf, 1.5, words), "power factor range rejects 1.5");
  CHECK(pf && encode_value(*pf, -0.5, &raw) && raw == (uint16_t)(int16_t)-500,
        "single-word wrapper supports signed 16-bit values");

  const Def* q = find("reactive_power_qu_reactive_node1");
  CHECK(q && q->scale == 10.0f && q->isSigned, "Q(U) reactive node is signed 0.1 percent");
  CHECK(q && encode_words(*q, -12.3, words) && words[0] == (uint16_t)(int16_t)-123,
        "signed 0.1 percent encodes -12.3 as -123");
  CHECK(q && decode_words(*q, words, &d) && fabs(d + 12.3) < 1e-6,
        "signed 0.1 percent decodes -123 as -12.3");

  const Def* pa = find("power_limit_active_power");
  CHECK(pa && pa->words == 2 && pa->kind == Kind::Number,
        "active power limit is a two-word number");
  CHECK(pa && encode_words(*pa, 70000, words) && words[0] == 1u && words[1] == 4464u,
        "u32 active power limit encodes 70000 high word first");
  CHECK(pa && decode_words(*pa, words, &d) && d == 70000.0,
        "u32 active power limit decodes high/low back to 70000");
  CHECK(pa && encode_words(*pa, 4294967295.0, words) && words[0] == 0xFFFFu && words[1] == 0xFFFFu,
        "u32 active power limit accepts 0xFFFFFFFF");
  CHECK(pa && !encode_words(*pa, 4294967296.0, words),
        "u32 active power limit rejects 2^32");
  CHECK(pa && !encode_value(*pa, 1000, &raw),
        "single-word wrapper rejects a two-word definition");

  const Def* modbus = find("power_limit_modbus_address");
  CHECK(modbus && modbus->hasMin && modbus->minValue == 1.0f && modbus->hasMax &&
            modbus->maxValue == 247.0f,
        "meter Modbus address carries 1..247 range");
  CHECK(modbus && encode_words(*modbus, 1, words) && !encode_words(*modbus, 0, words) &&
            !encode_words(*modbus, 248, words),
        "meter Modbus address range rejects 0 and 248");

  const Def* abnormal = find("power_limit_abnormal_comm_power");
  CHECK(abnormal && !encode_words(*abnormal, 101, words),
        "abnormal communication power rejects 101%");

  const Def* gen = find("generation_limit_control");
  CHECK(gen && gen->optionCount == 4 && encode_words(*gen, 3, words) &&
            !encode_words(*gen, 4, words),
        "generation limit control accepts 0..3 options only");

  CHECK(kDefCount == 190, "catalog contains 190 settings");
  CHECK(kBlockCount == 21, "catalog uses 21 read blocks");

  bool uniqueIds = true, uniqueAddrs = true, covered = true, kindsOk = true;
  for (size_t i = 0; i < kDefCount; ++i) {
    const Def& a = kDefs[i];
    if (!a.id || !a.id[0] || !a.label || !a.label[0]) uniqueIds = false;
    if ((a.kind == Kind::Enum || a.kind == Kind::Bool) && (!a.options || !a.optionCount))
      kindsOk = false;
    if (a.words < 1 || a.words > 2) kindsOk = false;
    bool inBlock = false;
    for (size_t b = 0; b < kBlockCount; ++b) {
      const Block& bl = kBlocks[b];
      if (a.addr >= bl.start &&
          (uint32_t)a.addr + a.words <= (uint32_t)bl.start + bl.words)
        inBlock = true;
    }
    if (!inBlock) covered = false;
    for (size_t j = i + 1; j < kDefCount; ++j) {
      if (strcmp(a.id, kDefs[j].id) == 0) uniqueIds = false;
      if (a.addr == kDefs[j].addr) uniqueAddrs = false;
    }
  }
  CHECK(kDefCount > 100, "catalog exposes more than 100 settings");
  CHECK(uniqueIds, "catalog ids are unique");
  CHECK(uniqueAddrs, "catalog addresses are unique");
  CHECK(covered, "every catalog address is covered by a read block");
  CHECK(kindsOk, "every enum/bool has options");
  CHECK(find_by_addr(0x2100) == find("work_mode"), "find_by_addr resolves work_mode");

  return failures ? 1 : 0;
}
