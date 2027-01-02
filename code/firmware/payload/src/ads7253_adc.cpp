#include "ads7253_adc.h"

#include <Arduino.h>

namespace rocket {
namespace payload {

namespace {
constexpr uint32_t kAdcSpiHz = 4000000U;
// ADS8353IPW: 16-bit single SDO_A (48-CLK), 0-Vref range, internal 2.5 V ref.
// ADS7253:    12-bit single SDO_A (32-CLK), 0-Vref range, internal 2.5 V ref.
#if defined(PAYLOAD_USE_ADS8353) && (PAYLOAD_USE_ADS8353 == 1)
constexpr uint16_t kCfrValue = 0x8440U;
constexpr bool kUseAds8353 = true;
#else
constexpr uint16_t kCfrValue = 0x8C40U;
constexpr bool kUseAds8353 = false;
#endif
constexpr uint16_t kCmdReadCfr = 0x3000U;
constexpr uint16_t kCmdWriteRefDacA = 0x9FF8U;
constexpr uint16_t kCmdWriteRefDacB = 0xAFF8U;
constexpr uint16_t kCmdReadRefDacA = 0x1000U;
constexpr uint16_t kCmdReadRefDacB = 0x2000U;
constexpr uint16_t expectedRead(uint16_t write) {
  // TI SBAS584B, Tables 9-10. Check register tag AND data, including reserved bits.
  return ((write & 0xF000U) == 0x8000U ? kCmdReadCfr : (write & 0x3000U)) | (write & 0x0FFFU);
}
}  // namespace

Ads7253Adc::Ads7253Adc(SPIClass &spi, int sck, int miso, int mosi, int cs)
    : spi_(spi), sck_(sck), miso_(miso), mosi_(mosi), cs_(cs) {}

void Ads7253Adc::writeReg16(uint16_t cmd, uint16_t data) {
  spi_.beginTransaction(SPISettings(kAdcSpiHz, MSBFIRST, SPI_MODE1));
  digitalWrite(cs_, LOW);
  (void)spi_.transfer16(cmd);
  (void)spi_.transfer16(data);
  (void)spi_.transfer16(0x0000U);
  digitalWrite(cs_, HIGH);
  spi_.endTransaction();
}

uint16_t Ads7253Adc::readReg16(uint16_t read_cmd) {
  // Frame 1 issues read command; Frame 2 clocks out register contents.
  spi_.beginTransaction(SPISettings(kAdcSpiHz, MSBFIRST, SPI_MODE1));
  digitalWrite(cs_, LOW);
  (void)spi_.transfer16(read_cmd);
  (void)spi_.transfer16(0x0000U);
  (void)spi_.transfer16(0x0000U);
  digitalWrite(cs_, HIGH);
  spi_.endTransaction();

  delayMicroseconds(5);

  spi_.beginTransaction(SPISettings(kAdcSpiHz, MSBFIRST, SPI_MODE1));
  digitalWrite(cs_, LOW);
  const uint16_t val = spi_.transfer16(0x0000U);
  (void)spi_.transfer16(0x0000U);
  (void)spi_.transfer16(0x0000U);
  digitalWrite(cs_, HIGH);
  spi_.endTransaction();
  return val;
}

bool Ads7253Adc::begin() {
  ready_ = false;
  register_errors_ = 0;
  pinMode(cs_, OUTPUT);
  digitalWrite(cs_, HIGH);
  spi_.begin(sck_, miso_, mosi_, cs_);

  // Configure CFR and internal 2.5 V reference DACs, then wait for reference settle.
  writeReg16(kCfrValue, 0x0000U);
  writeReg16(kCmdWriteRefDacA, 0x0000U);
  writeReg16(kCmdWriteRefDacB, 0x0000U);
  delay(50);

  last_cfr_ = readReg16(kCmdReadCfr);
  last_ref_a_ = readReg16(kCmdReadRefDacA);
  last_ref_b_ = readReg16(kCmdReadRefDacB);
  if (last_cfr_ != expectedRead(kCfrValue)) register_errors_ |= kCfrError;
  if (last_ref_a_ != expectedRead(kCmdWriteRefDacA)) register_errors_ |= kRefAError;
  if (last_ref_b_ != expectedRead(kCmdWriteRefDacB)) register_errors_ |= kRefBError;
  ready_ = register_errors_ == 0;
  return ready_;
}

bool Ads7253Adc::readPair(PofSamplePair *out) {
  if (!ready_ || out == nullptr) {
    return false;
  }
  spi_.beginTransaction(SPISettings(kAdcSpiHz, MSBFIRST, SPI_MODE1));
  digitalWrite(cs_, LOW);
  const uint16_t prefix = kUseAds8353 ? spi_.transfer16(0x0000U) : 0;
  const uint16_t raw_a = spi_.transfer16(0x0000U);
  const uint16_t raw_b = spi_.transfer16(0x0000U);
  digitalWrite(cs_, HIGH);
  spi_.endTransaction();

  // Reject framing errors without modifying the caller's last good sample.
  if (prefix != 0 || (!kUseAds8353 && ((raw_a | raw_b) & 0xC003U))) return false;
  if (kUseAds8353) {
    out->ch_meas = raw_a;
    out->ch_ref = raw_b;
  } else {
    // ADS7253 outputs 12-bit sample left-justified with 2 leading zero bits in 16-bit word.
    out->ch_meas = static_cast<uint16_t>((raw_a >> 2) & 0x0FFFU);
    out->ch_ref = static_cast<uint16_t>((raw_b >> 2) & 0x0FFFU);
  }
  return true;
}

}  // namespace payload
}  // namespace rocket
