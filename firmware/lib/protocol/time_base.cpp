#include "time_base.h"

#include <string.h>

namespace sve_time_base {
namespace {

bool is_leap(uint16_t year) {
  return (year % 4u == 0u && year % 100u != 0u) || (year % 400u == 0u);
}

uint8_t days_in_month(uint16_t year, uint8_t month) {
  static const uint8_t kDays[12] = {31, 28, 31, 30, 31, 30,
                                     31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12) return 0;
  if (month == 2 && is_leap(year)) return 29;
  return kDays[month - 1];
}

bool decode_time(uint16_t word, uint16_t* minutes) {
  const uint16_t hour = word >> 8;
  const uint16_t minute = word & 0xFFu;
  if (hour > 23u || minute > 59u) return false;
  *minutes = (uint16_t)(hour * 60u + minute);
  return true;
}

}  // namespace

bool decode_date(uint16_t raw, Date* out) {
  if (!out || raw == 0) return false;
  const uint16_t year = (uint16_t)(2020u + ((raw >> 9) & 0x1Fu));
  const uint8_t month = (uint8_t)((raw >> 5) & 0x0Fu);
  const uint8_t day = (uint8_t)(raw & 0x1Fu);
  if (day < 1 || day > days_in_month(year, month)) return false;
  out->year = year;
  out->month = month;
  out->day = day;
  return true;
}

bool encode_date(uint16_t year, uint8_t month, uint8_t day, uint16_t* raw) {
  if (!raw || year < 2020u || year > 2051u) return false;
  if (day < 1 || day > days_in_month(year, month)) return false;
  *raw = (uint16_t)(((year - 2020u) << 9) | ((uint16_t)month << 5) | day);
  return true;
}

bool decode_slot(const uint16_t words[kWordsPerSlot], Slot* out) {
  if (!words || !out) return false;
  Slot s;
  memset(&s, 0, sizeof s);
  s.mode = (uint8_t)(words[0] & 0x03u);
  s.cycle = (uint8_t)((words[0] >> 2) & 0x03u);
  s.daysMask = (uint8_t)((words[0] >> 4) & 0x7Fu);
  if (s.mode > 2u || s.cycle > 1u) return false;
  if (!decode_time(words[1], &s.startMinutes) ||
      !decode_time(words[2], &s.endMinutes))
    return false;
  s.powerWatts = ((uint32_t)words[3] << 16) | (uint32_t)words[4];
  s.soc = words[5];
  s.voltageRaw = words[6];
  s.dateRaw = words[7];
  *out = s;
  return true;
}

bool encode_slot(const Slot& slot, uint16_t words[kWordsPerSlot]) {
  if (!words) return false;
  if (slot.mode > 2u || slot.cycle > 1u || slot.daysMask > 0x7Fu) return false;
  if (slot.startMinutes > 1439u || slot.endMinutes > 1439u) return false;
  if (slot.dateRaw != 0) {
    Date date;
    if ((slot.dateRaw & 0xC000u) != 0 || !decode_date(slot.dateRaw, &date))
      return false;
  }
  words[0] = (uint16_t)(slot.mode | (slot.cycle << 2) | (slot.daysMask << 4));
  words[1] = (uint16_t)(((slot.startMinutes / 60u) << 8) |
                        (slot.startMinutes % 60u));
  words[2] = (uint16_t)(((slot.endMinutes / 60u) << 8) |
                        (slot.endMinutes % 60u));
  words[3] = (uint16_t)(slot.powerWatts >> 16);
  words[4] = (uint16_t)(slot.powerWatts & 0xFFFFu);
  words[5] = slot.soc;
  words[6] = slot.voltageRaw;
  words[7] = slot.dateRaw;
  return true;
}

}  // namespace sve_time_base
