#include "modbus.h"
#include <string.h>

namespace modbus {

uint16_t crc16(const uint8_t* buf, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; ++i) {
    crc ^= buf[i];
    for (int b = 0; b < 8; ++b) {
      if (crc & 1) crc = (uint16_t)((crc >> 1) ^ 0xA001);
      else crc >>= 1;
    }
  }
  return crc;
}

size_t build_request(uint8_t fn, uint16_t start, uint16_t count, uint8_t* out) {
  out[0] = kAddr;
  out[1] = fn;
  out[2] = (uint8_t)(start >> 8);
  out[3] = (uint8_t)(start & 0xFF);
  out[4] = (uint8_t)(count >> 8);
  out[5] = (uint8_t)(count & 0xFF);
  uint16_t crc = crc16(out, 6);
  out[6] = (uint8_t)(crc & 0xFF);  // low first
  out[7] = (uint8_t)(crc >> 8);
  return kRequestLen;
}

size_t build_write_single(uint16_t reg, uint16_t value, uint8_t* out) {
  out[0] = kAddr;
  out[1] = 0x06;
  out[2] = (uint8_t)(reg >> 8);
  out[3] = (uint8_t)(reg & 0xFF);
  out[4] = (uint8_t)(value >> 8);
  out[5] = (uint8_t)(value & 0xFF);
  uint16_t crc = crc16(out, 6);
  out[6] = (uint8_t)(crc & 0xFF);  // low first
  out[7] = (uint8_t)(crc >> 8);
  return kWriteSingleLen;
}

size_t expected_frame_len(const uint8_t* buf, size_t have) {
  if (have < 3) return 0;
  if (buf[0] != kAddr) return 0;
  if (buf[1] & 0x80) return 5;  // exception frame: addr,fn,crc[2] (+code => 5)
  // Function 0x06/0x10 replies are 8-byte echoes: [addr][fn][regHi][regLo]
  // [val/qtyHi][val/qtyLo][crcLo][crcHi]. Their byte 2 is a register address,
  // not a byte count, so the read-response length formula must not be used.
  if (buf[1] == 0x06 || buf[1] == 0x10) return 8;
  uint8_t bc = buf[2];
  size_t total = (size_t)3 + bc + 2;
  if (total > Assembler::kMaxFrame) return 0;
  return total;
}

ParseError parse_response(const uint8_t* buf, size_t len, uint8_t fn_expected, Response* out) {
  if (len < 5) return ParseError::TooShort;
  if (buf[0] != kAddr) return ParseError::BadAddr;
  if (buf[1] != fn_expected) return ParseError::BadFunction;
  uint16_t want = crc16(buf, len - 2);
  uint16_t got = (uint16_t)(buf[len - 2] | (buf[len - 1] << 8));
  if (want != got) return ParseError::BadCrc;
  uint8_t bc = buf[2];
  if ((size_t)bc + 5u != len) return ParseError::BadByteCount;
  out->data = buf + 3;
  out->data_len = bc;
  return ParseError::Ok;
}

ParseError parse_write_echo(const uint8_t* buf, size_t len, uint16_t expected_reg,
                            uint16_t expected_value, uint16_t* reg, uint16_t* value) {
  if (len < 5) return ParseError::TooShort;
  if (buf[0] != kAddr) return ParseError::BadAddr;
  if (buf[1] != 0x06) return ParseError::BadFunction;  // includes exceptions and wrong fn
  if (len != 8) return ParseError::BadByteCount;
  uint16_t want = crc16(buf, len - 2);
  uint16_t got = (uint16_t)(buf[len - 2] | (buf[len - 1] << 8));
  if (want != got) return ParseError::BadCrc;
  const uint16_t got_reg = (uint16_t)((buf[2] << 8) | buf[3]);
  const uint16_t got_value = (uint16_t)((buf[4] << 8) | buf[5]);
  if (reg) *reg = got_reg;
  if (value) *value = got_value;
  if (got_reg != expected_reg || got_value != expected_value) return ParseError::Mismatch;
  return ParseError::Ok;
}

bool Assembler::feed(const uint8_t* chunk, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    if (len_ >= kMaxFrame) { reset(); return false; }
    buf_[len_++] = chunk[i];
    if (expected_ == 0 && len_ >= 3) expected_ = expected_frame_len(buf_, len_);
  }
  return full();
}

}  // namespace modbus
