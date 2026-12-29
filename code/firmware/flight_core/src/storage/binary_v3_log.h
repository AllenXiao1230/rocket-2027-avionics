#pragma once

#include <stddef.h>
#include <stdint.h>

#include <TelemetryV3.h>

namespace rocket {
namespace core {

// Validates and extracts complete 104-byte Telemetry v3 records from raw SD logs.
class BinaryV3Log {
 public:
  static bool validateRecord(const uint8_t *data, size_t len) {
    return protocol::isValidTelemetryV3(data, len);
  }

  static size_t extractValidRecords(const uint8_t *stream,
                                    size_t stream_len,
                                    size_t *out_valid_offsets,
                                    size_t max_records) {
    if (stream == nullptr || out_valid_offsets == nullptr || max_records == 0) {
      return 0;
    }
    size_t count = 0;
    size_t pos = 0;
    while (pos + protocol::kTelemetryV3FrameLength <= stream_len && count < max_records) {
      if (protocol::isValidTelemetryV3(stream + pos, protocol::kTelemetryV3FrameLength)) {
        out_valid_offsets[count++] = pos;
        pos += protocol::kTelemetryV3FrameLength;
      } else {
        pos++;
      }
    }
    return count;
  }
};

}  // namespace core
}  // namespace rocket
