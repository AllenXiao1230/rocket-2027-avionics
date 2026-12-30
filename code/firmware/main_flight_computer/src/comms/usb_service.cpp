#include "comms/usb_service.h"

#include <Arduino.h>
#include <TelemetryV3.h>
#include <string.h>

namespace rocket {
namespace comms {

void UsbService::begin(uint32_t baud) {
  Serial.begin(baud);
  Serial.setDebugOutput(false);
  resetFrame();
}

void UsbService::writeBytes(const uint8_t *data, size_t len) {
  if (data == nullptr || len == 0) {
    return;
  }
  Serial.write(data, len);
}

void UsbService::resetFrame() {
  pos_ = 0;
  expected_len_ = 0;
}

UsbCmdEvent UsbService::poll() {
  UsbCmdEvent ev;
  while (Serial.available() > 0) {
    const int ch = Serial.read();
    if (ch < 0) {
      break;
    }
    const uint8_t b = static_cast<uint8_t>(ch);

    if (pos_ == 0) {
      if (b == protocol::kCommandV3Sync0) {
        buf_[pos_++] = b;
      }
      continue;
    }
    if (pos_ == 1) {
      if (b == protocol::kCommandV3Sync1) {
        buf_[pos_++] = b;
      } else if (b != protocol::kCommandV3Sync0) {
        resetFrame();
      }
      continue;
    }
    if (pos_ == 2) {
      if (b != protocol::kCommandV3Version) {
        if (b == protocol::kCommandV3Sync0) {
          buf_[0] = b;
          pos_ = 1;
          expected_len_ = 0;
        } else {
          resetFrame();
        }
        continue;
      }
      buf_[pos_++] = b;
      continue;
    }
    if (pos_ == 3) {
      if (b != protocol::kCmdV3LenChallengeReq && b != protocol::kCmdV3LenSignedCmd) {
        if (b == protocol::kCommandV3Sync0) {
          buf_[0] = b;
          pos_ = 1;
          expected_len_ = 0;
        } else {
          resetFrame();
        }
        continue;
      }
      expected_len_ = b;
      buf_[pos_++] = b;
      continue;
    }

    if (pos_ < sizeof(buf_)) {
      buf_[pos_++] = b;
    } else {
      resetFrame();
      continue;
    }

    if (pos_ == expected_len_) {
      const size_t frame_len = expected_len_;
      const uint8_t msg_type = buf_[4];
      if (msg_type == protocol::kCmdV3MsgChallengeReq &&
          frame_len == protocol::kCmdV3LenChallengeReq &&
          protocol::decodeChallengeReqV3(buf_, frame_len, &ev.challenge_req)) {
        ev.type = UsbCmdEventType::kChallengeReq;
        ev.raw_len = frame_len;
        memcpy(ev.raw, buf_, frame_len);
        resetFrame();
        return ev;
      }
      if (msg_type == protocol::kCmdV3MsgSignedCmd &&
          frame_len == protocol::kCmdV3LenSignedCmd &&
          protocol::decodeSignedCmdV3(buf_, frame_len, &ev.signed_cmd)) {
        ev.type = UsbCmdEventType::kSignedCmd;
        ev.raw_len = frame_len;
        memcpy(ev.raw, buf_, frame_len);
        resetFrame();
        return ev;
      }
      resetFrame();
    }
  }
  return ev;
}

}  // namespace comms
}  // namespace rocket
