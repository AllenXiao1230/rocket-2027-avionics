#include "navigation/attitude_estimator.h"

#include <math.h>

namespace rocket {
namespace core {
namespace {

constexpr float kG = 9.80665f;
constexpr float kRadToDeg = 57.29577951308232f;

float vecNorm(const float v[3]) {
  return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

void cross(const float a[3], const float b[3], float out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

void rotateVecByQuatConj(const float q[4], const float v[3], float out[3]) {
  // v_body = q* (x) v_ned (x) q
  const float qw = q[0], qx = -q[1], qy = -q[2], qz = -q[3];
  const float uv[3] = {
      qy * v[2] - qz * v[1],
      qz * v[0] - qx * v[2],
      qx * v[1] - qy * v[0],
  };
  const float uuv[3] = {
      qy * uv[2] - qz * uv[1],
      qz * uv[0] - qx * uv[2],
      qx * uv[1] - qy * uv[0],
  };
  out[0] = v[0] + 2.0f * (qw * uv[0] + uuv[0]);
  out[1] = v[1] + 2.0f * (qw * uv[1] + uuv[1]);
  out[2] = v[2] + 2.0f * (qw * uv[2] + uuv[2]);
}

void rotateVecByQuat(const float q[4], const float v[3], float out[3]) {
  const float qw = q[0], qx = q[1], qy = q[2], qz = q[3];
  const float uv[3] = {
      qy * v[2] - qz * v[1],
      qz * v[0] - qx * v[2],
      qx * v[1] - qy * v[0],
  };
  const float uuv[3] = {
      qy * uv[2] - qz * uv[1],
      qz * uv[0] - qx * uv[2],
      qx * uv[1] - qy * uv[0],
  };
  out[0] = v[0] + 2.0f * (qw * uv[0] + uuv[0]);
  out[1] = v[1] + 2.0f * (qw * uv[1] + uuv[1]);
  out[2] = v[2] + 2.0f * (qw * uv[2] + uuv[2]);
}

}  // namespace

AttitudeEstimator::AttitudeEstimator(const AttitudeConfig &config)
    : config_(config) {
  reset();
}

void AttitudeEstimator::reset() {
  estimate_ = AttitudeEstimate();
  have_prev_time_ = false;
  prev_timestamp_us_ = 0;
  initialized_ = false;
  stillness_timer_active_ = false;
  stillness_start_us_ = 0;
  mag_ever_fused_ = false;
}

void AttitudeEstimator::rotateVec(const float m[9], const float in[3], float out[3]) {
  out[0] = m[0] * in[0] + m[1] * in[1] + m[2] * in[2];
  out[1] = m[3] * in[0] + m[4] * in[1] + m[5] * in[2];
  out[2] = m[6] * in[0] + m[7] * in[1] + m[8] * in[2];
}

void AttitudeEstimator::normalizeQuat(float q[4]) {
  const float n = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
  if (n > 1e-8f && isfinite(n)) {
    const float inv = 1.0f / n;
    q[0] *= inv;
    q[1] *= inv;
    q[2] *= inv;
    q[3] *= inv;
  } else {
    q[0] = 1.0f;
    q[1] = 0.0f;
    q[2] = 0.0f;
    q[3] = 0.0f;
  }
}

void AttitudeEstimator::quatMultiply(const float a[4], const float b[4], float out[4]) {
  out[0] = a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3];
  out[1] = a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2];
  out[2] = a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1];
  out[3] = a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0];
}

bool AttitudeEstimator::isPadOrLanded(FlightState phase) {
  return phase == FlightState::kSafe ||
         phase == FlightState::kReady ||
         phase == FlightState::kTest ||
         phase == FlightState::kLanded;
}

void AttitudeEstimator::quatToEulerDeg(const float q[4],
                                       float *roll_deg,
                                       float *pitch_deg,
                                       float *yaw_deg) {
  const float w = q[0], x = q[1], y = q[2], z = q[3];
  const float sinr_cosp = 2.0f * (w * x + y * z);
  const float cosr_cosp = 1.0f - 2.0f * (x * x + y * y);
  const float sinp = 2.0f * (w * y - z * x);
  const float siny_cosp = 2.0f * (w * z + x * y);
  const float cosy_cosp = 1.0f - 2.0f * (y * y + z * z);

  if (roll_deg != nullptr) {
    *roll_deg = atan2f(sinr_cosp, cosr_cosp) * kRadToDeg;
  }
  if (pitch_deg != nullptr) {
    if (fabsf(sinp) >= 1.0f) {
      *pitch_deg = copysignf(90.0f, sinp);
    } else {
      *pitch_deg = asinf(sinp) * kRadToDeg;
    }
  }
  if (yaw_deg != nullptr) {
    *yaw_deg = atan2f(siny_cosp, cosy_cosp) * kRadToDeg;
  }
}

AttitudeEstimate AttitudeEstimator::update(const ImuSample &imu,
                                           const MagSample *mag,
                                           FlightState phase) {
  estimate_.accel_correction_used = false;
  estimate_.mag_correction_used = false;

  if (!imu.valid || !imu.fresh || imu.fifo_overrun) {
    return estimate_;
  }
  for (int i = 0; i < 3; ++i) {
    if (!isfinite(imu.gyro_radps_b[i]) || !isfinite(imu.accel_mps2_b[i])) {
      return estimate_;
    }
  }

  float gyro_b[3];
  float accel_b[3];
  rotateVec(config_.imu_mount, imu.gyro_radps_b, gyro_b);
  rotateVec(config_.imu_mount, imu.accel_mps2_b, accel_b);

  if (!have_prev_time_) {
    have_prev_time_ = true;
    prev_timestamp_us_ = imu.timestamp_us;
    estimate_.timestamp_us = imu.timestamp_us;
    if (!initialized_) {
      const float a_norm = vecNorm(accel_b);
      if (a_norm > 0.5f * kG && a_norm < 1.5f * kG) {
        // Initialize level/tilt from gravity vector (NED +Z down).
        const float ax = accel_b[0] / a_norm;
        const float ay = accel_b[1] / a_norm;
        const float az = accel_b[2] / a_norm;
        const float roll = atan2f(-ay, -az);
        const float pitch = atan2f(ax, sqrtf(ay * ay + az * az));
        const float cr = cosf(roll * 0.5f), sr = sinf(roll * 0.5f);
        const float cp = cosf(pitch * 0.5f), sp = sinf(pitch * 0.5f);
        estimate_.q_nb[0] = cr * cp;
        estimate_.q_nb[1] = sr * cp;
        estimate_.q_nb[2] = cr * sp;
        estimate_.q_nb[3] = -sr * sp;
        normalizeQuat(estimate_.q_nb);
      } else {
        estimate_.q_nb[0] = 1.0f;
        estimate_.q_nb[1] = 0.0f;
        estimate_.q_nb[2] = 0.0f;
        estimate_.q_nb[3] = 0.0f;
      }
      initialized_ = true;
      estimate_.valid = true;
      estimate_.heading_source = HeadingSource::kRelativeYaw;
      quatToEulerDeg(estimate_.q_nb, &estimate_.roll_deg, &estimate_.pitch_deg, &estimate_.yaw_deg);
    }
    return estimate_;
  }

  const uint32_t dt_us = elapsedUs(imu.timestamp_us, prev_timestamp_us_);
  prev_timestamp_us_ = imu.timestamp_us;
  if (dt_us == 0u || static_cast<float>(dt_us) > config_.max_dt_us) {
    return estimate_;
  }
  const float dt_s = static_cast<float>(dt_us) * 1e-6f;

  // Phase-aware stillness ZARU & bias estimation (ONLY in SAFE/READY/TEST/LANDED).
  const bool allow_corrections = isPadOrLanded(phase);
  const float gyro_norm = vecNorm(gyro_b);
  const float accel_norm = vecNorm(accel_b);
  const bool raw_still = allow_corrections &&
                         !imu.accel_saturated && !imu.gyro_saturated &&
                         gyro_norm < config_.stillness_gyro_max_radps &&
                         fabsf(accel_norm - kG) < config_.stillness_accel_tol_mps2;
  if (raw_still) {
    if (!stillness_timer_active_) {
      stillness_timer_active_ = true;
      stillness_start_us_ = imu.timestamp_us;
    }
    if (elapsedUs(imu.timestamp_us, stillness_start_us_) >= config_.stillness_window_us) {
      estimate_.stillness = true;
      const float a = config_.bias_alpha;
      for (int i = 0; i < 3; ++i) {
        estimate_.gyro_bias_radps[i] =
            a * gyro_b[i] + (1.0f - a) * estimate_.gyro_bias_radps[i];
      }
    } else {
      estimate_.stillness = false;
    }
  } else {
    stillness_timer_active_ = false;
    estimate_.stillness = false;
  }

  // Compensated body angular rate.
  float omega[3] = {
      gyro_b[0] - estimate_.gyro_bias_radps[0],
      gyro_b[1] - estimate_.gyro_bias_radps[1],
      gyro_b[2] - estimate_.gyro_bias_radps[2],
  };

  // Optional accel & mag complementary corrections (gated strictly by phase!).
  if (allow_corrections && !imu.accel_saturated &&
      fabsf(accel_norm - kG) < config_.stillness_accel_tol_mps2 * 2.0f &&
      accel_norm > 1e-3f) {
    // At rest, accelerometer measures upward reaction force (-Z in NED).
    const float a_unit[3] = {
        accel_b[0] / accel_norm,
        accel_b[1] / accel_norm,
        accel_b[2] / accel_norm,
    };
    const float ned_up[3] = {0.0f, 0.0f, -1.0f};
    float est_up_b[3];
    rotateVecByQuatConj(estimate_.q_nb, ned_up, est_up_b);
    float err_a[3];
    cross(a_unit, est_up_b, err_a);
    for (int i = 0; i < 3; ++i) {
      omega[i] += config_.kp_accel * err_a[i];
    }
    estimate_.accel_correction_used = true;
  }

  if (allow_corrections && config_.enable_magnetometer &&
      mag != nullptr && mag->fresh && mag->valid &&
      !mag->overrun && !mag->saturated && mag->calibration_valid) {
    float mag_b[3];
    rotateVec(config_.mag_mount, mag->field_uT_b, mag_b);
    const float m_norm = vecNorm(mag_b);
    if (m_norm > 1.0f && isfinite(m_norm)) {
      const float m_unit[3] = {mag_b[0] / m_norm, mag_b[1] / m_norm, mag_b[2] / m_norm};
      // Rotate measured field into NED, flatten to horizontal plane, compare to North (+X).
      float m_ned[3];
      rotateVecByQuat(estimate_.q_nb, m_unit, m_ned);
      const float h_norm = sqrtf(m_ned[0] * m_ned[0] + m_ned[1] * m_ned[1]);
      if (h_norm > 1e-3f) {
        const float b_ned[3] = {h_norm, 0.0f, m_ned[2]};
        float est_mag_b[3];
        rotateVecByQuatConj(estimate_.q_nb, b_ned, est_mag_b);
        float err_m[3];
        cross(m_unit, est_mag_b, err_m);
        for (int i = 0; i < 3; ++i) {
          omega[i] += config_.kp_mag * err_m[i];
        }
        estimate_.mag_correction_used = true;
        mag_ever_fused_ = true;
      }
    }
  }

  // CRITICAL: Always propagate quaternion using gyro rate (never freeze on accel == 0!).
  const float omega_q[4] = {0.0f, omega[0], omega[1], omega[2]};
  float q_dot[4];
  quatMultiply(estimate_.q_nb, omega_q, q_dot);
  for (int i = 0; i < 4; ++i) {
    estimate_.q_nb[i] += 0.5f * q_dot[i] * dt_s;
  }
  normalizeQuat(estimate_.q_nb);

  initialized_ = true;
  estimate_.valid = true;
  estimate_.timestamp_us = imu.timestamp_us;
  estimate_.heading_source =
      (allow_corrections && mag_ever_fused_) ? HeadingSource::kMagnetic
                                             : HeadingSource::kRelativeYaw;
  quatToEulerDeg(estimate_.q_nb, &estimate_.roll_deg, &estimate_.pitch_deg, &estimate_.yaw_deg);
  return estimate_;
}

const AttitudeEstimate &AttitudeEstimator::estimate() const {
  return estimate_;
}

}  // namespace core
}  // namespace rocket
