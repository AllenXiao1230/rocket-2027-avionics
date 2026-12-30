#include "telemetry/telemetry_v3_builder.h"

#include <math.h>

namespace rocket {
namespace core {

void TelemetryV3Builder::reset() {
  sequence_ = 0;
}

int16_t TelemetryV3Builder::clampI16(float value) {
  if (!isfinite(value)) {
    return INT16_MIN;
  }
  if (value <= -32767.0f) {
    return -32767;
  }
  if (value >= 32767.0f) {
    return 32767;
  }
  return static_cast<int16_t>(lroundf(value));
}

bool TelemetryV3Builder::build(const TelemetryV3Sample &s,
                               protocol::TelemetryV3Fields *out) const {
  if (out == nullptr) {
    return false;
  }
  protocol::TelemetryV3Fields f;
  f.fc_id = static_cast<uint8_t>(s.fc_id);
  f.boot_session_id = static_cast<uint8_t>(s.boot_session_id & 0x3Fu);
  f.sequence = sequence_;
  f.uptime_ms = s.uptime_ms;
  f.utc_unix_s = s.utc_valid ? s.utc_unix_s : 0u;
  f.mission_cfg_rev = s.mission_cfg_rev;
  f.manifest_hash16 = static_cast<uint16_t>(s.manifest_hash32 & 0xFFFFu);
  f.gnss_expected_cfg_id = s.gnss_expected_cfg_id;
  f.gnss_qual_flags = s.gnss_qual_flags;
  f.authority_state = static_cast<uint8_t>(s.authority_state);
  f.flight_state = static_cast<uint8_t>(s.flight_state);
  f.drogue_ch_state = static_cast<uint8_t>(s.drogue_ch_state);
  f.main_ch_state = static_cast<uint8_t>(s.main_ch_state);
  f.local_inhibit_bits = s.local_inhibit_bits;
  f.fault_flags = s.fault_flags;
  f.last_event_code = s.last_event_code;
  f.last_event_seq = s.last_event_seq;

  uint16_t vf = 0;
  if (s.utc_valid) vf |= protocol::kV3ValidUtcTime;
  if (s.config_attest_valid) vf |= protocol::kV3ValidConfigAttest;

  if (s.imu.valid) {
    vf |= protocol::kV3ValidAccel | protocol::kV3ValidGyro;
    for (int i = 0; i < 3; ++i) {
      f.accel_raw_mg[i] = clampI16((s.imu.accel_mps2_b[i] / 9.80665f) * 1000.0f);
      f.gyro_raw_ddeg_s[i] = clampI16(s.imu.gyro_radps_b[i] * 57.2957795f * 10.0f);
    }
  }
  if (s.mag.valid) {
    vf |= protocol::kV3ValidMag;
    for (int i = 0; i < 3; ++i) {
      f.mag_raw_0p1uT[i] = clampI16(s.mag.field_uT_b[i] * 10.0f);
    }
  }
  if (s.baro.valid) {
    vf |= protocol::kV3ValidBaro;
    f.baro_press_2pa = protocol::encodePress2Pa(s.baro.pressure_pa, true);
    f.baro_temp_cdeg = clampI16(s.baro.temperature_c * 100.0f);
  }
  if (s.gnss.pos_valid) {
    vf |= protocol::kV3ValidGpsPosition;
    f.gps_lat_e7 = s.gnss.lat_e7;
    f.gps_lon_e7 = s.gnss.lon_e7;
  }
  if (s.gnss.alt_valid) {
    vf |= protocol::kV3ValidGpsAltitude;
    f.gps_alt_dm_off = protocol::encodeAltDmOffset(s.gnss.alt_m, true);
  }
  if (s.gnss.vel_valid) {
    vf |= protocol::kV3ValidGpsVelocity;
    f.gps_vel_d_cms = clampI16(s.gnss.vel_d_mps * 100.0f);
    if (isfinite(s.gnss.speed_mps)) {
      const float scaled_sp = s.gnss.speed_mps * 100.0f;
      f.gps_speed_cms = (scaled_sp <= 0.0f)
                            ? 0u
                            : (scaled_sp >= 65534.0f ? 65534u : static_cast<uint16_t>(lroundf(scaled_sp)));
    } else {
      f.gps_speed_cms = 0xFFFFu;
    }
  }
  if (s.gnss.sats_valid) {
    vf |= protocol::kV3ValidGpsSats;
    f.gps_sats_fix = static_cast<uint8_t>(((s.gnss.fix_type & 0x03u) << 6) | (s.gnss.sat_count & 0x3Fu));
  }
  if (s.aux_sense_valid) {
    vf |= protocol::kV3ValidAuxSense;
    f.bq_and_aux_sense = s.bq_and_aux_sense;
  }
  if (s.altitude.altitude_valid) {
    vf |= protocol::kV3ValidAltAgl;
    f.alt_agl_dm_off = protocol::encodeAltDmOffset(s.altitude.altitude_m, true);
  }
  if (s.altitude.vertical_speed_valid) {
    vf |= protocol::kV3ValidVelZ;
    f.vel_z_cms = clampI16(s.altitude.vertical_speed_mps * 100.0f);
  }

  uint8_t dropped_idx = 0;
  if (s.attitude.valid &&
      protocol::encodeSmallestThreeQuat(s.attitude.q_nb, f.q_nb_s3, &dropped_idx)) {
    vf |= protocol::kV3ValidAttitude;
  }
  if (s.battery_valid) {
    vf |= protocol::kV3ValidBattery;
    f.battery_mv = s.battery_mv;
  }

  uint16_t sf = static_cast<uint16_t>(
      ((s.altitude.source & 0x03u) << protocol::kV3SrcAltShift) |
      ((static_cast<uint16_t>(s.attitude.heading_source) & 0x03u) << protocol::kV3SrcHeadingShift) |
      ((static_cast<uint16_t>(kBuildSafetyMode) & 0x03u) << protocol::kV3SrcBuildModeShift) |
      ((static_cast<uint16_t>(dropped_idx) & 0x03u) << protocol::kV3SrcQuatDropShift));
  if (s.peer.peer_stale) sf |= protocol::kV3SrcPeerStaleBit;
  if (s.peer.mismatch_latched) sf |= protocol::kV3SrcCfgMismatchLatchBit;
  if (s.gnss_locked) sf |= protocol::kV3SrcGnssLockedBit;
  if (s.recovery_capable) sf |= protocol::kV3SrcRecoveryCapableBit;
  if (s.espnow_active) sf |= protocol::kV3SrcEspNowActiveBit;
  f.src_heading_quat_flags = sf;

  if (s.peer.present) {
    vf |= protocol::kV3ValidPeerSummary;
    uint8_t pf = protocol::kV3PeerPresent;
    if (s.peer.fresh) pf |= protocol::kV3PeerFresh;
    if (s.peer.cfg_match) pf |= protocol::kV3PeerCfgMatch;
    if (s.peer.gnss_match) pf |= protocol::kV3PeerGnssMatch;
    if (s.peer.dual_accept) pf |= protocol::kV3PeerDualAccept;
    f.peer_flags = pf;
    f.peer_fc_id = static_cast<uint8_t>(s.peer.fc_id);
    f.peer_authority_state = static_cast<uint8_t>(s.peer.authority_state);
    f.peer_flight_state = static_cast<uint8_t>(s.peer.flight_state);
    f.peer_drogue_ch_state = static_cast<uint8_t>(s.peer.drogue_ch_state);
    f.peer_gnss_qual_flags = static_cast<uint8_t>(s.peer.gnss_qual_flags & 0x0Fu);
    f.peer_age_20ms = protocol::encodePeerAge20ms(s.peer.age_ms, s.peer.present);
    f.peer_boot_id = s.peer.boot_id;
    f.peer_seq_low12 = s.peer.seq_low12;
    f.peer_inhibit_bits = s.peer.inhibit_bits;
    f.peer_cfg_rev = s.peer.cfg_rev;
    f.peer_fault_flags = s.peer.fault_flags;
    f.peer_alt_agl_dm_off = protocol::encodeAltDmOffset(s.peer.alt_agl_m, s.peer.alt_valid);
    f.peer_vel_z_cms = s.peer.vel_z_valid ? clampI16(s.peer.vel_z_mps * 100.0f) : INT16_MIN;
  }

  f.valid_flags = vf;
  *out = f;
  return true;
}

bool TelemetryV3Builder::encodeNext(const TelemetryV3Sample &sample,
                                    uint8_t *out_frame,
                                    size_t out_len) {
  protocol::TelemetryV3Fields fields;
  if (!build(sample, &fields)) {
    return false;
  }
  if (!protocol::encodeTelemetryV3(fields, out_frame, out_len)) {
    return false;
  }
  sequence_++;
  return true;
}

void LoRaScheduler::reset() {
  started_ = false;
  last_tx_ms_ = 0;
}

LoRaSlotAction LoRaScheduler::poll(uint32_t now_ms, FlightState flight_state) {
  LoRaSlotAction action;
  const bool pad_phase =
      flight_state == FlightState::kSafe ||
      flight_state == FlightState::kReady ||
      flight_state == FlightState::kArmed ||
      flight_state == FlightState::kTest;

  if (!started_) {
    started_ = true;
    last_tx_ms_ = now_ms;
    action.tx_due = true;
    action.rx_window_allowed = false;
    action.rx_window_ms = 0;
    return action;
  }

  const uint32_t dt = elapsedMs(now_ms, last_tx_ms_);
  if (dt >= kPeriodMs) {
    last_tx_ms_ = now_ms;
    action.tx_due = true;
    action.rx_window_allowed = false;
    action.rx_window_ms = 0;
    return action;
  }

  // Open pad RX window only after TX finishes and strictly before launch.
  if (pad_phase && dt >= kTxGuardMs) {
    action.rx_window_allowed = true;
    action.rx_window_ms = kPeriodMs - dt;
  } else {
    action.rx_window_allowed = false;
    action.rx_window_ms = 0;
  }
  return action;
}

}  // namespace core
}  // namespace rocket
