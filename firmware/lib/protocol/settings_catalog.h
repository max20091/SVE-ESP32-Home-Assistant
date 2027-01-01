#pragma once
#include <stddef.h>
#include <stdint.h>

// SVE inverter installer settings catalog. The data table is generated from
// protocol/sve-settings-catalog.json by firmware/tools/gen_settings_catalog.py.
namespace sve_settings {

enum class Kind : uint8_t { Number, Enum, Bool, Time };
enum class Group : uint8_t {
  Main,
  TimeOfUse,
  Battery,
  Backup,
  Generator,
  SmartLoad,
  Inverter,
  Grid,
  Protection,
  Parallel,
};

struct Option {
  uint16_t value;
  const char* label;
};

struct Def {
  const char* id;
  const char* label;
  uint16_t addr;
  Kind kind;
  Group group;
  float scale;          // raw = display * scale for Kind::Number
  const char* unit;
  const Option* options;
  uint8_t optionCount;
  bool sensitive;
};

struct Block {
  uint16_t start;
  uint16_t words;
};

struct GroupInfo {
  Group group;
  const char* id;
  const char* label;
};

extern const Def kDefs[];
extern const size_t kDefCount;
extern const Block kBlocks[];
extern const size_t kBlockCount;
extern const GroupInfo kGroups[];
extern const size_t kGroupCount;

const Def* find(const char* id);
const Def* find_by_addr(uint16_t addr);
const char* group_id(Group g);
const char* group_label(Group g);

// Display value <-> raw 16-bit register value. For Kind::Number the display
// value is raw / scale (e.g. 51.2 V for a 0.1 V register). For Kind::Time the
// display value is minutes since midnight; raw is hour*256 + minute.
bool decode_value(const Def& def, uint16_t raw, double* display);
bool encode_value(const Def& def, double display, uint16_t* raw);

}  // namespace sve_settings
