#pragma once

#include <stdint.h>

#include "model/flight_types.h"

namespace rocket {
namespace core {

struct FlightThresholds {
  float liftoff_accel_g = 3.0f;
  float liftoff_vertical_speed_mps = 10.0f;
  float liftoff_confirm_altitude_m = 40.0f;       // Pad-bump guard
  float apogee_vertical_speed_mps = -0.5f;
  float drogue_min_relative_altitude_m = 2500.0f; // 2026-12-29 decision
  float drogue_max_vertical_speed_mps = 5.0f;
  float main_max_relative_altitude_m = 300.0f;    // Telemetry observation only
  float main_max_vertical_speed_mps = 5.0f;
  float landing_max_relative_altitude_m = 30.0f;
  float landing_max_vertical_speed_mps = 5.0f;

  uint32_t liftoff_hold_ms = 100;
  uint32_t liftoff_confirm_hold_ms = 5000;
  uint32_t false_liftoff_revert_ms = 12000;
  uint32_t apogee_hold_ms = 500;
  uint32_t drogue_hold_ms = 500;
  uint32_t after_apogee_ms = 500;
  uint32_t second_drogue_delay_ms = 0;            // ADR-0017: Backup standby waits for takeover, no unconditional double-fire
  uint32_t main_hold_ms = 500;
  uint32_t landing_hold_ms = 500;
  uint32_t apogee_fallback_ms = 25000;
  uint32_t drogue_fallback_ms = 25000;
  uint32_t stuck_ascent_fallback_ms = 30000;      // Compound fault guard (e.g. frozen baro)
  uint32_t main_baro_invalid_fallback_ms = 125000; // Observation only
};

struct FlightInputs {
  uint32_t now_ms = 0;
  bool physical_safe_high = false;     // MAIN_SAFE / BACKUP_SAFE (HIGH = armable)
  bool arm_authorized = false;         // Dual Acceptance + Pre-Arm Gate passed
  bool disarm_requested = false;
  bool ground_test_active = false;
  bool fatal_fault = false;

  bool acceleration_valid = false;
  float acceleration_magnitude_g = 0.0f;
  bool altitude_valid = false;
  float altitude_m = 0.0f;
  bool vertical_speed_valid = false;
  float vertical_speed_mps = 0.0f;
  bool water_detected = false;

  AuthorityState authority_state = AuthorityState::kMainPrimary;
};

struct FlightEvents {
  bool state_changed = false;
  bool liftoff_detected = false;
  bool liftoff_confirmed_latched = false;
  bool false_liftoff_reverted = false;
  bool apogee_detected = false;
  bool drogue_request = false;         // Role-aware (ADR-0017): Main immediate; Backup ONLY on kBackupTakeover
  bool main_observation_satisfied = false;
  bool landed_detected = false;
};

class FlightStateMachine {
 public:
  explicit FlightStateMachine(
      FcId role = FcId::kMain,
      const FlightThresholds &thresholds = FlightThresholds());

  void reset();
  void restoreInFlightState(FlightState restored_state,
                            uint32_t prior_flight_elapsed_ms,
                            float altitude_zero_m,
                            bool altitude_zero_valid,
                            bool liftoff_confirmed,
                            bool drogue_commanded,
                            uint32_t now_ms);

  FlightEvents update(const FlightInputs &inputs);

  FlightState state() const { return state_; }
  FcId role() const { return role_; }
  bool liftoffConfirmed() const { return liftoff_confirmed_; }
  bool drogueCommanded() const { return drogue_commanded_; }
  bool altitudeZeroValid() const { return altitude_zero_valid_; }
  float altitudeZeroM() const { return altitude_zero_m_; }
  uint32_t flightElapsedMs(uint32_t now_ms) const;
  bool isInFlight() const;
  bool isPostLaunchLocked() const;
  const FlightThresholds &thresholds() const { return thresholds_; }

 private:
  static bool held(bool cond, uint32_t &timer_start_ms, uint32_t now_ms, uint32_t hold_ms);
  void resetFlightTracking();
  void clearConditionTimers();

  FcId role_;
  FlightThresholds thresholds_;
  FlightState state_ = FlightState::kSafe;
  FlightState previous_state_ = FlightState::kSafe;

  bool altitude_zero_valid_ = false;
  float altitude_zero_m_ = 0.0f;
  bool liftoff_confirmed_ = false;
  bool drogue_commanded_ = false;
  bool drogue_criteria_latched_ = false;
  bool main_obs_latched_ = false;

  uint32_t prior_flight_elapsed_ms_ = 0;
  uint32_t liftoff_ms_ = 0;
  uint32_t apogee_ms_ = 0;
  uint32_t drogue_criteria_ms_ = 0;
  uint32_t last_ascent_sample_ms_ = 0;
  uint32_t liftoff_confirm_accum_ms_ = 0;

  uint32_t liftoff_hold_start_ = 0;
  uint32_t apogee_hold_start_ = 0;
  uint32_t drogue_hold_start_ = 0;
  uint32_t main_hold_start_ = 0;
  uint32_t landing_hold_start_ = 0;
};

}  // namespace core
}  // namespace rocket
