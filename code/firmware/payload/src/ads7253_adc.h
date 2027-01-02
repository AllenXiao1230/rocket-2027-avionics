#pragma once

#include <SPI.h>
#include "pof_adc.h"

namespace rocket {
namespace payload {

// TI ADS8353IPW (16-bit, 48-CLK, CFR=0x8440) / ADS7253 (12-bit, 32-CLK, CFR=0x8C40)
// dual simultaneous sampling SPI ADC driver (4 MHz, SPI_MODE1).
class Ads7253Adc final : public IPofAdc {
 public:
  Ads7253Adc(SPIClass &spi, int sck, int miso, int mosi, int cs);
  bool begin() override;
  bool readPair(PofSamplePair *out) override;
  enum RegisterError : uint8_t { kCfrError = 1, kRefAError = 2, kRefBError = 4 };
  uint8_t registerErrors() const { return register_errors_; }
  uint16_t readRefA() const { return last_ref_a_; }
  uint16_t readRefB() const { return last_ref_b_; }
  uint16_t readCfr() const { return last_cfr_; }

 private:
  void writeReg16(uint16_t cmd, uint16_t data);
  uint16_t readReg16(uint16_t read_cmd);

  SPIClass &spi_;
  int sck_;
  int miso_;
  int mosi_;
  int cs_;
  uint16_t last_cfr_ = 0;
  uint16_t last_ref_a_ = 0;
  uint16_t last_ref_b_ = 0;
  uint8_t register_errors_ = 0;
  bool ready_ = false;
};

}  // namespace payload
}  // namespace rocket
