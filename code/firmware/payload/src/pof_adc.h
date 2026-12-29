#pragma once

#include "payload_record.h"

namespace rocket {
namespace payload {

// Hardware abstraction for dual-channel simultaneous POF optical intensity sampling.
class IPofAdc {
 public:
  virtual ~IPofAdc() = default;
  virtual bool begin() = 0;
  virtual bool readPair(PofSamplePair *out) = 0;
};

}  // namespace payload
}  // namespace rocket
