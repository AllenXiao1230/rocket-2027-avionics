#include "TelemetryV3.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#include "TelemetryProtocol.h"

namespace rocket {
namespace protocol {
namespace {

constexpr float kSqrt2 = 1.4142135623730950488f;
constexpr float kS3Scale = 32767.0f * kSqrt2;
constexpr int16_t kInvalidI16Local = INT16_MIN;
constexpr int32_t kInvalidI32Local = INT32_MIN;
constexpr uint16_t kInvalidU16Local = UINT16_MAX;
constexpr uint8_t kInvalidU8Local = UINT8_MAX;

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

void writeI16(uint8_t *out, size_t off, int16_t v) {
  writeU16(out, off, static_cast<uint16_t>(v));
}

void writeI32(uint8_t *out, size_t off, int32_t v) {
  writeU32(out, off, static_cast<uint32_t>(v));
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

int16_t readI16(const uint8_t *in, size_t off) {
  return static_cast<int16_t>(readU16(in, off));
}

int32_t readI32(const uint8_t *in, size_t off) {
  return static_cast<int32_t>(readU32(in, off));
}

bool hasFlag(uint16_t flags, uint16_t bit) {
  return (flags & bit) != 0;
}

}  // namespace

TelemetryV3Fields::TelemetryV3Fields()
    : fc_id(static_cast<uint8_t>(V3FcId::kUnknown)),
      boot_session_id(0),
      sequence(0),
      uptime_ms(0),
      utc_unix_s(0),
      mission_cfg_rev(0),
      manifest_hash16(0),
      gnss_expected_cfg_id(0),
      gnss_qual_flags(0),
      authority_state(static_cast<uint8_t>(V3AuthorityState::kNone)),
      flight_state(static_cast<uint8_t>(V3FlightState::kSafe)),
      drogue_ch_state(static_cast<uint8_t>(V3ChannelState::kInhibited)),
      main_ch_state(static_cast<uint8_t>(V3ChannelState::kInhibited)),
      local_inhibit_bits(0),
      fault_flags(0),
      last_event_code(0),
      last_event_seq(0),
      valid_flags(0),
      src_heading_quat_flags(0),
      baro_press_2pa(kInvalidU16Local),
      baro_temp_cdeg(kInvalidI16Local),
      gps_lat_e7(kInvalidI32Local),
      gps_lon_e7(kInvalidI32Local),
      gps_alt_dm_off(kInvalidU16Local),
      gps_vel_d_cms(kInvalidI16Local),
      gps_speed_cms(kInvalidU16Local),
      gps_sats_fix(kInvalidU8Local),
      bq_and_aux_sense(0),
      alt_agl_dm_off(kInvalidU16Local),
      vel_z_cms(kInvalidI16Local),
      battery_mv(kInvalidU16Local),
      peer_flags(0),
      peer_fc_id(static_cast<uint8_t>(V3FcId::kUnknown)),
      peer_authority_state(static_cast<uint8_t>(V3AuthorityState::kNone)),
      peer_flight_state(static_cast<uint8_t>(V3FlightState::kSafe)),
      peer_drogue_ch_state(static_cast<uint8_t>(V3ChannelState::kInhibited)),
      peer_gnss_qual_flags(0),
      peer_age_20ms(kV3PeerAgeStaleRaw),
      peer_boot_id(0),
      peer_seq_low12(0),
      peer_inhibit_bits(0),
      peer_cfg_rev(0),
      peer_fault_flags(0),
      peer_alt_agl_dm_off(kInvalidU16Local),
      peer_vel_z_cms(kInvalidI16Local) {
  for (int i = 0; i < 3; ++i) {
    accel_raw_mg[i] = kInvalidI16Local;
    gyro_raw_ddeg_s[i] = kInvalidI16Local;
    mag_raw_0p1uT[i] = kInvalidI16Local;
    q_nb_s3[i] = kInvalidI16Local;
  }
}

uint16_t encodeAltDmOffset(float altitude_m, bool valid) {
  if (!valid || !isfinite(altitude_m)) {
    return kInvalidU16Local;
  }
  const float scaled = (altitude_m - kV3AltOffsetM) / kV3AltScaleM;
  if (scaled <= 0.0f) {
    return 0;
  }
  if (scaled >= static_cast<float>(kV3AltMaxRaw)) {
    return kV3AltMaxRaw;
  }
  return static_cast<uint16_t>(lroundf(scaled));
}

bool decodeAltDmOffset(uint16_t raw, float *out_altitude_m) {
  if (out_altitude_m == nullptr || raw == kInvalidU16Local) {
    return false;
  }
  *out_altitude_m = kV3AltOffsetM + static_cast<float>(raw) * kV3AltScaleM;
  return true;
}

uint16_t encodePress2Pa(float pressure_pa, bool valid) {
  if (!valid || !isfinite(pressure_pa)) {
    return kInvalidU16Local;
  }
  const float scaled = pressure_pa / kV3PressScalePa;
  if (scaled <= 0.0f) {
    return 0;
  }
  if (scaled >= static_cast<float>(kV3PressMaxRaw)) {
    return kV3PressMaxRaw;
  }
  return static_cast<uint16_t>(lroundf(scaled));
}

bool decodePress2Pa(uint16_t raw, float *out_pressure_pa) {
  if (out_pressure_pa == nullptr || raw == kInvalidU16Local) {
    return false;
  }
  *out_pressure_pa = static_cast<float>(raw) * kV3PressScalePa;
  return true;
}

uint8_t encodePeerAge20ms(uint32_t age_ms, bool valid) {
  if (!valid) {
    return kV3PeerAgeStaleRaw;
  }
  const uint32_t steps = (age_ms + (kV3PeerAgeScaleMs / 2u)) / kV3PeerAgeScaleMs;
  if (steps >= kV3PeerAgeStaleRaw) {
    return static_cast<uint8_t>(kV3PeerAgeStaleRaw - 1u);
  }
  return static_cast<uint8_t>(steps);
}

bool decodePeerAge20ms(uint8_t raw, uint32_t *out_age_ms) {
  if (out_age_ms == nullptr || raw == kV3PeerAgeStaleRaw) {
    return false;
  }
  *out_age_ms = static_cast<uint32_t>(raw) * kV3PeerAgeScaleMs;
  return true;
}

bool encodeSmallestThreeQuat(const float q[4], int16_t out_s3[3], uint8_t *out_dropped_idx) {
  if (q == nullptr || out_s3 == nullptr || out_dropped_idx == nullptr) {
    return false;
  }
  float norm_sq = 0.0f;
  for (int i = 0; i < 4; ++i) {
    if (!isfinite(q[i])) {
      return false;
    }
    norm_sq += q[i] * q[i];
  }
  if (norm_sq < 1e-8f) {
    return false;
  }
  const float inv_norm = 1.0f / sqrtf(norm_sq);
  float qn[4] = {q[0] * inv_norm, q[1] * inv_norm, q[2] * inv_norm, q[3] * inv_norm};

  uint8_t max_idx = 0;
  float max_abs = fabsf(qn[0]);
  for (uint8_t i = 1; i < 4; ++i) {
    const float a = fabsf(qn[i]);
    if (a > max_abs) {
      max_abs = a;
      max_idx = i;
    }
  }
  if (qn[max_idx] < 0.0f) {
    for (int i = 0; i < 4; ++i) {
      qn[i] = -qn[i];
    }
  }

  int dst = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    if (i == max_idx) {
      continue;
    }
    float scaled = lroundf(qn[i] * kS3Scale);
    if (scaled > 32767.0f) {
      scaled = 32767.0f;
    } else if (scaled < -32767.0f) {
      scaled = -32767.0f;
    }
    out_s3[dst++] = static_cast<int16_t>(scaled);
  }
  *out_dropped_idx = max_idx;
  return true;
}

void decodeSmallestThreeQuat(const int16_t s3[3], uint8_t dropped_idx, float out_q[4]) {
  if (s3 == nullptr || out_q == nullptr || dropped_idx > 3u) {
    return;
  }
  float sum_sq = 0.0f;
  int src = 0;
  for (uint8_t i = 0; i < 4; ++i) {
    if (i == dropped_idx) {
      out_q[i] = 0.0f;
      continue;
    }
    const float val = static_cast<float>(s3[src++]) / kS3Scale;
    out_q[i] = val;
    sum_sq += val * val;
  }
  const float rem = 1.0f - sum_sq;
  out_q[dropped_idx] = rem > 0.0f ? sqrtf(rem) : 0.0f;
}

bool isValidTelemetryV3(const uint8_t *frame, size_t length) {
  if (frame == nullptr ||
      length != kTelemetryV3FrameLength ||
      frame[0] != kTelemetryV3Sync0 ||
      frame[1] != kTelemetryV3Sync1 ||
      frame[2] != kTelemetryV3Version ||
      frame[3] != kTelemetryV3FrameLength ||
      frame[4] != kTelemetryV3MessageType) {
    return false;
  }
  return crc16CcittFalse(frame, kTelemetryV3CrcCoveredLength) ==
         readU16(frame, kV3OffsetCrc16);
}

bool encodeTelemetryV3(const TelemetryV3Fields &fields, uint8_t *output, size_t output_length) {
  if (output == nullptr || output_length < kTelemetryV3FrameLength) {
    return false;
  }
  memset(output, 0, kTelemetryV3FrameLength);

  output[kV3OffsetSync] = kTelemetryV3Sync0;
  output[kV3OffsetSync + 1] = kTelemetryV3Sync1;
  output[kV3OffsetVersion] = kTelemetryV3Version;
  output[kV3OffsetTotalLength] = kTelemetryV3FrameLength;
  output[kV3OffsetMsgType] = kTelemetryV3MessageType;
  output[kV3OffsetFcAndBoot] = static_cast<uint8_t>(
      ((fields.fc_id & 0x03u) << 6) | (fields.boot_session_id & 0x3Fu));
  writeU32(output, kV3OffsetSequence, fields.sequence);
  writeU32(output, kV3OffsetUptimeMs, fields.uptime_ms);

  writeU32(output, kV3OffsetUtcUnixS, fields.utc_unix_s);
  writeU16(output, kV3OffsetMissionCfgRev, fields.mission_cfg_rev);
  writeU16(output, kV3OffsetManifestHash16, fields.manifest_hash16);
  output[kV3OffsetGnssExpectedCfgId] = fields.gnss_expected_cfg_id;
  output[kV3OffsetGnssQualFlags] = fields.gnss_qual_flags;
  output[kV3OffsetAuthorityAndState] = static_cast<uint8_t>(
      ((fields.authority_state & 0x0Fu) << 4) | (fields.flight_state & 0x0Fu));
  output[kV3OffsetChStates] = static_cast<uint8_t>(
      ((fields.main_ch_state & 0x0Fu) << 4) | (fields.drogue_ch_state & 0x0Fu));

  writeU16(output, kV3OffsetLocalInhibitBits, fields.local_inhibit_bits);
  writeU16(output, kV3OffsetFaultFlags, fields.fault_flags);
  output[kV3OffsetLastEventCode] = fields.last_event_code;
  output[kV3OffsetLastEventSeq] = fields.last_event_seq;
  writeU16(output, kV3OffsetValidFlags, fields.valid_flags);
  writeU16(output, kV3OffsetSrcHeadingQuatFlags, fields.src_heading_quat_flags);

  const bool accel_ok = hasFlag(fields.valid_flags, kV3ValidAccel);
  const bool gyro_ok = hasFlag(fields.valid_flags, kV3ValidGyro);
  const bool mag_ok = hasFlag(fields.valid_flags, kV3ValidMag);
  for (size_t i = 0; i < 3; ++i) {
    writeI16(output, kV3OffsetAccelRawMg + i * 2, accel_ok ? fields.accel_raw_mg[i] : kInvalidI16Local);
    writeI16(output, kV3OffsetGyroRawDdegS + i * 2, gyro_ok ? fields.gyro_raw_ddeg_s[i] : kInvalidI16Local);
    writeI16(output, kV3OffsetMagRaw0p1ut + i * 2, mag_ok ? fields.mag_raw_0p1uT[i] : kInvalidI16Local);
  }

  const bool baro_ok = hasFlag(fields.valid_flags, kV3ValidBaro);
  writeU16(output, kV3OffsetBaroPress2pa, baro_ok ? fields.baro_press_2pa : kInvalidU16Local);
  writeI16(output, kV3OffsetBaroTempCdeg, baro_ok ? fields.baro_temp_cdeg : kInvalidI16Local);

  const bool gps_pos_ok = hasFlag(fields.valid_flags, kV3ValidGpsPosition);
  writeI32(output, kV3OffsetGpsLatE7, gps_pos_ok ? fields.gps_lat_e7 : kInvalidI32Local);
  writeI32(output, kV3OffsetGpsLonE7, gps_pos_ok ? fields.gps_lon_e7 : kInvalidI32Local);
  writeU16(output, kV3OffsetGpsAltDmOff,
           hasFlag(fields.valid_flags, kV3ValidGpsAltitude) ? fields.gps_alt_dm_off : kInvalidU16Local);
  const bool gps_vel_ok = hasFlag(fields.valid_flags, kV3ValidGpsVelocity);
  writeI16(output, kV3OffsetGpsVelDCms, gps_vel_ok ? fields.gps_vel_d_cms : kInvalidI16Local);
  writeU16(output, kV3OffsetGpsSpeedCms, gps_vel_ok ? fields.gps_speed_cms : kInvalidU16Local);
  output[kV3OffsetGpsSatsFix] =
      hasFlag(fields.valid_flags, kV3ValidGpsSats) ? fields.gps_sats_fix : kInvalidU8Local;
  output[kV3OffsetBqAndAuxSense] =
      hasFlag(fields.valid_flags, kV3ValidAuxSense) ? fields.bq_and_aux_sense : 0u;

  writeU16(output, kV3OffsetAltAglDmOff,
           hasFlag(fields.valid_flags, kV3ValidAltAgl) ? fields.alt_agl_dm_off : kInvalidU16Local);
  writeI16(output, kV3OffsetVelZCms,
           hasFlag(fields.valid_flags, kV3ValidVelZ) ? fields.vel_z_cms : kInvalidI16Local);
  const bool att_ok = hasFlag(fields.valid_flags, kV3ValidAttitude);
  for (size_t i = 0; i < 3; ++i) {
    writeI16(output, kV3OffsetQNbS3 + i * 2, att_ok ? fields.q_nb_s3[i] : kInvalidI16Local);
  }
  writeU16(output, kV3OffsetBatteryMv,
           hasFlag(fields.valid_flags, kV3ValidBattery) ? fields.battery_mv : kInvalidU16Local);

  const bool peer_ok = hasFlag(fields.valid_flags, kV3ValidPeerSummary);
  if (peer_ok) {
    output[kV3OffsetPeerFlags] = static_cast<uint8_t>(
        (fields.peer_flags & 0x1Fu) | ((fields.peer_fc_id & 0x07u) << kV3PeerFcIdShift));
    output[kV3OffsetPeerAuthorityAndState] = static_cast<uint8_t>(
        ((fields.peer_authority_state & 0x0Fu) << 4) | (fields.peer_flight_state & 0x0Fu));
    output[kV3OffsetPeerChAndGnss] = static_cast<uint8_t>(
        ((fields.peer_drogue_ch_state & 0x0Fu) << 4) | (fields.peer_gnss_qual_flags & 0x0Fu));
    output[kV3OffsetPeerAge20ms] = fields.peer_age_20ms;
    writeU16(output, kV3OffsetPeerBootAndSeq,
             static_cast<uint16_t>(((fields.peer_boot_id & 0x0Fu) << 12) |
                                   (fields.peer_seq_low12 & 0x0FFFu)));
    writeU16(output, kV3OffsetPeerInhibitBits, fields.peer_inhibit_bits);
    writeU16(output, kV3OffsetPeerCfgRev, fields.peer_cfg_rev);
    writeU16(output, kV3OffsetPeerFaultFlags, fields.peer_fault_flags);
    writeU16(output, kV3OffsetPeerAltAglDmOff, fields.peer_alt_agl_dm_off);
    writeI16(output, kV3OffsetPeerVelZCms, fields.peer_vel_z_cms);
  } else {
    output[kV3OffsetPeerFlags] = 0u;
    output[kV3OffsetPeerAuthorityAndState] = 0u;
    output[kV3OffsetPeerChAndGnss] = 0u;
    output[kV3OffsetPeerAge20ms] = kV3PeerAgeStaleRaw;
    writeU16(output, kV3OffsetPeerBootAndSeq, 0u);
    writeU16(output, kV3OffsetPeerInhibitBits, 0u);
    writeU16(output, kV3OffsetPeerCfgRev, 0u);
    writeU16(output, kV3OffsetPeerFaultFlags, 0u);
    writeU16(output, kV3OffsetPeerAltAglDmOff, kInvalidU16Local);
    writeI16(output, kV3OffsetPeerVelZCms, kInvalidI16Local);
  }

  const uint16_t crc = crc16CcittFalse(output, kTelemetryV3CrcCoveredLength);
  writeU16(output, kV3OffsetCrc16, crc);
  return true;
}

bool decodeTelemetryV3(const uint8_t *frame, size_t length, TelemetryV3Fields *out_fields) {
  if (out_fields == nullptr || !isValidTelemetryV3(frame, length)) {
    return false;
  }
  TelemetryV3Fields f;
  const uint8_t fc_boot = frame[kV3OffsetFcAndBoot];
  f.fc_id = static_cast<uint8_t>((fc_boot >> 6) & 0x03u);
  f.boot_session_id = static_cast<uint8_t>(fc_boot & 0x3Fu);
  f.sequence = readU32(frame, kV3OffsetSequence);
  f.uptime_ms = readU32(frame, kV3OffsetUptimeMs);

  f.utc_unix_s = readU32(frame, kV3OffsetUtcUnixS);
  f.mission_cfg_rev = readU16(frame, kV3OffsetMissionCfgRev);
  f.manifest_hash16 = readU16(frame, kV3OffsetManifestHash16);
  f.gnss_expected_cfg_id = frame[kV3OffsetGnssExpectedCfgId];
  f.gnss_qual_flags = frame[kV3OffsetGnssQualFlags];
  const uint8_t auth_state = frame[kV3OffsetAuthorityAndState];
  f.authority_state = static_cast<uint8_t>((auth_state >> 4) & 0x0Fu);
  f.flight_state = static_cast<uint8_t>(auth_state & 0x0Fu);
  const uint8_t ch = frame[kV3OffsetChStates];
  f.main_ch_state = static_cast<uint8_t>((ch >> 4) & 0x0Fu);
  f.drogue_ch_state = static_cast<uint8_t>(ch & 0x0Fu);

  f.local_inhibit_bits = readU16(frame, kV3OffsetLocalInhibitBits);
  f.fault_flags = readU16(frame, kV3OffsetFaultFlags);
  f.last_event_code = frame[kV3OffsetLastEventCode];
  f.last_event_seq = frame[kV3OffsetLastEventSeq];
  f.valid_flags = readU16(frame, kV3OffsetValidFlags);
  f.src_heading_quat_flags = readU16(frame, kV3OffsetSrcHeadingQuatFlags);

  for (size_t i = 0; i < 3; ++i) {
    f.accel_raw_mg[i] = readI16(frame, kV3OffsetAccelRawMg + i * 2);
    f.gyro_raw_ddeg_s[i] = readI16(frame, kV3OffsetGyroRawDdegS + i * 2);
    f.mag_raw_0p1uT[i] = readI16(frame, kV3OffsetMagRaw0p1ut + i * 2);
  }
  f.baro_press_2pa = readU16(frame, kV3OffsetBaroPress2pa);
  f.baro_temp_cdeg = readI16(frame, kV3OffsetBaroTempCdeg);
  f.gps_lat_e7 = readI32(frame, kV3OffsetGpsLatE7);
  f.gps_lon_e7 = readI32(frame, kV3OffsetGpsLonE7);
  f.gps_alt_dm_off = readU16(frame, kV3OffsetGpsAltDmOff);
  f.gps_vel_d_cms = readI16(frame, kV3OffsetGpsVelDCms);
  f.gps_speed_cms = readU16(frame, kV3OffsetGpsSpeedCms);
  f.gps_sats_fix = frame[kV3OffsetGpsSatsFix];
  f.bq_and_aux_sense = frame[kV3OffsetBqAndAuxSense];

  f.alt_agl_dm_off = readU16(frame, kV3OffsetAltAglDmOff);
  f.vel_z_cms = readI16(frame, kV3OffsetVelZCms);
  for (size_t i = 0; i < 3; ++i) {
    f.q_nb_s3[i] = readI16(frame, kV3OffsetQNbS3 + i * 2);
  }
  f.battery_mv = readU16(frame, kV3OffsetBatteryMv);

  const uint8_t pf = frame[kV3OffsetPeerFlags];
  f.peer_flags = static_cast<uint8_t>(pf & 0x1Fu);
  f.peer_fc_id = static_cast<uint8_t>((pf >> kV3PeerFcIdShift) & 0x07u);
  const uint8_t pa = frame[kV3OffsetPeerAuthorityAndState];
  f.peer_authority_state = static_cast<uint8_t>((pa >> 4) & 0x0Fu);
  f.peer_flight_state = static_cast<uint8_t>(pa & 0x0Fu);
  const uint8_t pcg = frame[kV3OffsetPeerChAndGnss];
  f.peer_drogue_ch_state = static_cast<uint8_t>((pcg >> 4) & 0x0Fu);
  f.peer_gnss_qual_flags = static_cast<uint8_t>(pcg & 0x0Fu);
  f.peer_age_20ms = frame[kV3OffsetPeerAge20ms];
  const uint16_t pbs = readU16(frame, kV3OffsetPeerBootAndSeq);
  f.peer_boot_id = static_cast<uint8_t>((pbs >> 12) & 0x0Fu);
  f.peer_seq_low12 = static_cast<uint16_t>(pbs & 0x0FFFu);
  f.peer_inhibit_bits = readU16(frame, kV3OffsetPeerInhibitBits);
  f.peer_cfg_rev = readU16(frame, kV3OffsetPeerCfgRev);
  f.peer_fault_flags = readU16(frame, kV3OffsetPeerFaultFlags);
  f.peer_alt_agl_dm_off = readU16(frame, kV3OffsetPeerAltAglDmOff);
  f.peer_vel_z_cms = readI16(frame, kV3OffsetPeerVelZCms);

  *out_fields = f;
  return true;
}

}  // namespace protocol
}  // namespace rocket
