#pragma once

#include <CommandV3.h>
#include <stddef.h>
#include <stdint.h>

namespace rocket {
namespace comms {

enum class UsbCmdEventType : uint8_t {
  kNone = 0,
  kChallengeReq = 1,
  kSignedCmd = 2,
};

struct UsbCmdEvent {
  UsbCmdEventType type = UsbCmdEventType::kNone;
  protocol::ChallengeReqV3 challenge_req;
  protocol::SignedCmdV3 signed_cmd;
  uint8_t raw[40] = {0};
  size_t raw_len = 0;
};

// Binary-only USB-UART0 handler (ZERO debug prints on Serial).
class UsbService {
 public:
  void begin(uint32_t baud);
  void writeBytes(const uint8_t *data, size_t len);
  UsbCmdEvent poll();

 private:
  void resetFrame();

  uint8_t buf_[48] = {0};
  size_t pos_ = 0;
  size_t expected_len_ = 0;
};

}  // namespace comms
}  // namespace rocket
