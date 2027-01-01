#include "settings_service.h"

#include <Arduino.h>
#include <ctype.h>
#include <esp_system.h>
#include <math.h>
#include <string.h>

#include "ble_links.h"
#include "config.h"
#include "security_utils.h"
#include "settings_catalog.h"
#include "time_base.h"

namespace settings {
namespace {

constexpr uint16_t kPasswordAddr = 0x303F;
constexpr uint16_t kPasswordWords = 8;    // 16 ASCII bytes
constexpr size_t kTokenLen = 32;
constexpr size_t kMaxDefs = 256;
constexpr size_t kMaxBlockWords = 125;
constexpr size_t kMaxDefWords = 2;
constexpr uint16_t kCapacityModeAddr = 0x2124;
constexpr uint16_t kTimeBaseControlAddr = 0x214C;

char g_token[kTokenLen + 1] = {0};
uint32_t g_token_last_ms = 0;
uint8_t g_fail_count = 0;
uint8_t g_lockout_level = 0;
uint32_t g_last_fail_ms = 0;
uint32_t g_lockout_until = 0;

void random_token(char* out) {
  static const char hex[] = "0123456789abcdef";
  for (size_t i = 0; i < kTokenLen; i += 2) {
    const uint32_t r = esp_random();
    out[i] = hex[(r >> 4) & 0x0F];
    out[i + 1] = hex[r & 0x0F];
  }
  out[kTokenLen] = 0;
}

void trim_ascii(const char* in, char* out, size_t cap) {
  if (!cap) return;
  out[0] = 0;
  if (!in) return;
  while (*in && isspace((unsigned char)*in)) ++in;
  const char* end = in + strlen(in);
  while (end > in && isspace((unsigned char)end[-1])) --end;
  size_t n = (size_t)(end - in);
  if (n >= cap) n = cap - 1;
  memcpy(out, in, n);
  out[n] = 0;
}

// Matches the app's getAscii(): drop NUL bytes from the 16-byte field, then
// trim whitespace so both the user input and stored value compare cleanly.
bool password_from_words(const uint16_t* words, char* out, size_t cap) {
  if (!cap) return false;
  out[0] = 0;
  char raw[kPasswordWords * 2 + 1];
  size_t n = 0;
  for (size_t i = 0; i < kPasswordWords; ++i) {
    const char hi = (char)(words[i] >> 8);
    const char lo = (char)(words[i] & 0xFF);
    if (hi) raw[n++] = hi;
    if (lo) raw[n++] = lo;
  }
  raw[n] = 0;
  trim_ascii(raw, out, cap);
  return out[0] != 0;
}

bool token_valid(const char* token, bool touch) {
  if (!g_token[0] || !token || strlen(token) != kTokenLen) return false;
  if (!sve_security::constant_time_equal(token, g_token)) return false;
  const uint32_t now = millis();
  if ((uint32_t)(now - g_token_last_ms) > SETTINGS_SESSION_IDLE_MS) {
    g_token[0] = 0;
    return false;
  }
  if (touch) g_token_last_ms = now;
  return true;
}

void record_failure(uint32_t now) {
  if (g_last_fail_ms &&
      (int32_t)(now - g_last_fail_ms) > SETTINGS_UNLOCK_FAIL_RESET_MS) {
    g_fail_count = 0;
    g_lockout_level = 0;
  }
  g_last_fail_ms = now;
  if (++g_fail_count >= SETTINGS_UNLOCK_MAX_FAILS) {
    g_fail_count = 0;
    uint32_t lockout = SETTINGS_UNLOCK_LOCKOUT_MS;
    for (uint8_t i = 0; i < g_lockout_level && lockout < SETTINGS_UNLOCK_MAX_LOCKOUT_MS; ++i)
      lockout *= 2u;
    if (lockout > SETTINGS_UNLOCK_MAX_LOCKOUT_MS) lockout = SETTINGS_UNLOCK_MAX_LOCKOUT_MS;
    g_lockout_until = now + lockout;
    if (g_lockout_level < 8) ++g_lockout_level;
  }
}

uint32_t read_timeout_for(uint16_t words) {
  const uint32_t t = 350u + (uint32_t)words * 9u;
  return t > 2000u ? 2000u : t;
}

const sve_settings::Block* block_for(uint16_t addr) {
  for (size_t i = 0; i < sve_settings::kBlockCount; ++i) {
    const sve_settings::Block& b = sve_settings::kBlocks[i];
    if (addr >= b.start && addr < (uint16_t)(b.start + b.words)) return &b;
  }
  return nullptr;
}

const char* kind_name(sve_settings::Kind k) {
  switch (k) {
    case sve_settings::Kind::Number: return "number";
    case sve_settings::Kind::Enum: return "enum";
    case sve_settings::Kind::Bool: return "bool";
    case sve_settings::Kind::Time: return "time";
  }
  return "number";
}

bool parse_date_text(const char* text, uint16_t* raw) {
  if (!raw) return false;
  if (!text || !*text || strcmp(text, "--") == 0) {
    *raw = 0;
    return true;
  }
  if (strlen(text) != 10 || text[4] != '-' || text[7] != '-') return false;
  for (size_t i = 0; i < 10; ++i) {
    if (i == 4 || i == 7) continue;
    if (text[i] < '0' || text[i] > '9') return false;
  }
  const unsigned year = (unsigned)(text[0] - '0') * 1000u +
                        (unsigned)(text[1] - '0') * 100u +
                        (unsigned)(text[2] - '0') * 10u +
                        (unsigned)(text[3] - '0');
  const unsigned month = (unsigned)(text[5] - '0') * 10u +
                         (unsigned)(text[6] - '0');
  const unsigned day = (unsigned)(text[8] - '0') * 10u +
                       (unsigned)(text[9] - '0');
  uint16_t packed = 0;
  if (!sve_time_base::encode_date((uint16_t)year, (uint8_t)month,
                                  (uint8_t)day, &packed))
    return false;
  *raw = packed;
  return true;
}

void addSchedulerSlot(JsonArray& slots, uint8_t index, const uint16_t* words) {
  const uint8_t base = (uint8_t)(index * sve_time_base::kWordsPerSlot);
  JsonObject o = slots.add<JsonObject>();
  o["slot"] = (unsigned)index + 1u;
  sve_time_base::Slot slot;
  if (!sve_time_base::decode_slot(&words[base], &slot)) {
    o["available"] = false;
    o["error"] = "decode_failed";
    return;
  }
  sve_time_base::Date date;
  const bool hasDate = slot.dateRaw != 0;
  if (hasDate && !sve_time_base::decode_date(slot.dateRaw, &date)) {
    o["available"] = false;
    o["error"] = "decode_failed";
    o["date_raw"] = slot.dateRaw;
    return;
  }
  o["available"] = true;
  o["mode"] = slot.mode;
  o["cycle"] = slot.cycle;
  JsonArray days = o["days"].to<JsonArray>();
  for (uint8_t d = 0; d < 7; ++d) {
    if (slot.daysMask & (uint8_t)(1u << d)) days.add(d);
  }
  o["start_minutes"] = slot.startMinutes;
  o["end_minutes"] = slot.endMinutes;
  o["power_watts"] = slot.powerWatts;
  o["soc"] = slot.soc;
  o["voltage"] = (double)slot.voltageRaw / 10.0;
  if (hasDate) {
    char text[12];
    snprintf(text, sizeof text, "%04u-%02u-%02u", (unsigned)date.year,
             (unsigned)date.month, (unsigned)date.day);
    o["date"] = String(text);
  } else {
    o["date"] = "";
  }
  o["date_raw"] = slot.dateRaw;
}

}  // namespace

Result unlock(const char* password, char* tokenOut, size_t tokenCap,
              uint32_t* retryAfterSec) {
  if (retryAfterSec) *retryAfterSec = 0;
  const uint32_t now = millis();
  if (g_lockout_until && (int32_t)(g_lockout_until - now) > 0) {
    if (retryAfterSec) *retryAfterSec = (g_lockout_until - now + 999u) / 1000u;
    return Result::RateLimited;
  }
  if (!password || !tokenOut || tokenCap < kTokenLen + 1) return Result::BadPassword;

  char typed[65];
  trim_ascii(password, typed, sizeof typed);
  if (!typed[0]) {
    record_failure(now);
    return Result::BadPassword;
  }

  bool ok = false;
  const char* localOverride = SECRET_WEB_SETTINGS_PASS;
  if (localOverride[0] && sve_security::constant_time_equal(typed, localOverride)) {
    ok = true;
  } else {
    uint16_t words[kPasswordWords] = {0};
    if (!ble_inverter_read_registers(kPasswordAddr, kPasswordWords, words, 1200))
      return Result::Offline;
    char stored[33];
    if (password_from_words(words, stored, sizeof stored) &&
        sve_security::constant_time_equal(typed, stored))
      ok = true;
  }

  if (!ok) {
    record_failure(now);
    return Result::BadPassword;
  }

  g_fail_count = 0;
  g_lockout_level = 0;
  g_last_fail_ms = 0;
  g_lockout_until = 0;
  random_token(tokenOut);
  memcpy(g_token, tokenOut, kTokenLen + 1);
  g_token_last_ms = now;
  return Result::Ok;
}

bool lock(const char* token) {
  if (token && g_token[0] && strlen(token) == kTokenLen &&
      sve_security::constant_time_equal(token, g_token)) {
    g_token[0] = 0;
    g_token_last_ms = 0;
    return true;
  }
  return false;
}

bool sessionActive(const char* token) { return token_valid(token, false); }

Result read(const char* token, JsonDocument& doc) {
  if (!token_valid(token, true)) return Result::Locked;
  if (!ble_status().inv_connected) return Result::Offline;

  const size_t n = sve_settings::kDefCount;
  if (n > kMaxDefs) return Result::ReadFailed;
  uint16_t raw[kMaxDefs][kMaxDefWords];
  uint8_t state[kMaxDefs];   // 0 unread, 1 raw read, 2 decoded ok
  memset(raw, 0, sizeof raw);
  memset(state, 0, sizeof state);

  doc.clear();
  JsonArray blockErrors = doc["block_errors"].to<JsonArray>();
  uint16_t buf[kMaxBlockWords];
  bool anyBlockOk = false;

  for (size_t bi = 0; bi < sve_settings::kBlockCount; ++bi) {
    const sve_settings::Block& b = sve_settings::kBlocks[bi];
    if (!b.words || b.words > kMaxBlockWords) continue;
    if (!ble_inverter_read_registers(b.start, b.words, buf, read_timeout_for(b.words))) {
      const BleStatus st = ble_status();
      JsonObject e = blockErrors.add<JsonObject>();
      e["start"] = b.start;
      e["words"] = b.words;
      char blk[16];
      snprintf(blk, sizeof blk, "0x%04X/%u", (unsigned)b.start, (unsigned)b.words);
      e["block"] = String(blk);
      e["error"] = "read_failed";
      e["detail"] = String(st.inv_cmd_last);
      Serial.printf("SETTINGS: block 0x%04X/%u read failed (%s)\n", (unsigned)b.start, (unsigned)b.words, st.inv_cmd_last);
      continue;
    }
    anyBlockOk = true;
    for (size_t i = 0; i < n; ++i) {
      const sve_settings::Def& d = sve_settings::kDefs[i];
      const uint16_t a = d.addr;
      if (d.words < 1 || d.words > kMaxDefWords) continue;
      const uint32_t end = (uint32_t)a + d.words;
      if (a >= b.start && end <= (uint32_t)b.start + b.words) {
        for (uint8_t w = 0; w < d.words; ++w)
          raw[i][w] = buf[a - b.start + w];
        state[i] = 1;
      }
    }
  }
  if (!anyBlockOk) return Result::ReadFailed;

  doc["ok"] = true;
  doc["locked"] = false;
  doc["inverter_connected"] = ble_status().inv_connected;
  JsonArray groups = doc["groups"].to<JsonArray>();
  for (size_t i = 0; i < sve_settings::kGroupCount; ++i) {
    JsonObject g = groups.add<JsonObject>();
    g["id"] = sve_settings::kGroups[i].id;
    g["label"] = sve_settings::kGroups[i].label;
  }
  JsonArray arr = doc["settings"].to<JsonArray>();
  for (size_t i = 0; i < n; ++i) {
    const sve_settings::Def& d = sve_settings::kDefs[i];
    JsonObject o = arr.add<JsonObject>();
    o["id"] = d.id;
    o["label"] = d.label;
    o["group"] = sve_settings::group_id(d.group);
    o["group_label"] = sve_settings::group_label(d.group);
    o["type"] = kind_name(d.kind);
    o["unit"] = d.unit ? d.unit : "";
    o["sensitive"] = d.sensitive;

    bool available = false;
    double value = 0.0;
    if (state[i] == 1 && sve_settings::decode_words(d, raw[i], &value)) {
      available = true;
      state[i] = 2;
    }
    o["available"] = available;
    if (available) {
      if (d.kind == sve_settings::Kind::Number) {
        o["value"] = value;
        o["step"] = d.scale > 0 ? 1.0 / (double)d.scale : 1.0;
      } else {
        o["value"] = (long)lround(value);
        if (d.kind == sve_settings::Kind::Time) o["step"] = 1;
      }
    } else {
      o["error"] = state[i] == 1 ? "decode_failed" : "read_failed";
    }
    if (d.hasMin) o["min"] = d.minValue;
    if (d.hasMax) o["max"] = d.maxValue;

    if (d.options && d.optionCount) {
      JsonArray opts = o["options"].to<JsonArray>();
      for (uint8_t j = 0; j < d.optionCount; ++j) {
        JsonObject opt = opts.add<JsonObject>();
        opt["value"] = d.options[j].value;
        opt["label"] = d.options[j].label;
      }
    }
  }
  return Result::Ok;
}

Result write(const char* token, const char* id, double value, double* readback) {
  if (!token_valid(token, true)) return Result::Locked;
  if (!isfinite(value)) return Result::InvalidValue;
  const sve_settings::Def* d = sve_settings::find(id);
  if (!d) return Result::InvalidId;

  uint16_t encoded[kMaxDefWords] = {0, 0};
  if (d->words < 1 || d->words > kMaxDefWords) return Result::InvalidValue;
  if (!sve_settings::encode_words(*d, value, encoded)) return Result::InvalidValue;
  if (!ble_status().inv_connected) return Result::Offline;

  const sve_settings::Block* b = block_for(d->addr);
  if (!b || !b->words || b->words > kMaxBlockWords) return Result::WriteFailed;
  if ((uint32_t)d->addr + d->words > (uint32_t)b->start + b->words)
    return Result::WriteFailed;
  const size_t offset = (size_t)(d->addr - b->start);
  uint16_t buf[kMaxBlockWords];

  if (d->words == 1) {
    if (!ble_inverter_write_register(d->addr, encoded[0], 1000)) {
      Serial.printf("SETTINGS: write %s failed\n", id);
      return Result::WriteFailed;
    }
    if (!ble_inverter_read_registers(b->start, b->words, buf, read_timeout_for(b->words))) {
      Serial.printf("SETTINGS: readback %s failed (write may have applied)\n", id);
      return Result::WriteFailed;
    }
    if (buf[offset] != encoded[0]) {
      Serial.printf("SETTINGS: readback %s got 0x%04X want 0x%04X\n",
                    id, (unsigned)buf[offset], (unsigned)encoded[0]);
      return Result::WriteFailed;
    }
  } else {
    // Multiword values are written high word first. Read the block first so
    // only words that actually change are sent to the inverter.
    if (!ble_inverter_read_registers(b->start, b->words, buf, read_timeout_for(b->words))) {
      Serial.printf("SETTINGS: pre-read %s failed\n", id);
      return Result::WriteFailed;
    }
    bool wrote = false;
    for (uint8_t w = 0; w < d->words; ++w) {
      if (buf[offset + w] == encoded[w]) continue;
      if (!ble_inverter_write_register((uint16_t)(d->addr + w), encoded[w], 1000)) {
        Serial.printf("SETTINGS: write %s word %u failed\n", id, (unsigned)w);
        return Result::WriteFailed;
      }
      wrote = true;
    }
    if (wrote &&
        !ble_inverter_read_registers(b->start, b->words, buf, read_timeout_for(b->words))) {
      Serial.printf("SETTINGS: readback %s failed (write may have applied)\n", id);
      return Result::WriteFailed;
    }
    for (uint8_t w = 0; w < d->words; ++w) {
      if (buf[offset + w] != encoded[w]) {
        Serial.printf("SETTINGS: readback %s word %u got 0x%04X want 0x%04X\n",
                      id, (unsigned)w, (unsigned)buf[offset + w], (unsigned)encoded[w]);
        return Result::WriteFailed;
      }
    }
  }

  double display = 0.0;
  if (!sve_settings::decode_words(*d, &buf[offset], &display)) return Result::WriteFailed;
  if (readback) *readback = display;
  Serial.printf("SETTINGS: %s ok\n", id);
  return Result::Ok;
}

Result readScheduler(const char* token, JsonDocument& doc) {
  if (!token_valid(token, true)) return Result::Locked;
  if (!ble_status().inv_connected) return Result::Offline;

  uint16_t words[sve_time_base::kBlockWords];
  if (!ble_inverter_read_registers(sve_time_base::kBlockStart,
                                   sve_time_base::kBlockWords, words,
                                   read_timeout_for(sve_time_base::kBlockWords)))
    return Result::ReadFailed;

  int capacityMode = -1;
  int timeBaseControl = -1;
  uint16_t aux = 0;
  if (ble_inverter_read_registers(kCapacityModeAddr, 1, &aux, read_timeout_for(1)))
    capacityMode = (int)aux;
  if (ble_inverter_read_registers(kTimeBaseControlAddr, 1, &aux, read_timeout_for(1)))
    timeBaseControl = (int)aux;

  doc.clear();
  doc["ok"] = true;
  doc["locked"] = false;
  doc["available"] = true;
  doc["capacity_mode"] = capacityMode;
  doc["time_base_control"] = timeBaseControl;
  JsonArray slots = doc["slots"].to<JsonArray>();
  for (uint8_t i = 0; i < sve_time_base::kSlotCount; ++i)
    addSchedulerSlot(slots, i, words);
  return Result::Ok;
}

Result writeScheduler(const char* token, JsonDocument& request,
                      JsonDocument& response) {
  if (!token_valid(token, true)) return Result::Locked;
  if (!ble_status().inv_connected) return Result::Offline;
  if (!request.is<JsonObject>()) return Result::InvalidValue;
  JsonObject in = request.as<JsonObject>();
  if (!in.containsKey("slot") || !in["slot"].is<int>())
    return Result::InvalidId;
  const int slotNumber = in["slot"].as<int>();
  if (slotNumber < 1 || slotNumber > (int)sve_time_base::kSlotCount)
    return Result::InvalidId;
  const uint8_t index = (uint8_t)(slotNumber - 1);

  uint16_t words[sve_time_base::kBlockWords];
  if (!ble_inverter_read_registers(sve_time_base::kBlockStart,
                                   sve_time_base::kBlockWords, words,
                                   read_timeout_for(sve_time_base::kBlockWords)))
    return Result::ReadFailed;
  const uint8_t base = (uint8_t)(index * sve_time_base::kWordsPerSlot);
  sve_time_base::Slot desired;
  if (!sve_time_base::decode_slot(&words[base], &desired))
    return Result::ReadFailed;
  bool provided = false;

  if (in.containsKey("mode")) {
    provided = true;
    if (!in["mode"].is<int>()) return Result::InvalidValue;
    const int v = in["mode"].as<int>();
    if (v < 0 || v > 2) return Result::InvalidValue;
    desired.mode = (uint8_t)v;
  }
  if (in.containsKey("cycle")) {
    provided = true;
    if (!in["cycle"].is<int>()) return Result::InvalidValue;
    const int v = in["cycle"].as<int>();
    if (v < 0 || v > 1) return Result::InvalidValue;
    desired.cycle = (uint8_t)v;
  }
  if (in.containsKey("days")) {
    provided = true;
    if (!in["days"].is<JsonArrayConst>()) return Result::InvalidValue;
    uint8_t mask = 0;
    for (JsonVariantConst value : in["days"].as<JsonArrayConst>()) {
      if (!value.is<int>()) return Result::InvalidValue;
      const int d = value.as<int>();
      if (d < 0 || d > 6) return Result::InvalidValue;
      mask = (uint8_t)(mask | (1u << d));
    }
    desired.daysMask = mask;
  }
  if (in.containsKey("start_minutes")) {
    provided = true;
    if (!in["start_minutes"].is<int>()) return Result::InvalidValue;
    const int v = in["start_minutes"].as<int>();
    if (v < 0 || v > 1439) return Result::InvalidValue;
    desired.startMinutes = (uint16_t)v;
  }
  if (in.containsKey("end_minutes")) {
    provided = true;
    if (!in["end_minutes"].is<int>()) return Result::InvalidValue;
    const int v = in["end_minutes"].as<int>();
    if (v < 0 || v > 1439) return Result::InvalidValue;
    desired.endMinutes = (uint16_t)v;
  }
  if (in.containsKey("power_watts")) {
    provided = true;
    if (!in["power_watts"].is<double>()) return Result::InvalidValue;
    const double power = in["power_watts"].as<double>();
    if (!isfinite(power) || power < 0.0 || power > 4294967295.0 ||
        power != floor(power))
      return Result::InvalidValue;
    desired.powerWatts = (uint32_t)power;
  }
  if (in.containsKey("soc")) {
    provided = true;
    if (!in["soc"].is<double>()) return Result::InvalidValue;
    const double soc = in["soc"].as<double>();
    if (!isfinite(soc) || soc < 0.0 || soc > 100.0 || soc != floor(soc))
      return Result::InvalidValue;
    desired.soc = (uint16_t)soc;
  }
  if (in.containsKey("voltage")) {
    provided = true;
    if (!in["voltage"].is<double>()) return Result::InvalidValue;
    const double voltage = in["voltage"].as<double>();
    if (!isfinite(voltage) || voltage < 0.0 || voltage > 6553.5)
      return Result::InvalidValue;
    const double scaled = voltage * 10.0;
    const double rounded = round(scaled);
    if (fabs(scaled - rounded) > 1e-4 || rounded < 0.0 || rounded > 65535.0)
      return Result::InvalidValue;
    desired.voltageRaw = (uint16_t)rounded;
  }
  if (in.containsKey("date")) {
    provided = true;
    uint16_t raw = 0;
    if (in["date"].isNull()) {
      raw = 0;
    } else if (in["date"].is<const char*>()) {
      if (!parse_date_text(in["date"].as<const char*>(), &raw))
        return Result::InvalidValue;
    } else {
      return Result::InvalidValue;
    }
    desired.dateRaw = raw;
  }
  if (!provided) return Result::InvalidValue;

  uint16_t target[sve_time_base::kWordsPerSlot];
  if (!sve_time_base::encode_slot(desired, target))
    return Result::InvalidValue;

  bool wrote = false;
  for (uint8_t w = 0; w < sve_time_base::kWordsPerSlot; ++w) {
    if (words[base + w] == target[w]) continue;
    const uint16_t addr =
        (uint16_t)(sve_time_base::kBlockStart + base + w);
    if (!ble_inverter_write_register(addr, target[w], 1000)) {
      Serial.printf("SCHEDULER: write slot %d word %u failed\n", slotNumber,
                    (unsigned)w);
      return Result::WriteFailed;
    }
    wrote = true;
  }
  if (wrote) {
    if (!ble_inverter_read_registers(sve_time_base::kBlockStart,
                                     sve_time_base::kBlockWords, words,
                                     read_timeout_for(sve_time_base::kBlockWords))) {
      Serial.printf("SCHEDULER: readback slot %d failed (write may have applied)\n",
                    slotNumber);
      return Result::WriteFailed;
    }
    for (uint8_t w = 0; w < sve_time_base::kWordsPerSlot; ++w) {
      if (words[base + w] != target[w]) {
        Serial.printf("SCHEDULER: readback slot %d word %u got 0x%04X want 0x%04X\n",
                      slotNumber, (unsigned)w, (unsigned)words[base + w],
                      (unsigned)target[w]);
        return Result::WriteFailed;
      }
    }
  }
  response.clear();
  response["ok"] = true;
  JsonArray slots = response["slots"].to<JsonArray>();
  addSchedulerSlot(slots, index, words);
  Serial.printf("SCHEDULER: slot %d ok\n", slotNumber);
  return Result::Ok;
}

const char* errorName(Result r) {
  switch (r) {
    case Result::Ok: return "ok";
    case Result::Locked: return "locked";
    case Result::BadPassword: return "bad_password";
    case Result::RateLimited: return "rate_limited";
    case Result::Offline: return "inverter_offline";
    case Result::ReadFailed: return "read_failed";
    case Result::InvalidId: return "invalid_id";
    case Result::InvalidValue: return "invalid_value";
    case Result::WriteFailed: return "write_failed";
  }
  return "error";
}

}  // namespace settings
