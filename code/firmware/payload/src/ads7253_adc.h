#pragma once

#include <SPI.h>
#include "pof_adc.h"

namespace rocket {
namespace payload {

// TI ADS7253 12-bit dual simultaneous sampling SPI ADC driver.
class Ads7253Adc final : public IPofAdc {
 public:
  Ads7253Adc(SPIClass &spi, int sck, int miso, int mosi, int cs);
  bool begin() override;
  bool readPair(PofSamplePair *out) override;

 private:
  SPIClass &spi_;
  int sck_;
  int miso_;
  int mosi_;
  int cs_;
  bool ready_ = false;
};

}  // namespace payload
}  // namespace rocket
