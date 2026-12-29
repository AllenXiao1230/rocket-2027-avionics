#include "comms/usb_service.h"

#include <Arduino.h>

namespace rocket {
namespace comms {

void BackupUsbService::begin(uint32_t baud) {
  Serial.begin(baud);
  Serial.setDebugOutput(false);
}

void BackupUsbService::writeBytes(const uint8_t *data, size_t len) {
  if (data == nullptr || len == 0) {
    return;
  }
  Serial.write(data, len);
}

}  // namespace comms
}  // namespace rocket
