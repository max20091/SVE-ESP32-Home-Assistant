#pragma once
#include <stdint.h>

// SolarTouch six-slot time-base scheduler at 0x2600. Each slot is eight
// big-endian 16-bit registers. The layout and packing were verified from the
// app's getTimeBaseControlData/getTimeBaseControlDate helpers and the live
// 0x2600 block (read-only).
namespace sve_time_base {

constexpr uint8_t kSlotCount = 6;
constexpr uint8_t kWordsPerSlot = 8;
constexpr uint16_t kBlockStart = 0x2600;
constexpr uint16_t kBlockWords = kSlotCount * kWordsPerSlot;

// daysMask uses bit 0 for Monday through bit 6 for Sunday, matching register
// word 0 bits 4..10.
struct Slot {
  uint8_t mode;        // 0 close/off, 1 charge, 2 discharge
  uint8_t cycle;       // 0 once, 1 every week
  uint8_t daysMask;
  uint16_t startMinutes;
  uint16_t endMinutes;
  uint32_t powerWatts;
  uint16_t soc;          // raw percent target (word 5)
  uint16_t voltageRaw;   // raw 0.1 V target (word 6)
  uint16_t dateRaw;      // 0 = no date, otherwise packed YYYY-MM-DD
};

struct Date {
  uint16_t year;
  uint8_t month;
  uint8_t day;
};

bool decode_date(uint16_t raw, Date* out);
bool encode_date(uint16_t year, uint8_t month, uint8_t day, uint16_t* raw);

// decode_slot validates the mode, cycle and start/end time. dateRaw is only
// checked by encode_slot; callers can validate it with decode_date.
bool decode_slot(const uint16_t words[kWordsPerSlot], Slot* out);
bool encode_slot(const Slot& slot, uint16_t words[kWordsPerSlot]);

}  // namespace sve_time_base
