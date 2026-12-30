#include "peer/cobs_frame.h"

#include <math.h>
#include <string.h>

#include <TelemetryProtocol.h>

namespace rocket {
namespace core {
namespace {

void writeU16(uint8_t *out, size_t off, uint16_t v) {
  out[off] = static_cast<uint8_t>(v & 0xFFu);
  out[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void writeU32(uint8_t *out, size_t off, uint32_t v) {
  out[off] = static_cast<uint8_t>(v & 0xFFu);
  out[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  out[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
  out[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

uint16_t readU16(const uint8_t *in, size_t off) {
  return static_cast<uint16_t>(in[off]) |
         (static_cast<uint16_t>(in[off + 1]) << 8);
}

uint32_t readU32(const uint8_t *in, size_t off) {
  return static_cast<uint32_t>(in[off]) |
         (static_cast<uint32_t>(in[off + 1]) << 8) |
         (static_cast<uint32_t>(in[off + 2]) << 16) |
         (static_cast<uint32_t>(in[off + 3]) << 24);
}

}  // namespace

size_t cobsEncode(const uint8_t *input, size_t input_len, uint8_t *output, size_t output_cap) {
  if (output == nullptr || output_cap == 0 || (input == nullptr && input_len > 0)) {
    return 0;
  }
  size_t read_idx = 0;
  size_t write_idx = 1;
  size_t code_idx = 0;
  uint8_t code = 1;

  while (read_idx < input_len) {
    if (write_idx >= output_cap) {
      return 0;
    }
    if (input[read_idx] == 0) {
      output[code_idx] = code;
      code = 1;
      code_idx = write_idx++;
      read_idx++;
    } else {
      output[write_idx++] = input[read_idx++];
      code++;
      if (code == 0xFFu) {
        output[code_idx] = code;
        code = 1;
        code_idx = write_idx++;
      }
    }
  }
  if (code_idx >= output_cap) {
    return 0;
  }
  output[code_idx] = code;
  return write_idx;
}

size_t cobsDecode(const uint8_t *input, size_t input_len, uint8_t *output, size_t output_cap) {
  if (input == nullptr || output == nullptr || input_len == 0) {
    return 0;
  }
  size_t read_idx = 0;
  size_t write_idx = 0;

  while (read_idx < input_len) {
    const uint8_t code = input[read_idx++];
    if (code == 0) {
      return 0;
    }
    if (read_idx + code - 1 > input_len) {
      return 0;
    }
    for (uint8_t i = 1; i < code; ++i) {
      if (write_idx >= output_cap) {
        return 0;
      }
      const uint8_t b = input[read_idx++];
      if (b == 0) {
        return 0;
      }
      output[write_idx++] = b;
    }
    if (code < 0xFFu && read_idx < input_len) {
      if (write_idx >= output_cap) {
        return 0;
      }
      output[write_idx++] = 0;
    }
  }
  return write_idx;
}

bool encodePeerHeartbeat(const PeerStatusData &msg, uint8_t out[kPeerHeartbeatLen]) {
  if (out == nullptr) {
    return false;
  }
  memset(out, 0, kPeerHeartbeatLen);
  out[0] = kPeerMsgHeartbeat;
  out[1] = static_cast<uint8_t>(
      ((static_cast<uint8_t>(msg.fc_id) & 0x03u) << 6) |
      (msg.boot_session_id & 0x3Fu));
  writeU32(out, 2, msg.sequence);
  writeU16(out, 6, msg.mission_cfg_rev);
  writeU32(out, 8, msg.manifest_hash32);
  out[12] = msg.gnss_expected_cfg_id;
  out[13] = msg.gnss_qual_flags;
  out[14] = static_cast<uint8_t>(
      ((static_cast<uint8_t>(msg.authority_state) & 0x0Fu) << 4) |
      (static_cast<uint8_t>(msg.flight_state) & 0x0Fu));
  uint8_t df = static_cast<uint8_t>((static_cast<uint8_t>(msg.drogue_ch_state) & 0x0Fu) << 4);
  if (msg.alt_valid) df |= 0x01u;
  if (msg.vel_z_valid) df |= 0x02u;
  if (msg.recovery_capable) df |= 0x04u;
  if (msg.dual_accept) df |= 0x08u;
  out[15] = df;
  writeU16(out, 16, msg.inhibit_bits);
  writeU16(out, 18, msg.fault_flags);
  int32_t alt_cm = 0;
  if (msg.alt_valid && isfinite(msg.alt_agl_m)) {
    const float scaled_alt = msg.alt_agl_m * 100.0f;
    if (scaled_alt >= 2147483520.0f) {
      alt_cm = INT32_MAX;
    } else if (scaled_alt <= -2147483520.0f) {
      alt_cm = INT32_MIN;
    } else {
      alt_cm = static_cast<int32_t>(lroundf(scaled_alt));
    }
  }
  int16_t vel_cms = 0;
  if (msg.vel_z_valid && isfinite(msg.vel_z_mps)) {
    const float scaled_vel = msg.vel_z_mps * 100.0f;
    if (scaled_vel >= 32767.0f) {
      vel_cms = 32767;
    } else if (scaled_vel <= -32767.0f) {
      vel_cms = -32767;
    } else {
      vel_cms = static_cast<int16_t>(lroundf(scaled_vel));
    }
  }
  writeU32(out, 20, static_cast<uint32_t>(alt_cm));
  writeU16(out, 24, static_cast<uint16_t>(vel_cms));
  writeU16(out, 34, protocol::crc16CcittFalse(out, 34));
  return true;
}

bool decodePeerHeartbeat(const uint8_t *in, size_t len, uint32_t rx_timestamp_ms, PeerStatusData *out) {
  if (in == nullptr || out == nullptr || len != kPeerHeartbeatLen || in[0] != kPeerMsgHeartbeat) {
    return false;
  }
  if (protocol::crc16CcittFalse(in, 34) != readU16(in, 34)) {
    return false;
  }
  PeerStatusData d;
  d.valid = true;
  d.rx_timestamp_ms = rx_timestamp_ms;
  d.fc_id = static_cast<FcId>((in[1] >> 6) & 0x03u);
  d.boot_session_id = static_cast<uint8_t>(in[1] & 0x3Fu);
  d.sequence = readU32(in, 2);
  d.mission_cfg_rev = readU16(in, 6);
  d.manifest_hash32 = readU32(in, 8);
  d.gnss_expected_cfg_id = in[12];
  d.gnss_qual_flags = in[13];
  d.authority_state = static_cast<AuthorityState>((in[14] >> 4) & 0x0Fu);
  d.flight_state = static_cast<FlightState>(in[14] & 0x0Fu);
  d.drogue_ch_state = static_cast<ChannelState>((in[15] >> 4) & 0x0Fu);
  d.alt_valid = (in[15] & 0x01u) != 0;
  d.vel_z_valid = (in[15] & 0x02u) != 0;
  d.recovery_capable = (in[15] & 0x04u) != 0;
  d.dual_accept = (in[15] & 0x08u) != 0;
  d.inhibit_bits = readU16(in, 16);
  d.fault_flags = readU16(in, 18);
  const int32_t alt_cm = static_cast<int32_t>(readU32(in, 20));
  const int16_t vel_cms = static_cast<int16_t>(readU16(in, 24));
  d.alt_agl_m = static_cast<float>(alt_cm) * 0.01f;
  d.vel_z_mps = static_cast<float>(vel_cms) * 0.01f;
  *out = d;
  return true;
}

}  // namespace core
}  // namespace rocket
