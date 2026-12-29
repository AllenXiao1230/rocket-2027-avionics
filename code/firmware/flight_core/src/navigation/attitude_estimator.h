#pragma once

#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace core {

// Fusion-style phase-aware 9-axis / 6-axis quaternion complementary AHRS
// implementing docs/ATTITUDE_ESTIMATION_PLAN.md:
//   - Gyro propagation ALWAYS advances q_nb even during free-fall (accel == 0)
//     or when mag is absent/rejected (fixes the legacy attitude freeze bug).
//   - Stillness ZARU gyro bias learning runs ONLY in kSafe, kReady, or kLanded.
//   - kArmed locks bias & calibration.
//   - kAscent..kDescent run pure gyro propagation (accel & mag gated off).
//   - Main (enable_magnetometer=true) reports kMagnetic when mag is fused;
//     Backup (enable_magnetometer=false) reports kRelativeYaw.

struct AttitudeConfig {
  bool enable_magnetometer = false;
  float kp_accel = 0.5f;
  float kp_mag = 0.3f;
  float stillness_gyro_max_radps = 0.0436332f;  // ~2.5 deg/s
  float stillness_accel_tol_mps2 = 0.4903325f;  // ~0.05 g
  uint32_t stillness_window_us = 2000000u;      // 2.0 s
  float bias_alpha = 0.01f;
  float max_dt_us = 500000.0f;                  // 0.5 s safety cap
  // Single mount rotation matrix (sensor frame -> body frame +X nose, +Y right, +Z down).
  float imu_mount[9] = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  float mag_mount[9] = {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
};

class AttitudeEstimator {
 public:
  explicit AttitudeEstimator(const AttitudeConfig &config = AttitudeConfig());

  void reset();
  AttitudeEstimate update(const ImuSample &imu,
                          const MagSample *mag,
                          FlightState phase);
  const AttitudeEstimate &estimate() const;

  static void quatToEulerDeg(const float q[4],
                             float *roll_deg,
                             float *pitch_deg,
                             float *yaw_deg);

 private:
  static void rotateVec(const float m[9], const float in[3], float out[3]);
  static void normalizeQuat(float q[4]);
  static void quatMultiply(const float a[4], const float b[4], float out[4]);
  static bool isPadOrLanded(FlightState phase);

  AttitudeConfig config_;
  AttitudeEstimate estimate_;
  bool have_prev_time_ = false;
  uint32_t prev_timestamp_us_ = 0;
  bool initialized_ = false;
  bool stillness_timer_active_ = false;
  uint32_t stillness_start_us_ = 0;
  bool mag_ever_fused_ = false;
};

}  // namespace core
}  // namespace rocket
