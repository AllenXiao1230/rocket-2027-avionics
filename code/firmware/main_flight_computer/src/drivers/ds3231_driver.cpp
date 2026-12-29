#include "drivers/ds3231_driver.h"

namespace rocket {
namespace drivers {

namespace {

constexpr uint8_t kRegSeconds = 0x00;
constexpr uint8_t kRegStatus = 0x0F;
constexpr uint8_t kStatusOsfBit = 0x80;
constexpr uint32_t kMinValidUnix = 1704067200U;  // 2024-01-01T00:00:00Z

}  // namespace

Ds3231Driver::Ds3231Driver(TwoWire &wire, uint8_t address)
    : wire_(wire), address_(address) {}

bool Ds3231Driver::writeRegs(uint8_t reg, const uint8_t *buf, size_t len) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  for (size_t i = 0; i < len; ++i) {
    wire_.write(buf[i]);
  }
  return wire_.endTransmission() == 0;
}

bool Ds3231Driver::readRegs(uint8_t reg, uint8_t *buf, size_t len) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  if (wire_.endTransmission(false) != 0) {
    return false;
  }
  const size_t got = wire_.requestFrom(static_cast<int>(address_), static_cast<int>(len));
  if (got != len) {
    while (wire_.available() > 0) {
      (void)wire_.read();
    }
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    buf[i] = static_cast<uint8_t>(wire_.read());
  }
  return true;
}

// Howard Hinnant's civil-from-days / days-from-civil algorithm (exact, unsigned-safe).
uint32_t Ds3231Driver::civilToUnix(uint16_t year,
                                   uint8_t month,
                                   uint8_t day,
                                   uint8_t hour,
                                   uint8_t minute,
                                   uint8_t second) {
  int32_t y = static_cast<int32_t>(year);
  const int32_t m = static_cast<int32_t>(month);
  const int32_t d = static_cast<int32_t>(day);
  y -= (m <= 2) ? 1 : 0;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const uint32_t yoe = static_cast<uint32_t>(y - era * 400);
  const uint32_t doy = static_cast<uint32_t>((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
  const uint32_t doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
  const int64_t days = static_cast<int64_t>(era) * 146097LL + static_cast<int64_t>(doe) - 719468LL;
  if (days < 0) {
    return 0;
  }
  return static_cast<uint32_t>(days) * 86400U +
         static_cast<uint32_t>(hour) * 3600U +
         static_cast<uint32_t>(minute) * 60U +
         static_cast<uint32_t>(second);
}

void Ds3231Driver::unixToCivil(uint32_t unix_s,
                               uint16_t *year,
                               uint8_t *month,
                               uint8_t *day,
                               uint8_t *hour,
                               uint8_t *minute,
                               uint8_t *second) {
  const uint32_t secs_of_day = unix_s % 86400U;
  *hour = static_cast<uint8_t>(secs_of_day / 3600U);
  *minute = static_cast<uint8_t>((secs_of_day % 3600U) / 60U);
  *second = static_cast<uint8_t>(secs_of_day % 60U);

  const int64_t z = static_cast<int64_t>(unix_s / 86400U) + 719468LL;
  const int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
  const uint32_t doe = static_cast<uint32_t>(z - era * 146097LL);
  const uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
  const int64_t y = static_cast<int64_t>(yoe) + era * 400LL;
  const uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
  const uint32_t mp = (5U * doy + 2U) / 153U;
  const uint32_t d = doy - (153U * mp + 2U) / 5U + 1U;
  const uint32_t m = mp + (mp < 10U ? 3U : -9U);
  *year = static_cast<uint16_t>(y + (m <= 2U ? 1 : 0));
  *month = static_cast<uint8_t>(m);
  *day = static_cast<uint8_t>(d);
}

bool Ds3231Driver::begin(bool i2c_addr_conflict) {
  ready_ = false;
  if (i2c_addr_conflict) {
    // Do not talk to 0x68 while ICM-42688 conflict is detected.
    return false;
  }
  uint8_t status = 0;
  if (!readRegs(kRegStatus, &status, 1)) {
    return false;
  }
  ready_ = true;
  return true;
}

bool Ds3231Driver::readUnixSeconds(uint32_t *out_unix_s) {
  if (!ready_ || out_unix_s == nullptr) {
    return false;
  }
  uint8_t status = 0;
  if (!readRegs(kRegStatus, &status, 1) || (status & kStatusOsfBit) != 0U) {
    return false;
  }

  uint8_t raw[7] = {0};
  if (!readRegs(kRegSeconds, raw, sizeof(raw))) {
    return false;
  }

  const uint8_t sec = bcdToBin(static_cast<uint8_t>(raw[0] & 0x7F));
  const uint8_t min = bcdToBin(static_cast<uint8_t>(raw[1] & 0x7F));
  const uint8_t hour = (raw[2] & 0x40) != 0
                           ? static_cast<uint8_t>(
                                 (bcdToBin(static_cast<uint8_t>(raw[2] & 0x1F)) % 12) +
                                 ((raw[2] & 0x20) != 0 ? 12 : 0))
                           : bcdToBin(static_cast<uint8_t>(raw[2] & 0x3F));
  const uint8_t day = bcdToBin(static_cast<uint8_t>(raw[4] & 0x3F));
  const uint8_t month = bcdToBin(static_cast<uint8_t>(raw[5] & 0x1F));
  const uint16_t year = static_cast<uint16_t>(2000U + bcdToBin(raw[6]));

  if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || min > 59 || sec > 59) {
    return false;
  }
  const uint32_t ts = civilToUnix(year, month, day, hour, min, sec);
  if (ts < kMinValidUnix) {
    return false;
  }
  *out_unix_s = ts;
  return true;
}

bool Ds3231Driver::writeUnixSeconds(uint32_t unix_s) {
  if (!ready_ || unix_s < kMinValidUnix) {
    return false;
  }
  uint16_t year = 2026;
  uint8_t month = 1, day = 1, hour = 0, minute = 0, second = 0;
  unixToCivil(unix_s, &year, &month, &day, &hour, &minute, &second);
  if (year < 2000 || year > 2099) {
    return false;
  }

  uint8_t buf[7];
  buf[0] = binToBcd(second);
  buf[1] = binToBcd(minute);
  buf[2] = binToBcd(hour);  // 24-hour mode
  buf[3] = 1;               // day-of-week unused
  buf[4] = binToBcd(day);
  buf[5] = binToBcd(month);
  buf[6] = binToBcd(static_cast<uint8_t>(year - 2000));

  if (!writeRegs(kRegSeconds, buf, sizeof(buf))) {
    return false;
  }
  uint8_t status = 0;
  if (readRegs(kRegStatus, &status, 1)) {
    status = static_cast<uint8_t>(status & ~kStatusOsfBit);
    (void)writeRegs(kRegStatus, &status, 1);
  }
  return true;
}

}  // namespace drivers
}  // namespace rocket
