#include "navigation/altitude_estimator.h"

#include <math.h>

namespace rocket {
namespace core {

BaroAltitudeEstimator::BaroAltitudeEstimator(const AltitudeEstimatorConfig &config)
    : config_(config) {
  config_.velocity_filter_alpha = clampAlpha(config_.velocity_filter_alpha);
  reset();
}

void BaroAltitudeEstimator::reset() {
  estimate_ = AltitudeEstimate();
  baro_hist_[0] = 0.0f;
  baro_hist_[1] = 0.0f;
  baro_hist_[2] = 0.0f;
  baro_hist_count_ = 0;
  have_prev_alt_ = false;
  prev_alt_m_ = 0.0f;
  prev_alt_ms_ = 0;
  prev_source_ = 0;
}

float BaroAltitudeEstimator::median3(float a, float b, float c) {
  if (a > b) {
    const float t = a;
    a = b;
    b = t;
  }
  if (b > c) {
    const float t = b;
    b = c;
    c = t;
  }
  if (a > b) {
    b = a;
  }
  return b;
}

float BaroAltitudeEstimator::clampAlpha(float alpha) {
  if (!isfinite(alpha)) {
    return 0.2f;
  }
  if (alpha < 0.0f) {
    return 0.0f;
  }
  if (alpha > 1.0f) {
    return 1.0f;
  }
  return alpha;
}

AltitudeEstimate BaroAltitudeEstimator::update(const AltitudeFilterInputs &inputs) {
  bool selected_valid = false;
  float selected_alt = 0.0f;
  uint8_t selected_source = 0;

  bool baro_spike_rejected = false;
  if (inputs.baro_valid && isfinite(inputs.baro_altitude_m)) {
    // Reject single-sample transonic pressure spikes before updating history.
    if (have_prev_alt_ && prev_source_ == 1 && config_.max_plausible_rate_mps > 0.0f) {
      const uint32_t dt_ms = elapsedMs(inputs.now_ms, prev_alt_ms_);
      if (dt_ms > 0 && dt_ms <= config_.max_velocity_interval_ms) {
        const float dt_s = static_cast<float>(dt_ms) * 0.001f;
        const float rate = fabsf(inputs.baro_altitude_m - prev_alt_m_) / dt_s;
        if (rate > config_.max_plausible_rate_mps) {
          estimate_.rejected_spikes++;
          if (dt_ms > config_.stale_timeout_ms) {
            estimate_.altitude_valid = false;
            estimate_.vertical_speed_valid = false;
            estimate_.source = 0;
            baro_spike_rejected = true;
          } else {
            return estimate_;
          }
        }
      }
    }

    if (!baro_spike_rejected) {
      float filtered = inputs.baro_altitude_m;
      if (config_.enable_median3) {
        baro_hist_[0] = baro_hist_[1];
        baro_hist_[1] = baro_hist_[2];
        baro_hist_[2] = inputs.baro_altitude_m;
        if (baro_hist_count_ < 3) {
          baro_hist_count_++;
        }
        if (baro_hist_count_ == 3) {
          filtered = median3(baro_hist_[0], baro_hist_[1], baro_hist_[2]);
        }
      }
      selected_valid = true;
      selected_alt = filtered;
      selected_source = 1;
    }
  }
  if (!selected_valid && inputs.gps_valid && isfinite(inputs.gps_altitude_m)) {
    selected_valid = true;
    selected_alt = inputs.gps_altitude_m;
    selected_source = 2;
  }

  if (selected_valid) {
    estimate_.altitude_valid = true;
    estimate_.altitude_m = selected_alt;
    estimate_.source = selected_source;

    if (have_prev_alt_ && prev_source_ == selected_source) {
      const uint32_t dt_ms = elapsedMs(inputs.now_ms, prev_alt_ms_);
      if (dt_ms >= config_.min_velocity_interval_ms &&
          dt_ms <= config_.max_velocity_interval_ms) {
        const float raw_vz =
            (selected_alt - prev_alt_m_) / (static_cast<float>(dt_ms) * 0.001f);
        if (estimate_.vertical_speed_valid) {
          const float a = config_.velocity_filter_alpha;
          estimate_.vertical_speed_mps =
              a * raw_vz + (1.0f - a) * estimate_.vertical_speed_mps;
        } else {
          estimate_.vertical_speed_mps = raw_vz;
          estimate_.vertical_speed_valid = true;
        }
        prev_alt_m_ = selected_alt;
        prev_alt_ms_ = inputs.now_ms;
      } else if (dt_ms > config_.max_velocity_interval_ms) {
        prev_alt_m_ = selected_alt;
        prev_alt_ms_ = inputs.now_ms;
        if (dt_ms > config_.stale_timeout_ms) {
          estimate_.vertical_speed_valid = false;
        }
      }
    } else {
      have_prev_alt_ = true;
      prev_alt_m_ = selected_alt;
      prev_alt_ms_ = inputs.now_ms;
      prev_source_ = selected_source;
      estimate_.vertical_speed_valid = false;
    }
  } else if (have_prev_alt_ &&
             elapsedMs(inputs.now_ms, prev_alt_ms_) > config_.stale_timeout_ms) {
    estimate_.altitude_valid = false;
    estimate_.vertical_speed_valid = false;
    estimate_.source = 0;
  }

  return estimate_;
}

const AltitudeEstimate &BaroAltitudeEstimator::estimate() const {
  return estimate_;
}

}  // namespace core
}  // namespace rocket
