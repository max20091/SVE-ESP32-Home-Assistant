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

bool decode_words(const Def& def, const uint16_t* words, double* display) {
  if (!words || !display) return false;
  if (def.words < 1 || def.words > 2) return false;
  if (def.kind == Kind::Number) {
    if (!(def.scale > 0)) return false;
    int64_t raw = 0;
    if (def.words == 1) {
      raw = def.isSigned ? (int64_t)(int16_t)words[0] : (int64_t)words[0];
    } else {
      const uint32_t u = ((uint32_t)words[0] << 16) | (uint32_t)words[1];
      raw = def.isSigned ? (int64_t)(int32_t)u : (int64_t)u;
    }
    *display = (double)raw / (double)def.scale;
    return true;
  }
  if (def.words != 1) return false;
  switch (def.kind) {
    case Kind::Enum:
    case Kind::Bool:
      *display = (double)words[0];
      return true;
    case Kind::Time: {
      const unsigned h = (unsigned)words[0] >> 8;
      const unsigned m = (unsigned)words[0] & 0xFFu;
      if (h > 23u || m > 59u) return false;
      *display = (double)(h * 60u + m);
      return true;
    }
    case Kind::Number:
      break;
  }
  return false;
}

bool encode_words(const Def& def, double display, uint16_t* words) {
  if (!words || !isfinite(display)) return false;
  if (def.words < 1 || def.words > 2) return false;
  switch (def.kind) {
    case Kind::Number: {
      if (!(def.scale > 0)) return false;
      if (def.hasMin && display < (double)def.minValue) return false;
      if (def.hasMax && display > (double)def.maxValue) return false;
      const double scaled = display * (double)def.scale;
      const double rounded = round(scaled);
      if (fabs(scaled - rounded) > 1e-4) return false;
      if (def.words == 1) {
        const double lo = def.isSigned ? -32768.0 : 0.0;
        const double hi = def.isSigned ? 32767.0 : 65535.0;
        if (rounded < lo || rounded > hi) return false;
        if (def.isSigned)
          words[0] = (uint16_t)(int16_t)(int32_t)rounded;
        else
          words[0] = (uint16_t)rounded;
        return true;
      }
      const double lo = def.isSigned ? -2147483648.0 : 0.0;
      const double hi = def.isSigned ? 2147483647.0 : 4294967295.0;
      if (rounded < lo || rounded > hi) return false;
      const uint32_t u = def.isSigned ? (uint32_t)(int32_t)rounded
                                      : (uint32_t)rounded;
      words[0] = (uint16_t)(u >> 16);
      words[1] = (uint16_t)(u & 0xFFFFu);
      return true;
    }
    case Kind::Enum:
    case Kind::Bool: {
      if (def.words != 1) return false;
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
      words[0] = v;
      return true;
    }
    case Kind::Time: {
      if (def.words != 1) return false;
      const double rounded = round(display);
      if (fabs(display - rounded) > 1e-9) return false;
      if (rounded < 0.0 || rounded >= 1440.0) return false;
      const unsigned minutes = (unsigned)rounded;
      words[0] = (uint16_t)(((minutes / 60u) << 8) | (minutes % 60u));
      return true;
    }
  }
  return false;
}

bool decode_value(const Def& def, uint16_t raw, double* display) {
  if (def.words != 1) return false;
  return decode_words(def, &raw, display);
}

bool encode_value(const Def& def, double display, uint16_t* raw) {
  if (!raw || def.words != 1) return false;
  return encode_words(def, display, raw);
}

}  // namespace sve_settings
