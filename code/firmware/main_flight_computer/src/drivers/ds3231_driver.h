#pragma once

#include <Wire.h>
#include <stdint.h>

namespace rocket {
namespace drivers {

// Direct register driver for DS3231MZ (fixed address 0x68 on I2C_A).
// Uses pure integer civil-calendar <-> Unix epoch conversion (no mktime TZ bugs).
class Ds3231Driver {
 public:
  Ds3231Driver(TwoWire &wire, uint8_t address = 0x68);

  bool begin(bool i2c_addr_conflict);
  bool readUnixSeconds(uint32_t *out_unix_s);
  bool writeUnixSeconds(uint32_t unix_s);
  bool isReady() const { return ready_; }

  static uint32_t civilToUnix(uint16_t year,
                              uint8_t month,
                              uint8_t day,
                              uint8_t hour,
                              uint8_t minute,
                              uint8_t second);
  static void unixToCivil(uint32_t unix_s,
                          uint16_t *year,
                          uint8_t *month,
                          uint8_t *day,
                          uint8_t *hour,
                          uint8_t *minute,
                          uint8_t *second);

 private:
  static uint8_t bcdToBin(uint8_t v) { return static_cast<uint8_t>((v & 0x0F) + ((v >> 4) * 10)); }
  static uint8_t binToBcd(uint8_t v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }

  bool writeRegs(uint8_t reg, const uint8_t *buf, size_t len);
  bool readRegs(uint8_t reg, uint8_t *buf, size_t len);

  TwoWire &wire_;
  uint8_t address_;
  bool ready_ = false;
};

}  // namespace drivers
}  // namespace rocket
