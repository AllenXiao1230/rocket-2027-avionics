#include <unity.h>

#include "navigation/altitude_estimator.h"

using namespace rocket::core;

void setUp() {}
void tearDown() {}

void testResetStartsInvalid() {
  BaroAltitudeEstimator est;
  TEST_ASSERT_FALSE(est.estimate().altitude_valid);
  TEST_ASSERT_FALSE(est.estimate().vertical_speed_valid);
  TEST_ASSERT_EQUAL_UINT8(0, est.estimate().source);
}

void testBaroTakesPriorityOverGps() {
  BaroAltitudeEstimator est;
  AltitudeFilterInputs in{1000, true, 120.0f, true, 150.0f};
  const auto out = est.update(in);
  TEST_ASSERT_TRUE(out.altitude_valid);
  TEST_ASSERT_EQUAL_UINT8(1, out.source);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 120.0f, out.altitude_m);
}

void testGpsFallbackWhenBaroInvalid() {
  BaroAltitudeEstimator est;
  AltitudeFilterInputs in{1000, false, 0.0f, true, 450.0f};
  const auto out = est.update(in);
  TEST_ASSERT_TRUE(out.altitude_valid);
  TEST_ASSERT_EQUAL_UINT8(2, out.source);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 450.0f, out.altitude_m);
}

void testTransonicSpikeRejectedWithoutCorruptingVelocity() {
  BaroAltitudeEstimator est;
  est.update({1000, true, 100.0f, false, 0.0f});
  est.update({1020, true, 102.0f, false, 0.0f});
  est.update({1040, true, 104.0f, false, 0.0f});
  // +200 m in 20 ms = 10,000 m/s shock spike!
  const auto spike = est.update({1060, true, 304.0f, false, 0.0f});
  TEST_ASSERT_EQUAL_UINT32(1, spike.rejected_spikes);
  TEST_ASSERT_LESS_THAN_FLOAT(150.0f, spike.altitude_m);
  TEST_ASSERT_LESS_THAN_FLOAT(150.0f, spike.vertical_speed_mps);
}

void testVerticalSpeedLowPassFilter() {
  AltitudeEstimatorConfig cfg;
  cfg.enable_median3 = false;
  cfg.velocity_filter_alpha = 0.2f;
  BaroAltitudeEstimator est(cfg);
  est.update({0, true, 0.0f, false, 0.0f});
  const auto s1 = est.update({100, true, 10.0f, false, 0.0f});  // 100 m/s
  TEST_ASSERT_TRUE(s1.vertical_speed_valid);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 100.0f, s1.vertical_speed_mps);
  const auto s2 = est.update({200, true, 10.0f, false, 0.0f});  // 0 m/s -> 80 m/s
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 80.0f, s2.vertical_speed_mps);
}

void testStaleTimeoutInvalidatesEstimate() {
  BaroAltitudeEstimator est;
  est.update({1000, true, 50.0f, false, 0.0f});
  const auto stale = est.update({2500, false, 0.0f, false, 0.0f});
  TEST_ASSERT_FALSE(stale.altitude_valid);
  TEST_ASSERT_FALSE(stale.vertical_speed_valid);
}

void testWrapSafeMillisElapsed() {
  BaroAltitudeEstimator est;
  const uint32_t t0 = 0xFFFFFFCEu;  // 50 ms before wrap
  est.update({t0, true, 100.0f, false, 0.0f});
  const auto s1 = est.update({50u, true, 105.0f, false, 0.0f});  // dt = 100 ms
  TEST_ASSERT_TRUE(s1.vertical_speed_valid);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 50.0f, s1.vertical_speed_mps);
}

void testResetClearsRejectedSpikes() {
  BaroAltitudeEstimator est;
  est.update({100, true, 10.0f, false, 0.0f});
  est.update({120, true, 500.0f, false, 0.0f});
  TEST_ASSERT_EQUAL_UINT32(1, est.estimate().rejected_spikes);
  est.reset();
  TEST_ASSERT_EQUAL_UINT32(0, est.estimate().rejected_spikes);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testResetStartsInvalid);
  RUN_TEST(testBaroTakesPriorityOverGps);
  RUN_TEST(testGpsFallbackWhenBaroInvalid);
  RUN_TEST(testTransonicSpikeRejectedWithoutCorruptingVelocity);
  RUN_TEST(testVerticalSpeedLowPassFilter);
  RUN_TEST(testStaleTimeoutInvalidatesEstimate);
  RUN_TEST(testWrapSafeMillisElapsed);
  RUN_TEST(testResetClearsRejectedSpikes);
  return UNITY_END();
}
