#include "ads7253_adc.h"

#include <Arduino.h>

namespace rocket {
namespace payload {

Ads7253Adc::Ads7253Adc(SPIClass &spi, int sck, int miso, int mosi, int cs)
    : spi_(spi), sck_(sck), miso_(miso), mosi_(mosi), cs_(cs) {}

bool Ads7253Adc::begin() {
  pinMode(cs_, OUTPUT);
  digitalWrite(cs_, HIGH);
  spi_.begin(sck_, miso_, mosi_, cs_);

  // Select CFR: 16-CLK dual SDO_A mode, internal 2.5 V reference, +/-Vref range.
  spi_.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
  digitalWrite(cs_, LOW);
  (void)spi_.transfer16(0x83C0);
  (void)spi_.transfer16(0x0000);
  (void)spi_.transfer16(0x0000);
  digitalWrite(cs_, HIGH);
  spi_.endTransaction();

  ready_ = true;
  return true;
}

bool Ads7253Adc::readPair(PofSamplePair *out) {
  if (!ready_ || out == nullptr) {
    return false;
  }
  spi_.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE0));
  digitalWrite(cs_, LOW);
  (void)spi_.transfer16(0x0000);                // Initiate simultaneous conversion
  const uint16_t raw_a = spi_.transfer16(0x0000);
  const uint16_t raw_b = spi_.transfer16(0x0000);
  digitalWrite(cs_, HIGH);
  spi_.endTransaction();

  out->ch_meas = static_cast<uint16_t>((raw_a >> 4) & 0x0FFFU);
  out->ch_ref = static_cast<uint16_t>((raw_b >> 4) & 0x0FFFU);
  return true;
}

}  // namespace payload
}  // namespace rocket
