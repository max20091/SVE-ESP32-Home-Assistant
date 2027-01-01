#include "settings_catalog.h"

#include <math.h>
#include <string.h>

namespace sve_settings {

// Generated arrays (option lists, kDefs, kBlocks, kGroups).
#include "settings_catalog_data.inc"

const Def* find(const char* id) {
  if (!id) return nullptr;
  for (size_t i = 0; i < kDefCount; ++i) {
    if (strcmp(kDefs[i].id, id) == 0) return &kDefs[i];
  }
  return nullptr;
}

const Def* find_by_addr(uint16_t addr) {
  for (size_t i = 0; i < kDefCount; ++i) {
    if (kDefs[i].addr == addr) return &kDefs[i];
  }
  return nullptr;
}

const char* group_id(Group g) {
  for (size_t i = 0; i < kGroupCount; ++i) {
    if (kGroups[i].group == g) return kGroups[i].id;
  }
  return "unknown";
}

const char* group_label(Group g) {
  for (size_t i = 0; i < kGroupCount; ++i) {
    if (kGroups[i].group == g) return kGroups[i].label;
  }
  return "Other";
}

bool decode_value(const Def& def, uint16_t raw, double* display) {
  if (!display) return false;
  switch (def.kind) {
    case Kind::Number:
      if (!(def.scale > 0)) return false;
      *display = (double)raw / (double)def.scale;
      return true;
    case Kind::Enum:
    case Kind::Bool:
      *display = (double)raw;
      return true;
    case Kind::Time: {
      const unsigned h = (unsigned)raw >> 8;
      const unsigned m = (unsigned)raw & 0xFFu;
      if (h > 23u || m > 59u) return false;
      *display = (double)(h * 60u + m);
      return true;
    }
  }
  return false;
}

bool encode_value(const Def& def, double display, uint16_t* raw) {
  if (!raw || !isfinite(display)) return false;
  switch (def.kind) {
    case Kind::Number: {
      if (!(def.scale > 0)) return false;
      const double scaled = display * (double)def.scale;
      const double rounded = round(scaled);
      if (fabs(scaled - rounded) > 1e-4) return false;
      if (rounded < 0.0 || rounded > 65535.0) return false;
      *raw = (uint16_t)rounded;
      return true;
    }
    case Kind::Enum:
    case Kind::Bool: {
      const double rounded = round(display);
      if (fabs(display - rounded) > 1e-9) return false;
      if (rounded < 0.0 || rounded > 65535.0) return false;
      const uint16_t v = (uint16_t)rounded;
      if (def.options && def.optionCount) {
        bool offered = false;
        for (uint8_t i = 0; i < def.optionCount; ++i) {
          if (def.options[i].value == v) {
            offered = true;
            break;
          }
        }
        if (!offered) return false;
      }
      *raw = v;
      return true;
    }
    case Kind::Time: {
      const double rounded = round(display);
      if (fabs(display - rounded) > 1e-9) return false;
      if (rounded < 0.0 || rounded >= 1440.0) return false;
      const unsigned minutes = (unsigned)rounded;
      *raw = (uint16_t)(((minutes / 60u) << 8) | (minutes % 60u));
      return true;
    }
  }
  return false;
}

}  // namespace sve_settings
