// Host tests for the six-slot 0x2600 time-base scheduler packing.
#include <stdio.h>

#include "../lib/protocol/time_base.h"

static int failures = 0;
#define CHECK(cond, msg)                       \
  do {                                         \
    if (!(cond)) {                             \
      printf("FAIL: %s\n", msg);              \
      ++failures;                              \
    } else {                                   \
      printf("ok: %s\n", msg);                \
    }                                          \
  } while (0)

int main() {
  using namespace sve_time_base;
  Slot slot;
  // Live slot 1 sample: 07F4 0C00 0000 0000 0000 0014 01C2 0000.
  const uint16_t live[8] = {0x07F4, 0x0C00, 0x0000, 0x0000,
                            0x0000, 0x0014, 0x01C2, 0x0000};
  CHECK(decode_slot(live, &slot), "live 0x2600 slot decodes");
  CHECK(slot.mode == 0 && slot.cycle == 1 && slot.daysMask == 0x7F,
        "live mode/cycle/all-days bits match");
  CHECK(slot.startMinutes == 12 * 60 && slot.endMinutes == 0,
        "live start and end times decode");
  CHECK(slot.powerWatts == 0 && slot.soc == 20 && slot.voltageRaw == 450,
        "live power/SOC/voltage words decode");
  CHECK(slot.dateRaw == 0, "zero date means no date");

  Slot charge;
  charge.mode = 1;
  charge.cycle = 1;
  charge.daysMask = (1u << 0) | (1u << 6);  // Monday and Sunday
  charge.startMinutes = 8 * 60 + 30;
  charge.endMinutes = 16 * 60 + 5;
  charge.powerWatts = 0x00012345u;
  charge.soc = 80;
  charge.voltageRaw = 512;
  uint16_t dateRaw = 0;
  CHECK(encode_date(2027, 1, 2, &dateRaw), "encode 2027-01-02");
  CHECK(dateRaw == 0x0E22u, "2027-01-02 packs as 0x0E22");
  charge.dateRaw = dateRaw;
  uint16_t encoded[8] = {0};
  CHECK(encode_slot(charge, encoded), "charge slot encodes");
  CHECK(encoded[0] == 0x0415u, "mode/cycle/weekday bits pack into word 0");
  CHECK(encoded[1] == 0x081Eu && encoded[2] == 0x1005u,
        "start/end times pack as hour*256+minute");
  CHECK(encoded[3] == 0x0001u && encoded[4] == 0x2345u,
        "power stores high word first");
  CHECK(encoded[5] == 80u && encoded[6] == 512u && encoded[7] == 0x0E22u,
        "SOC, voltage and date pack into words 5..7");

  Slot round;
  CHECK(decode_slot(encoded, &round), "encoded charge slot decodes");
  CHECK(round.mode == 1 && round.cycle == 1 && round.daysMask == 0x41u &&
            round.startMinutes == 510 && round.endMinutes == 965 &&
            round.powerWatts == 0x00012345u && round.soc == 80 &&
            round.voltageRaw == 512 && round.dateRaw == 0x0E22u,
        "charge slot round-trips field by field");

  Date date;
  CHECK(decode_date(0x0E22u, &date) && date.year == 2027 && date.month == 1 &&
            date.day == 2,
        "0x0E22 decodes to 2027-01-02");
  CHECK(!decode_date(0, &date), "raw zero date is not a calendar date");
  CHECK(!decode_date((uint16_t)((0u << 9) | (13u << 5) | 1u), &date),
        "month 13 date is rejected");
  CHECK(!decode_date((uint16_t)((0u << 9) | (2u << 5) | 30u), &date),
        "2020-02-30 is rejected");
  CHECK(decode_date((uint16_t)((4u << 9) | (2u << 5) | 29u), &date),
        "2024-02-29 leap day is accepted");

  Slot bad = charge;
  bad.mode = 3;
  CHECK(!encode_slot(bad, encoded), "mode 3 is rejected");
  bad = charge;
  bad.cycle = 2;
  CHECK(!encode_slot(bad, encoded), "cycle 2 is rejected");
  bad = charge;
  bad.startMinutes = 1440;
  CHECK(!encode_slot(bad, encoded), "24:00 is rejected");
  bad = charge;
  bad.dateRaw = (uint16_t)((0u << 9) | (1u << 5) | 32u);
  CHECK(!encode_slot(bad, encoded), "invalid date in slot is rejected");
  uint16_t badWords[8];
  for (int i = 0; i < 8; ++i) badWords[i] = live[i];
  badWords[0] = 0x0003u;
  CHECK(!decode_slot(badWords, &slot), "decoded mode 3 is rejected");
  badWords[0] = 0x07F4u;
  badWords[1] = 0x2460u;
  CHECK(!decode_slot(badWords, &slot), "decoded 36:00 time is rejected");

  return failures ? 1 : 0;
}
