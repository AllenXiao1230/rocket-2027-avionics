#pragma once

#include <stddef.h>
#include <stdint.h>

#include "TelemetryV3Generated.h"

namespace rocket {
namespace protocol {

// Bit layout inside src_heading_quat_flags (u16 at offset 34):
//   bits  0..1 : altitude source (0=none, 1=baro, 2=gps)
//   bits  2..3 : heading_source (V3HeadingSource)
//   bits  4..5 : build_safety_mode (V3BuildSafetyMode)
//   bits  6..7 : Smallest-Three dropped quaternion component index (0=w,1=x,2=y,3=z)
//   bits  8..15: peer_health summary (bit8=peer_stale, bit9=cfg_mismatch_latch, bit10=gnss_lock, bit11=recovery_capable, bit12=espnow_active)
constexpr uint16_t kV3SrcAltShift = 0;
constexpr uint16_t kV3SrcHeadingShift = 2;
constexpr uint16_t kV3SrcBuildModeShift = 4;
constexpr uint16_t kV3SrcQuatDropShift = 6;
constexpr uint16_t kV3SrcPeerStaleBit = 1U << 8;
constexpr uint16_t kV3SrcCfgMismatchLatchBit = 1U << 9;
constexpr uint16_t kV3SrcGnssLockedBit = 1U << 10;
constexpr uint16_t kV3SrcRecoveryCapableBit = 1U << 11;
constexpr uint16_t kV3SrcEspNowActiveBit = 1U << 12;

// Bit layout inside peer_flags (u8 at offset 86):
//   bits 0..4 : V3PeerFlag (present, fresh, cfg_match, gnss_match, dual_accept)
//   bits 5..7 : peer fc_id (0..7)
constexpr uint8_t kV3PeerFcIdShift = 5;

struct TelemetryV3Fields {
  uint8_t fc_id;
  uint8_t boot_session_id;  // 0..63
  uint32_t sequence;
  uint32_t uptime_ms;
  uint32_t utc_unix_s;
  uint16_t mission_cfg_rev;
  uint16_t manifest_hash16;
  uint8_t gnss_expected_cfg_id;
  uint8_t gnss_qual_flags;
  uint8_t authority_state;
  uint8_t flight_state;
  uint8_t drogue_ch_state;
  uint8_t main_ch_state;
  uint16_t local_inhibit_bits;
  uint16_t fault_flags;
  uint8_t last_event_code;
  uint8_t last_event_seq;
  uint16_t valid_flags;
  uint16_t src_heading_quat_flags;

  int16_t accel_raw_mg[3];
  int16_t gyro_raw_ddeg_s[3];
  int16_t mag_raw_0p1uT[3];
  uint16_t baro_press_2pa;
  int16_t baro_temp_cdeg;
  int32_t gps_lat_e7;
  int32_t gps_lon_e7;
  uint16_t gps_alt_dm_off;
  int16_t gps_vel_d_cms;
  uint16_t gps_speed_cms;
  uint8_t gps_sats_fix;
  uint8_t bq_and_aux_sense;

  uint16_t alt_agl_dm_off;
  int16_t vel_z_cms;
  int16_t q_nb_s3[3];
  uint16_t battery_mv;

  uint8_t peer_flags;
  uint8_t peer_fc_id;
  uint8_t peer_authority_state;
  uint8_t peer_flight_state;
  uint8_t peer_drogue_ch_state;
  uint8_t peer_gnss_qual_flags;
  uint8_t peer_age_20ms;
  uint8_t peer_boot_id;     // 0..15
  uint16_t peer_seq_low12;  // 0..4095
  uint16_t peer_inhibit_bits;
  uint16_t peer_cfg_rev;
  uint16_t peer_fault_flags;
  uint16_t peer_alt_agl_dm_off;
  int16_t peer_vel_z_cms;

  TelemetryV3Fields();
};

// Quantization helpers (deterministic invalid sentinels).
uint16_t encodeAltDmOffset(float altitude_m, bool valid);
bool decodeAltDmOffset(uint16_t raw, float *out_altitude_m);

uint16_t encodePress2Pa(float pressure_pa, bool valid);
bool decodePress2Pa(uint16_t raw, float *out_pressure_pa);

uint8_t encodePeerAge20ms(uint32_t age_ms, bool valid);
bool decodePeerAge20ms(uint8_t raw, uint32_t *out_age_ms);

// Lossless Smallest-Three unit quaternion compression (~0.002 deg resolution).
// Input q is [w, x, y, z]. Outputs 3 signed 16-bit components + dropped index (0..3).
bool encodeSmallestThreeQuat(const float q[4], int16_t out_s3[3], uint8_t *out_dropped_idx);
void decodeSmallestThreeQuat(const int16_t s3[3], uint8_t dropped_idx, float out_q[4]);

bool isValidTelemetryV3(const uint8_t *frame, size_t length);
bool encodeTelemetryV3(const TelemetryV3Fields &fields, uint8_t *output, size_t output_length);
bool decodeTelemetryV3(const uint8_t *frame, size_t length, TelemetryV3Fields *out_fields);

}  // namespace protocol
}  // namespace rocket
