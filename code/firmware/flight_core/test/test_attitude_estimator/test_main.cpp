#include <math.h>
#include <unity.h>

#include "navigation/attitude_estimator.h"

using namespace rocket::core;

namespace {

ImuSample makeImu(uint32_t ts_us, float ax, float ay, float az, float gx, float gy, float gz) {
  ImuSample s;
  s.timestamp_us = ts_us;
  s.accel_mps2_b[0] = ax;
  s.accel_mps2_b[1] = ay;
  s.accel_mps2_b[2] = az;
  s.gyro_radps_b[0] = gx;
  s.gyro_radps_b[1] = gy;
  s.gyro_radps_b[2] = gz;
  s.fresh = true;
  s.valid = true;
  return s;
}

}  // namespace

void setUp() {}
void tearDown() {}

void testResetStartsInvalid() {
  AttitudeEstimator est;
  TEST_ASSERT_FALSE(est.estimate().valid);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(HeadingSource::kNone),
                          static_cast<uint8_t>(est.estimate().heading_source));
}

void testZeroAccelFreeFallContinuesGyroPropagation() {
  // CRITICAL fix check: legacy AttitudeEstimator froze when accel == 0.
  AttitudeEstimator est;
  est.update(makeImu(0, 0.0f, 0.0f, -9.80665f, 0.0f, 0.0f, 0.0f), nullptr, FlightState::kSafe);
  const float yaw_rate = 0.5f;  // rad/s
  for (int i = 1; i <= 200; ++i) {
    est.update(makeImu(static_cast<uint32_t>(i * 5000), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, yaw_rate),
               nullptr,
               FlightState::kAscent);
  }
  TEST_ASSERT_TRUE(est.estimate().valid);
  TEST_ASSERT_FLOAT_WITHIN(2.0f, 0.5f * 57.2957795f, est.estimate().yaw_deg);
}

void testMain9AxisMagFusionSetsMagneticHeadingSource() {
  AttitudeConfig cfg;
  cfg.enable_magnetometer = true;
  AttitudeEstimator est(cfg);
  MagSample mag;
  mag.field_uT_b[0] = 30.0f;
  mag.field_uT_b[1] = 0.0f;
  mag.field_uT_b[2] = 40.0f;
  mag.fresh = true;
  mag.valid = true;
  mag.calibration_valid = true;

  est.update(makeImu(0, 0, 0, -9.80665f, 0, 0, 0), &mag, FlightState::kSafe);
  const auto out = est.update(makeImu(5000, 0, 0, -9.80665f, 0, 0, 0), &mag, FlightState::kSafe);
  TEST_ASSERT_TRUE(out.mag_correction_used);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(HeadingSource::kMagnetic),
                          static_cast<uint8_t>(out.heading_source));
}

void testBackup6AxisReportsRelativeYaw() {
  AttitudeConfig cfg;
  cfg.enable_magnetometer = false;
  AttitudeEstimator est(cfg);
  est.update(makeImu(0, 0, 0, -9.80665f, 0, 0, 0), nullptr, FlightState::kSafe);
  const auto out = est.update(makeImu(5000, 0, 0, -9.80665f, 0, 0, 0), nullptr, FlightState::kSafe);
  TEST_ASSERT_FALSE(out.mag_correction_used);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(HeadingSource::kRelativeYaw),
                          static_cast<uint8_t>(out.heading_source));
}

void testStillnessZaruConvergesGyroBiasInSafe() {
  AttitudeConfig cfg;
  cfg.stillness_window_us = 200000u;  // 0.2 s for fast test
  cfg.bias_alpha = 0.2f;
  AttitudeEstimator est(cfg);
  for (int i = 0; i <= 100; ++i) {
    est.update(makeImu(static_cast<uint32_t>(i * 5000), 0, 0, -9.80665f, 0.01f, -0.01f, 0.02f),
               nullptr,
               FlightState::kSafe);
  }
  TEST_ASSERT_TRUE(est.estimate().stillness);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.02f, est.estimate().gyro_bias_radps[2]);
}

void testArmedLocksGyroBias() {
  AttitudeConfig cfg;
  cfg.stillness_window_us = 100000u;
  AttitudeEstimator est(cfg);
  est.update(makeImu(0, 0, 0, -9.80665f, 0.0f, 0.0f, 0.0f), nullptr, FlightState::kArmed);
  for (int i = 1; i <= 50; ++i) {
    est.update(makeImu(static_cast<uint32_t>(i * 5000), 0, 0, -9.80665f, 0.02f, 0.0f, 0.0f),
               nullptr,
               FlightState::kArmed);
  }
  TEST_ASSERT_FALSE(est.estimate().stillness);
  TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, est.estimate().gyro_bias_radps[0]);
}

void testAscentDisablesAccelAndMagCorrection() {
  AttitudeConfig cfg;
  cfg.enable_magnetometer = true;
  AttitudeEstimator est(cfg);
  MagSample mag;
  mag.field_uT_b[0] = 30.0f;
  mag.fresh = true;
  mag.valid = true;
  mag.calibration_valid = true;
  est.update(makeImu(0, 0, 0, -9.80665f, 0, 0, 0), &mag, FlightState::kSafe);
  const auto pad_out = est.update(makeImu(5000, 0, 0, -9.80665f, 0, 0, 0), &mag, FlightState::kSafe);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(HeadingSource::kMagnetic),
                          static_cast<uint8_t>(pad_out.heading_source));
  const auto out = est.update(makeImu(10000, 0, 0, -9.80665f, 0, 0, 0), &mag, FlightState::kAscent);
  TEST_ASSERT_FALSE(out.accel_correction_used);
  TEST_ASSERT_FALSE(out.mag_correction_used);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(HeadingSource::kRelativeYaw),
                          static_cast<uint8_t>(out.heading_source));
}

void testMountRotationApplied() {
  AttitudeConfig cfg;
  // 90 deg rotation around Z: body_x = sensor_y, body_y = -sensor_x
  cfg.imu_mount[0] = 0; cfg.imu_mount[1] = 1; cfg.imu_mount[2] = 0;
  cfg.imu_mount[3] = -1; cfg.imu_mount[4] = 0; cfg.imu_mount[5] = 0;
  cfg.imu_mount[6] = 0; cfg.imu_mount[7] = 0; cfg.imu_mount[8] = 1;
  AttitudeEstimator est(cfg);
  est.update(makeImu(0, 0, 0, -9.80665f, 0, 0, 0), nullptr, FlightState::kAscent);
  for (int i = 1; i <= 20; ++i) {
    // 1 rad/s on sensor_y maps to body_x (roll)
    est.update(makeImu(static_cast<uint32_t>(i * 5000), 0, 0, 0, 0, 1.0f, 0),
               nullptr,
               FlightState::kAscent);
  }
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 0.1f * 57.2957795f, est.estimate().roll_deg);
}

void testMicrosWrapSafe() {
  AttitudeEstimator est;
  est.update(makeImu(0xFFFFF000u, 0, 0, -9.80665f, 0, 0, 0), nullptr, FlightState::kAscent);
  const auto out = est.update(makeImu(0x00001000u, 0, 0, 0, 0, 0, 1.0f), nullptr, FlightState::kAscent);
  TEST_ASSERT_TRUE(out.valid);
  TEST_ASSERT_GREATER_THAN_FLOAT(0.1f, out.yaw_deg);
}

void testFifoOverrunSampleSkipped() {
  AttitudeEstimator est;
  est.update(makeImu(0, 0, 0, -9.80665f, 0, 0, 0), nullptr, FlightState::kSafe);
  auto bad = makeImu(5000, 0, 0, -9.80665f, 5.0f, 0, 0);
  bad.fifo_overrun = true;
  const auto out = est.update(bad, nullptr, FlightState::kAscent);
  TEST_ASSERT_EQUAL_UINT32(0, out.timestamp_us);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testResetStartsInvalid);
  RUN_TEST(testZeroAccelFreeFallContinuesGyroPropagation);
  RUN_TEST(testMain9AxisMagFusionSetsMagneticHeadingSource);
  RUN_TEST(testBackup6AxisReportsRelativeYaw);
  RUN_TEST(testStillnessZaruConvergesGyroBiasInSafe);
  RUN_TEST(testArmedLocksGyroBias);
  RUN_TEST(testAscentDisablesAccelAndMagCorrection);
  RUN_TEST(testMountRotationApplied);
  RUN_TEST(testMicrosWrapSafe);
  RUN_TEST(testFifoOverrunSampleSkipped);
  return UNITY_END();
}
