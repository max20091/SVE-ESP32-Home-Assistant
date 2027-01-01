// Host tests for the Modbus-RTU layer, driven by synthetic SVE/Senergytec
// frames built in memory from the documented register values (fixtures.h).
// No real BLE captures exist for this inverter yet.
#include <stdio.h>
#include <string.h>

#include "../lib/protocol/modbus.h"
#include "../src/sve_regs.h"
#include "fixtures.h"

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

static size_t hex2bin(const char* hex, uint8_t* out, size_t cap) {
  size_t n = 0;
  int hi = -1;
  for (const char* p = hex; *p; ++p) {
    int v;
    if (*p >= '0' && *p <= '9') v = *p - '0';
    else if (*p >= 'a' && *p <= 'f') v = *p - 'a' + 10;
    else if (*p >= 'A' && *p <= 'F') v = *p - 'A' + 10;
    else continue;
    if (hi < 0) hi = v;
    else {
      if (n < cap) out[n] = (uint8_t)((hi << 4) | v);
      ++n;
      hi = -1;
    }
  }
  return n;
}

int main() {
  uint8_t built[modbus::kRequestLen];

  // 1. Request builder: 0x03 reads used by the SVE BLE task.
  auto req_is = [&](uint16_t start, uint16_t count, const char* hex) {
    uint8_t want[8];
    size_t wn = hex2bin(hex, want, sizeof want);
    size_t n = modbus::build_request(0x03, start, count, built);
    return n == 8 && wn == 8 && memcmp(built, want, 8) == 0;
  };
  CHECK(req_is(0x1010, 104, "01:03:10:10:00:68:41:21"),
        "build_request(0x03,0x1010,104) = 01 03 10 10 00 68 41 21");
  CHECK(req_is(0x1A00, 48, "01:03:1a:00:00:30:42:c6"),
        "build_request(0x03,0x1A00,48) = 01 03 1a 00 00 30 42 c6");
  CHECK(req_is(0x1300, 126, "01:03:13:00:00:7e:c1:6e"),
        "build_request(0x03,0x1300,126) = 01 03 13 00 00 7e c1 6e");
  CHECK(req_is(0x2000, 55, "01:03:20:00:00:37:0f:dc"),
        "build_request(0x03,0x2000,55) = 01 03 20 00 00 37 0f dc");

  // 2. Synthetic response: 0x1010 x 104.
  svefix::RegMap m = svefix::make_mppt_block();
  uint8_t resp[512];
  size_t resp_len = m.build(resp, sizeof resp);
  CHECK(resp_len == 213, "synthetic 0x1010 response is 213 bytes (3 header + 208 + 2 CRC)");
  CHECK(resp[0] == 0x01 && resp[1] == 0x03 && resp[3 + 0] == (uint8_t)(3524 >> 8) &&
            resp[4] == (uint8_t)(3524 & 0xFF),
        "response header is 01 03 d0 and PV1 voltage is big-endian at data offset 0");

  modbus::Response r{};
  modbus::ParseError err = modbus::parse_response(resp, resp_len, 0x03, &r);
  CHECK(err == modbus::ParseError::Ok, "parse_response accepts the synthetic response");
  if (err != modbus::ParseError::Ok) { printf("parse error %d\n", (int)err); return 1; }
  CHECK(r.data_len == 208 && r.data_len / 2 == 104, "208 data bytes = 104 registers");
  CHECK(r.data == resp + 3, "Response::data points just after the 3-byte header");
  auto u16 = [&](size_t reg) { return (uint16_t)((r.data[reg * 2] << 8) | r.data[reg * 2 + 1]); };
  CHECK(u16(0) == 3524, "register 0 (0x1010) is PV1 voltage raw 3524");
  uint32_t pv1_p = ((uint32_t)r.data[4] << 24) | ((uint32_t)r.data[5] << 16) |
                   ((uint32_t)r.data[6] << 8) | r.data[7];
  CHECK(pv1_p == 29800, "registers 2-3 (0x1012) are PV1 power raw 29800, big-endian u32");

  // 3. Corruptions are rejected.
  CHECK(modbus::parse_response(resp, resp_len - 2, 0x03, &r) != modbus::ParseError::Ok,
        "truncated frame rejected");
  uint8_t bad[512];
  memcpy(bad, resp, resp_len);
  bad[11] ^= 0xFF;
  CHECK(modbus::parse_response(bad, resp_len, 0x03, &r) == modbus::ParseError::BadCrc,
        "bit-flipped payload rejected as BadCrc");
  memcpy(bad, resp, resp_len);
  bad[0] = 0x02;
  CHECK(modbus::parse_response(bad, resp_len, 0x03, &r) == modbus::ParseError::BadAddr,
        "wrong slave id rejected as BadAddr");
  CHECK(modbus::parse_response(resp, resp_len, 0x04, &r) == modbus::ParseError::BadFunction,
        "wrong function code rejected as BadFunction");
  // Same frame, valid CRC, but declared byte count off by one -> BadByteCount.
  memcpy(bad, resp, resp_len);
  bad[2] = (uint8_t)(bad[2] + 1);
  {
    uint16_t crc = modbus::crc16(bad, resp_len - 2);
    bad[resp_len - 2] = (uint8_t)(crc & 0xFF);
    bad[resp_len - 1] = (uint8_t)(crc >> 8);
  }
  CHECK(modbus::parse_response(bad, resp_len, 0x03, &r) == modbus::ParseError::BadByteCount,
        "declared byte count mismatch rejected as BadByteCount");

  // 4. Assembler reassembles 20-byte BLE notifications into one frame.
  modbus::Assembler as;
  bool done = false;
  size_t chunks = 0;
  for (size_t off = 0; off < resp_len && !done; off += 20) {
    size_t n = (resp_len - off > 20) ? 20 : resp_len - off;
    done = as.feed(resp + off, n);
    ++chunks;
  }
  CHECK(done && as.size() == resp_len, "assembler reassembles 20-byte chunks into the 213-byte frame");
  CHECK(as.expected() == resp_len, "assembler predicts total length from the 3-byte header");
  CHECK(memcmp(as.buffer(), resp, resp_len) == 0, "assembled bytes are identical to the built frame");
  printf("     (%zu notifications of <=20 bytes)\n", chunks);

  // 5. A stalled partial frame is detectable (BLE timeout path).
  modbus::Assembler partial;
  partial.feed(resp, 4);
  CHECK(!partial.full() && partial.expected() == resp_len,
        "partial frame reports expected length but not full");
  CHECK(!partial.stalled(), "4-byte partial frame is not marked stalled yet");
  modbus::Assembler junk;
  junk.feed((const uint8_t*)"\x02\x03\x00", 3);
  CHECK(junk.stalled(), "non-matching header becomes stalled (length 0)");

  // 6. Largest planned block (0x1300 x 126 words = 257 bytes) also fits the
  //    assembler and reassembles across 20-byte notifications.
  svefix::RegMap flow = svefix::make_flow_block();
  uint8_t flowframe[512];
  size_t flow_len = flow.build(flowframe, sizeof flowframe);
  CHECK(flow_len == 257, "0x1300 x 126 response is 257 bytes");
  CHECK(modbus::parse_response(flowframe, flow_len, 0x03, &r) == modbus::ParseError::Ok &&
            r.data_len == 252,
        "126-word flow response parses (252 data bytes)");
  modbus::Assembler as2;
  done = false;
  for (size_t off = 0; off < flow_len && !done; off += 20) {
    size_t n = (flow_len - off > 20) ? 20 : flow_len - off;
    done = as2.feed(flowframe + off, n);
  }
  CHECK(done && as2.size() == flow_len, "assembler handles the 257-byte flow frame");

  // 7. reset() must drop the previous frame length; otherwise the next read
  //    of a different size is declared complete at the old expected length.
  as2.reset();
  svefix::RegMap base = svefix::make_base_block();
  uint8_t baseframe[256];
  size_t base_len = base.build(baseframe, sizeof baseframe);
  done = false;
  for (size_t off = 0; off < base_len && !done; off += 20) {
    size_t n = (base_len - off > 20) ? 20 : base_len - off;
    done = as2.feed(baseframe + off, n);
  }
  CHECK(base_len != flow_len, "base and flow frames differ in length");
  CHECK(done && as2.size() == base_len,
        "assembler accepts a different-sized frame after reset()");

  // 8. Function 0x06 write requests and echo frames.
  uint8_t wreq[modbus::kWriteSingleLen];
  CHECK(modbus::build_write_single(0x2119, 90, wreq) == 8,
        "build_write_single returns 8 bytes");
  {
    const uint8_t want[8] = {0x01, 0x06, 0x21, 0x19, 0x00, 0x5A, 0x00, 0x00};
    uint8_t frame[8];
    memcpy(frame, want, 8);
    uint16_t crc = modbus::crc16(frame, 6);
    frame[6] = (uint8_t)(crc & 0xFF);
    frame[7] = (uint8_t)(crc >> 8);
    CHECK(memcmp(wreq, frame, 8) == 0,
          "build_write_single(0x2119,90) has the 01 06 21 19 00 5A + CRC layout");
    modbus::Assembler wa;
    wa.feed(frame, 4);
    CHECK(wa.expected() == 8 && !wa.full(), "assembler predicts 8 bytes for a 0x06 echo");
    wa.feed(frame + 4, 4);
    CHECK(wa.full(), "assembler completes a fragmented 0x06 echo");
    uint16_t er = 0, ev = 0;
    CHECK(modbus::parse_write_echo(wa.buffer(), wa.size(), 0x2119, 90, &er, &ev) ==
              modbus::ParseError::Ok && er == 0x2119 && ev == 90,
          "parse_write_echo accepts a matching 0x06 echo");
    CHECK(modbus::parse_write_echo(wa.buffer(), wa.size(), 0x2119, 91) !=
              modbus::ParseError::Ok,
          "parse_write_echo rejects a different echoed value");
    uint8_t badw[8];
    memcpy(badw, wa.buffer(), 8);
    badw[7] ^= 0xFF;
    CHECK(modbus::parse_write_echo(badw, 8, 0x2119, 90) == modbus::ParseError::BadCrc,
          "parse_write_echo rejects a bad CRC");
    uint8_t exc[5] = {0x01, 0x86, 0x02, 0x00, 0x00};
    uint16_t ecrc = modbus::crc16(exc, 3);
    exc[3] = (uint8_t)(ecrc & 0xFF);
    exc[4] = (uint8_t)(ecrc >> 8);
    CHECK(modbus::parse_write_echo(exc, 5, 0x2119, 90) == modbus::ParseError::BadFunction,
          "parse_write_echo rejects a Modbus exception (0x86)");
  }

  printf(failures ? "\n%d FAILURE(S)\n" : "\nall tests passed\n", failures);
  return failures ? 1 : 0;
}
