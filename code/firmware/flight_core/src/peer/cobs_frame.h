#pragma once

#include <stddef.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace core {

// Zero-allocation COBS encoder / decoder (0x00 packet delimiter).
size_t cobsEncode(const uint8_t *input, size_t input_len, uint8_t *output, size_t output_cap);
size_t cobsDecode(const uint8_t *input, size_t input_len, uint8_t *output, size_t output_cap);

constexpr uint8_t kPeerMsgHeartbeat = 0x20;
constexpr uint8_t kPeerMsgCmdRelay = 0x21;
constexpr uint8_t kPeerMsgCmdAck = 0x22;
constexpr size_t kPeerHeartbeatLen = 36;

// Fixed 36-byte framed payload (wrapped with COBS + trailing 0x00 on UART2):
//   [0]     msg_type (0x20)
//   [1]     fc_and_boot (hi2=fc_id, lo6=boot_session_id)
//   [2..5]  sequence (u32 LE)
//   [6..7]  mission_cfg_rev (u16 LE)
//   [8..11] manifest_hash32 (u32 LE)  <- full 32-bit comparison between MCUs!
//   [12]    gnss_expected_cfg_id (u8)
//   [13]    gnss_qual_flags (u8)
//   [14]    authority_and_state (hi4=authority, lo4=flight_state)
//   [15]    drogue_and_flags (hi4=drogue_ch, bit0=alt_valid, bit1=vel_valid, bit2=recovery_capable, bit3=dual_accept)
//   [16..17] inhibit_bits (u16 LE)
//   [18..19] fault_flags (u16 LE)
//   [20..23] alt_agl_cm (i32 LE)
//   [24..25] vel_z_cms (i16 LE)
//   [26..33] reserved (8 B, zero)
//   [34..35] crc16 (u16 LE over 0..33)
bool encodePeerHeartbeat(const PeerStatusData &msg, uint8_t out[kPeerHeartbeatLen]);
bool decodePeerHeartbeat(const uint8_t *in, size_t len, uint32_t rx_timestamp_ms, PeerStatusData *out);

}  // namespace core
}  // namespace rocket
