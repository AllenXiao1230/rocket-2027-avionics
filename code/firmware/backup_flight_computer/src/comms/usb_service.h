#pragma once

#include <stddef.h>
#include <stdint.h>

namespace rocket {
namespace comms {

// Binary-only USB-UART0 mirror for Backup U15 bench diagnostics (ZERO debug prints).
class BackupUsbService {
 public:
  void begin(uint32_t baud);
  void writeBytes(const uint8_t *data, size_t len);
};

}  // namespace comms
}  // namespace rocket
