#pragma once

#include <stdint.h>

#include "model/flight_types.h"

namespace rocket {
namespace core {

struct ImuSample {
  uint32_t timestamp_us = 0;
  uint32_t sequence = 0;
  float accel_mps2_b[3] = {0.0f, 0.0f, 0.0f};
  float gyro_radps_b[3] = {0.0f, 0.0f, 0.0f};
  bool fresh = false;
  bool valid = false;
  bool fifo_overrun = false;
  bool accel_saturated = false;
  bool gyro_saturated = false;
};

struct MagSample {
  uint32_t timestamp_us = 0;
  uint32_t sequence = 0;
  float field_uT_b[3] = {0.0f, 0.0f, 0.0f};
  bool fresh = false;
  bool valid = false;
  bool overrun = false;
  bool saturated = false;
  bool calibration_valid = false;
};

struct BaroSample {
  uint32_t timestamp_ms = 0;
  float pressure_pa = 0.0f;
  float altitude_m = 0.0f;
  float temperature_c = 0.0f;
  bool valid = false;
};

struct GnssSample {
  uint32_t timestamp_ms = 0;
  int32_t lat_e7 = 0;
  int32_t lon_e7 = 0;
  float alt_m = 0.0f;
  float vel_d_mps = 0.0f;
  float speed_mps = 0.0f;
  uint8_t fix_type = 0;  // 0=none, 2=2D, 3=3D
  uint8_t sat_count = 0;
  bool pos_valid = false;
  bool alt_valid = false;
  bool vel_valid = false;
  bool sats_valid = false;
};

struct AltitudeEstimate {
  bool altitude_valid = false;
  float altitude_m = 0.0f;
  bool vertical_speed_valid = false;
  float vertical_speed_mps = 0.0f;
  uint8_t source = 0;  // 0=none, 1=baro, 2=gps
  uint32_t rejected_spikes = 0;
};

struct AttitudeEstimate {
  uint32_t timestamp_us = 0;
  float q_nb[4] = {1.0f, 0.0f, 0.0f, 0.0f};  // [w, x, y, z] body -> NED
  float roll_deg = 0.0f;
  float pitch_deg = 0.0f;
  float yaw_deg = 0.0f;
  float gyro_bias_radps[3] = {0.0f, 0.0f, 0.0f};
  HeadingSource heading_source = HeadingSource::kNone;
  bool valid = false;
  bool stillness = false;
  bool accel_correction_used = false;
  bool mag_correction_used = false;
};

// Peer status snapshot exchanged over Peer UART2 (230400 baud) and embedded
// symmetrically into the 16-byte Peer Summary block of Telemetry v3.
struct PeerStatusData {
  FcId fc_id = FcId::kUnknown;
  uint8_t boot_session_id = 0;
  uint32_t sequence = 0;
  uint32_t rx_timestamp_ms = 0;
  uint16_t mission_cfg_rev = 0;
  uint32_t manifest_hash32 = 0;
  uint8_t gnss_expected_cfg_id = 0;
  uint8_t gnss_qual_flags = 0;
  AuthorityState authority_state = AuthorityState::kNone;
  FlightState flight_state = FlightState::kSafe;
  ChannelState drogue_ch_state = ChannelState::kInhibited;
  uint16_t inhibit_bits = 0;
  uint16_t fault_flags = 0;
  bool alt_valid = false;
  float alt_agl_m = 0.0f;
  bool vel_z_valid = false;
  float vel_z_mps = 0.0f;
  bool recovery_capable = false;
  bool dual_accept = false;
  bool valid = false;
};

struct EvaluatedPeerSummary {
  bool present = false;
  bool fresh = false;
  bool cfg_match = false;
  bool gnss_match = false;
  bool dual_accept = false;
  bool mismatch_latched = false;
  bool peer_stale = true;
  uint32_t age_ms = 0;
  FcId fc_id = FcId::kUnknown;
  AuthorityState authority_state = AuthorityState::kNone;
  FlightState flight_state = FlightState::kSafe;
  ChannelState drogue_ch_state = ChannelState::kInhibited;
  uint8_t gnss_qual_flags = 0;
  uint8_t boot_id = 0;
  uint16_t seq_low12 = 0;
  uint16_t inhibit_bits = 0;
  uint16_t cfg_rev = 0;
  uint16_t fault_flags = 0;
  bool alt_valid = false;
  float alt_agl_m = 0.0f;
  bool vel_z_valid = false;
  float vel_z_mps = 0.0f;
};

struct TelemetryV3Sample {
  FcId fc_id = FcId::kUnknown;
  uint8_t boot_session_id = 0;
  uint32_t uptime_ms = 0;
  uint32_t utc_unix_s = 0;
  bool utc_valid = false;

  uint16_t mission_cfg_rev = 0;
  uint32_t manifest_hash32 = 0;
  uint8_t gnss_expected_cfg_id = 0;
  uint8_t gnss_qual_flags = 0;
  bool config_attest_valid = false;

  AuthorityState authority_state = AuthorityState::kNone;
  FlightState flight_state = FlightState::kSafe;
  ChannelState drogue_ch_state = ChannelState::kInhibited;
  ChannelState main_ch_state = ChannelState::kInhibited;
  uint16_t local_inhibit_bits = 0;
  uint16_t fault_flags = 0;
  uint8_t last_event_code = 0;
  uint8_t last_event_seq = 0;
  bool espnow_active = false;
  bool gnss_locked = false;
  bool recovery_capable = false;

  ImuSample imu;
  MagSample mag;
  BaroSample baro;
  GnssSample gnss;
  AltitudeEstimate altitude;
  AttitudeEstimate attitude;

  bool aux_sense_valid = false;
  uint8_t bq_and_aux_sense = 0;
  bool battery_valid = false;
  uint16_t battery_mv = 0;

  EvaluatedPeerSummary peer;
};

}  // namespace core
}  // namespace rocket
