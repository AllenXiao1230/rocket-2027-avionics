#pragma once

#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace core {

struct AltitudeFilterInputs {
  uint32_t now_ms = 0;
  bool baro_valid = false;
  float baro_altitude_m = 0.0f;
  bool gps_valid = false;
  float gps_altitude_m = 0.0f;
};

class IAltitudeFilter {
 public:
  virtual ~IAltitudeFilter() = default;
  virtual void reset() = 0;
  virtual AltitudeEstimate update(const AltitudeFilterInputs &inputs) = 0;
  virtual const AltitudeEstimate &estimate() const = 0;
};

struct AltitudeEstimatorConfig {
  uint32_t min_velocity_interval_ms = 10;
  uint32_t max_velocity_interval_ms = 1000;
  uint32_t stale_timeout_ms = 1000;
  float velocity_filter_alpha = 0.2f;
  // Transonic/pressure-shock single-sample spike guard (m/s).
  float max_plausible_rate_mps = 350.0f;
  bool enable_median3 = true;
};

class BaroAltitudeEstimator final : public IAltitudeFilter {
 public:
  explicit BaroAltitudeEstimator(
      const AltitudeEstimatorConfig &config = AltitudeEstimatorConfig());

  void reset() override;
  AltitudeEstimate update(const AltitudeFilterInputs &inputs) override;
  const AltitudeEstimate &estimate() const override;

 private:
  static float median3(float a, float b, float c);
  static float clampAlpha(float alpha);

  AltitudeEstimatorConfig config_;
  AltitudeEstimate estimate_;
  float baro_hist_[3] = {0.0f, 0.0f, 0.0f};
  uint8_t baro_hist_count_ = 0;
  bool have_prev_alt_ = false;
  float prev_alt_m_ = 0.0f;
  uint32_t prev_alt_ms_ = 0;
  uint8_t prev_source_ = 0;
};

}  // namespace core
}  // namespace rocket
