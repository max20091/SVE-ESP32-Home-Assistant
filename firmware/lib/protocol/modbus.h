#pragma once
#include <stddef.h>
#include <stdint.h>

// Modbus-RTU framing as used by the SVE/Senergytec BLE link (service FF10,
// write characteristic FF11, notify characteristic FF12). Request:
// [addr][fn][startHi][startLo][cntHi][cntLo][crcLo][crcHi]
// Response: [addr][fn][byteCount][data ...][crcLo][crcHi]
// CRC16/MODBUS: poly 0xA001 (reflected), init 0xFFFF, low byte transmitted first.
namespace modbus {

constexpr size_t kRequestLen = 8;
constexpr size_t kWriteSingleLen = 8;
constexpr uint8_t kAddr = 0x01;

uint16_t crc16(const uint8_t* buf, size_t len);

// Writes exactly kRequestLen bytes into out. Returns kRequestLen.
size_t build_request(uint8_t fn, uint16_t start, uint16_t count, uint8_t* out);

// Builds a Modbus function 0x06 write-single-register request:
// [addr][0x06][regHi][regLo][valHi][valLo][crcLo][crcHi].
// The SVE/Senergytec inverter echoes this exact 8-byte frame when the write
// succeeds; the app's setSomeOptions() compares the echoed 16-bit value.
size_t build_write_single(uint16_t reg, uint16_t value, uint8_t* out);

struct Response {
  const uint8_t* data;  // points inside the caller's buffer
  size_t data_len;
};

enum class ParseError : uint8_t {
  Ok = 0,
  TooShort,
  BadCrc,
  BadAddr,
  BadFunction,   // mismatch or error/exception function (fn | 0x80)
  BadByteCount,  // declared byte count != len - 5
  Mismatch,      // write echo register/value differs from the request
};

// Validates a complete, CRC-correct response frame.
ParseError parse_response(const uint8_t* buf, size_t len, uint8_t fn_expected, Response* out);

// Validates an 8-byte function 0x06 echo. On Ok, sets reg/value from the echo.
// An exception response, wrong register/value, bad CRC or short frame is
// rejected with the corresponding ParseError.
ParseError parse_write_echo(const uint8_t* buf, size_t len, uint16_t expected_reg,
                            uint16_t expected_value, uint16_t* reg = nullptr,
                            uint16_t* value = nullptr);

// Total frame length implied by the first 3 bytes of a response, or 0 if the
// header is not yet available/plausible. Used to assemble BLE notify chunks.
size_t expected_frame_len(const uint8_t* buf, size_t have);

// Accumulates GATT notification chunks into one frame. Discards a partial
// frame on reset(); never allocates.
class Assembler {
 public:
  static constexpr size_t kMaxFrame = 320;
  void reset() { len_ = 0; expected_ = 0; }
  size_t size() const { return len_; }
  bool full() const { return len_ > 0 && expected_ == len_; }
  size_t expected() const { return expected_; }
  // Returns true when a complete frame is buffered (see buffer()).
  bool feed(const uint8_t* chunk, size_t n);
  const uint8_t* buffer() const { return buf_; }
  // Drops a frame that will never complete (e.g. after a timeout).
  bool stalled() const { return len_ > 0 && expected_ == 0; }

 private:
  uint8_t buf_[kMaxFrame];
  size_t len_ = 0;
  size_t expected_ = 0;
};

}  // namespace modbus
