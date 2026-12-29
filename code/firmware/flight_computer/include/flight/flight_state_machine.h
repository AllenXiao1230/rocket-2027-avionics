#pragma once

#include <math.h>
#include <stdint.h>

namespace rocket {
namespace flight {

enum class FlightState : uint8_t {
  kTest = 0,
  kIdle = 1,
  kPreflight = 2,
  kAscent = 3,
  kApogee = 4,
  kDescent = 5,
  kLanded = 6,
  kAbort = 99,
};

struct FlightThresholds {
  float liftoff_accel_g;
  float liftoff_vertical_speed_mps;
  float liftoff_confirm_altitude_m;
  float apogee_vertical_speed_mps;
  float drogue_min_relative_altitude_m;
  float drogue_max_vertical_speed_mps;
  float main_max_relative_altitude_m;
  float main_max_vertical_speed_mps;
  float landing_max_relative_altitude_m;
  float landing_max_vertical_speed_mps;
  uint32_t liftoff_hold_ms;
  uint32_t liftoff_confirm_hold_ms;
  uint32_t false_liftoff_revert_ms;
  uint32_t apogee_hold_ms;
  uint32_t drogue_hold_ms;
  uint32_t second_drogue_delay_ms;
  uint32_t main_hold_ms;
  uint32_t landing_hold_ms;
  uint32_t after_apogee_ms;
  uint32_t apogee_fallback_ms;
  uint32_t drogue_fallback_ms;

  FlightThresholds()
      : liftoff_accel_g(3.0f),
        liftoff_vertical_speed_mps(10.0f),
        liftoff_confirm_altitude_m(40.0f),        // Pad-bump guard: >40 m AGL.
        apogee_vertical_speed_mps(-0.5f),
        drogue_min_relative_altitude_m(2500.0f),  // 2026-12-29 decision (V12 min apogee 2,843 m).
        drogue_max_vertical_speed_mps(5.0f),
        main_max_relative_altitude_m(300.0f),     // Telemetry observation only; fuse-cutter owns main.
        main_max_vertical_speed_mps(5.0f),
        landing_max_relative_altitude_m(30.0f),
        landing_max_vertical_speed_mps(5.0f),
        liftoff_hold_ms(100),                     // >3 g held for 100 ms.
        liftoff_confirm_hold_ms(5000),            // >40 m accumulated for 5 s latches liftoff.
        false_liftoff_revert_ms(12000),           // Revert to preflight if pad bump never climbs.
        apogee_hold_ms(500),                      // 500+500+500 ms = 1.5 s (do not lengthen).
        drogue_hold_ms(500),
        second_drogue_delay_ms(800),              // Adjustable 2nd CO2 unconditional delay (tentative 0.8 s).
        main_hold_ms(500),
        landing_hold_ms(500),
        after_apogee_ms(500),
        apogee_fallback_ms(25000),                // 25 s from liftoff (checked in kAscent).
        drogue_fallback_ms(25000) {}              // 25 s from liftoff (checked in kApogee after after_apogee_ms).
};

struct FlightInputs {
  uint32_t now_ms;
  bool legacy_safety_high;
  bool acceleration_valid;
  float acceleration_magnitude_g;
  bool altitude_valid;
  float altitude_m;
  bool vertical_speed_valid;
  float vertical_speed_mps;
  bool water_detected;

  FlightInputs()
      : now_ms(0),
        legacy_safety_high(false),
        acceleration_valid(false),
        acceleration_magnitude_g(0.0f),
        altitude_valid(false),
        altitude_m(0.0f),
        vertical_speed_valid(false),
        vertical_speed_mps(0.0f),
        water_detected(false) {}
};

struct FlightEvents {
  bool state_changed;
  bool liftoff_detected;
  bool liftoff_confirmed_latched;
  bool false_liftoff_reverted;
  bool apogee_detected;
  bool drogue_criteria_satisfied;
  bool second_drogue_criteria_satisfied;
  bool main_criteria_satisfied;
  bool landed_detected;

  FlightEvents()
      : state_changed(false),
        liftoff_detected(false),
        liftoff_confirmed_latched(false),
        false_liftoff_reverted(false),
        apogee_detected(false),
        drogue_criteria_satisfied(false),
        second_drogue_criteria_satisfied(false),
        main_criteria_satisfied(false),
        landed_detected(false) {}
};

class FlightStateMachine {
 public:
  explicit FlightStateMachine(
      const FlightThresholds &thresholds = FlightThresholds())
      : thresholds_(thresholds) {
    reset();
  }

  void reset() {
    state_ = FlightState::kIdle;
    previous_state_ = FlightState::kIdle;
    resetFlightTracking();
  }

  // Restores an active in-flight session after an unexpected MCU reboot.
  // prior_flight_elapsed_ms carries time accumulated before reset without
  // unsigned underflow even when now_ms starts near zero.
  void restoreInFlightState(FlightState restored_state,
                            uint32_t prior_flight_elapsed_ms,
                            float altitude_zero_m,
                            bool altitude_zero_valid,
                            bool liftoff_confirmed,
                            uint32_t now_ms) {
    resetFlightTracking();
    state_ = restored_state;
    previous_state_ = restored_state;
    prior_flight_elapsed_ms_ = prior_flight_elapsed_ms;
    liftoff_ms_ = now_ms == 0 ? 1U : now_ms;
    altitude_zero_m_ = altitude_zero_m;
    altitude_zero_valid_ = altitude_zero_valid;
    liftoff_confirmed_ = liftoff_confirmed;
    last_ascent_sample_ms_ = now_ms;
    if (restored_state == FlightState::kApogee) {
      apogee_ms_ = now_ms == 0 ? 1U : now_ms;
    } else if (restored_state == FlightState::kDescent) {
      drogue_ms_ = now_ms == 0 ? 1U : now_ms;
    }
  }

  FlightEvents update(const FlightInputs &inputs) {
    FlightEvents events;
    previous_state_ = state_;

    switch (state_) {
      case FlightState::kIdle:
        resetFlightTracking();
        if (inputs.legacy_safety_high) {
          state_ = FlightState::kPreflight;
        }
        break;

      case FlightState::kPreflight:
        if (!inputs.legacy_safety_high) {
          state_ = FlightState::kIdle;
          break;
        }
        if (!altitude_zero_valid_ && inputs.altitude_valid) {
          altitude_zero_m_ = inputs.altitude_m;
          altitude_zero_valid_ = true;
        }
        if (held(
                (inputs.acceleration_valid &&
                 inputs.acceleration_magnitude_g >
                     thresholds_.liftoff_accel_g) ||
                    (inputs.vertical_speed_valid &&
                     inputs.vertical_speed_mps >
                         thresholds_.liftoff_vertical_speed_mps),
                liftoff_condition_ms_,
                inputs.now_ms,
                thresholds_.liftoff_hold_ms)) {
          liftoff_ms_ = inputs.now_ms == 0 ? 1U : inputs.now_ms;
          prior_flight_elapsed_ms_ = 0;
          apogee_ms_ = 0;
          drogue_ms_ = 0;
          liftoff_confirmed_ = false;
          liftoff_confirm_accum_ms_ = 0;
          last_ascent_sample_ms_ = inputs.now_ms;
          second_drogue_requested_ = false;
          main_requested_ = false;
          clearConditionTimersAfterLiftoff();
          state_ = FlightState::kAscent;
          events.liftoff_detected = true;
        }
        break;

      case FlightState::kAscent: {
        const uint32_t flight_elapsed = flightElapsedMs(inputs.now_ms);
        const bool above_confirm_alt =
            inputs.altitude_valid &&
            relativeAltitude(inputs.altitude_m) >
                thresholds_.liftoff_confirm_altitude_m;

        // Accumulate time spent above liftoff confirmation altitude (40 m AGL)
        // so a brief pad bump (e.g., 4 g / 0.25 s) cannot latch liftoff or
        // fire CO2 on the ground after 25 s.
        if (!liftoff_confirmed_) {
          if (above_confirm_alt) {
            const uint32_t dt = elapsed(inputs.now_ms, last_ascent_sample_ms_);
            if (dt <= 60000U) {
              liftoff_confirm_accum_ms_ += dt;
            }
            if (liftoff_confirm_accum_ms_ >=
                thresholds_.liftoff_confirm_hold_ms) {
              liftoff_confirmed_ = true;
              events.liftoff_confirmed_latched = true;
            }
          } else if (inputs.altitude_valid &&
                     flight_elapsed >= thresholds_.false_liftoff_revert_ms) {
            // Valid barometer confirms rocket remained below 40 m past the
            // confirmation window -> revert false pad-bump liftoff safely.
            const float preserved_zero = altitude_zero_m_;
            const bool preserved_zero_valid = altitude_zero_valid_;
            resetFlightTracking();
            altitude_zero_m_ = preserved_zero;
            altitude_zero_valid_ = preserved_zero_valid;
            state_ = inputs.legacy_safety_high ? FlightState::kPreflight
                                               : FlightState::kIdle;
            events.false_liftoff_reverted = true;
            break;
          }
        }
        last_ascent_sample_ms_ = inputs.now_ms;

        const bool vertical_apogee =
            liftoff_confirmed_ &&
            inputs.vertical_speed_valid &&
            inputs.vertical_speed_mps <
                thresholds_.apogee_vertical_speed_mps;
        // Timed apogee fallback:
        // - If vertical speed is unavailable (barometer/estimator failure),
        //   fire at apogee_fallback_ms (25 s from liftoff) so drogue deploys
        //   near apogee even without altitude data.
        // - If vertical speed IS valid and healthy, let normal vertical_apogee
        //   detect true apogee (avoiding premature trigger on flights whose
        //   apogee is 26-27.5 s), with an ultimate 5 s safety cap past
        //   apogee_fallback_ms in case velocity is stuck positive.
        const bool baro_failed_fallback =
            !inputs.vertical_speed_valid &&
            (liftoff_confirmed_ || !inputs.altitude_valid) &&
            liftoff_ms_ != 0 &&
            flight_elapsed >= thresholds_.apogee_fallback_ms;
        const bool stuck_ascent_fallback =
            liftoff_confirmed_ &&
            liftoff_ms_ != 0 &&
            flight_elapsed >= (thresholds_.apogee_fallback_ms + 5000U);
        const bool timed_fallback =
            baro_failed_fallback || stuck_ascent_fallback;
        if (timed_fallback ||
            held(vertical_apogee,
                 apogee_condition_ms_,
                 inputs.now_ms,
                 thresholds_.apogee_hold_ms)) {
          apogee_ms_ = inputs.now_ms == 0 ? 1U : inputs.now_ms;
          drogue_condition_ms_ = 0;
          state_ = FlightState::kApogee;
          events.apogee_detected = true;
        }
        break;
      }

      case FlightState::kApogee: {
        const bool after_apogee =
            apogee_ms_ != 0 &&
            elapsed(inputs.now_ms, apogee_ms_) >=
                thresholds_.after_apogee_ms;
        const bool vertical_speed_safe =
            !inputs.vertical_speed_valid ||
            inputs.vertical_speed_mps <=
                thresholds_.drogue_max_vertical_speed_mps;
        const bool altitude_condition =
            inputs.altitude_valid &&
            relativeAltitude(inputs.altitude_m) >
                thresholds_.drogue_min_relative_altitude_m &&
            vertical_speed_safe;
        const bool timed_fallback =
            liftoff_ms_ != 0 &&
            flightElapsedMs(inputs.now_ms) >=
                thresholds_.drogue_fallback_ms;
        if (after_apogee &&
            held(altitude_condition || timed_fallback,
                 drogue_condition_ms_,
                 inputs.now_ms,
                 thresholds_.drogue_hold_ms)) {
          drogue_ms_ = inputs.now_ms == 0 ? 1U : inputs.now_ms;
          second_drogue_requested_ = false;
          state_ = FlightState::kDescent;
          main_condition_ms_ = 0;
          landing_condition_ms_ = 0;
          events.drogue_criteria_satisfied = true;
        }
        break;
      }

      case FlightState::kDescent: {
        if (!second_drogue_requested_ &&
            drogue_ms_ != 0 &&
            elapsed(inputs.now_ms, drogue_ms_) >=
                thresholds_.second_drogue_delay_ms) {
          second_drogue_requested_ = true;
          events.second_drogue_criteria_satisfied = true;
        }

        // Main parachute is owned independently by Recovery Team's dual
        // thermal fuse-cutter boards (2026-12-24 decision). Flight computer
        // retains altitude-only observation for telemetry logging; timed
        // main_fallback_ms has been permanently removed (#14/#19).
        const bool altitude_main_observation =
            inputs.altitude_valid &&
            inputs.vertical_speed_valid &&
            relativeAltitude(inputs.altitude_m) <
                thresholds_.main_max_relative_altitude_m &&
            inputs.vertical_speed_mps <
                thresholds_.main_max_vertical_speed_mps;
        if (!main_requested_ &&
            held(altitude_main_observation,
                 main_condition_ms_,
                 inputs.now_ms,
                 thresholds_.main_hold_ms)) {
          main_requested_ = true;
          events.main_criteria_satisfied = true;
        }

        const bool landing_altitude =
            inputs.altitude_valid &&
            relativeAltitude(inputs.altitude_m) <
                thresholds_.landing_max_relative_altitude_m;
        const bool landing_speed =
            !inputs.vertical_speed_valid ||
            fabsf(inputs.vertical_speed_mps) <
                thresholds_.landing_max_vertical_speed_mps;
        if (held(inputs.water_detected ||
                     (landing_altitude && landing_speed),
                 landing_condition_ms_,
                 inputs.now_ms,
                 thresholds_.landing_hold_ms)) {
          state_ = FlightState::kLanded;
          events.landed_detected = true;
        }
        break;
      }

      case FlightState::kLanded:
      case FlightState::kAbort:
      case FlightState::kTest:
      default:
        break;
    }

    events.state_changed = state_ != previous_state_;
    return events;
  }

  void abort() {
    previous_state_ = state_;
    state_ = FlightState::kAbort;
  }

  FlightState state() const { return state_; }
  uint8_t stateCode() const {
    return static_cast<uint8_t>(state_);
  }
  uint32_t liftoffMs() const { return liftoff_ms_; }
  bool liftoffConfirmed() const { return liftoff_confirmed_; }
  bool secondDrogueRequested() const { return second_drogue_requested_; }
  bool mainRequested() const { return main_requested_; }
  bool altitudeZeroValid() const { return altitude_zero_valid_; }
  float altitudeZeroM() const { return altitude_zero_m_; }
  const FlightThresholds &thresholds() const { return thresholds_; }

  uint32_t flightElapsedMs(uint32_t now_ms) const {
    return liftoff_ms_ == 0
               ? 0U
               : prior_flight_elapsed_ms_ + elapsed(now_ms, liftoff_ms_);
  }

  float flightTimeSeconds(uint32_t now_ms) const {
    return static_cast<float>(flightElapsedMs(now_ms)) / 1000.0f;
  }

 private:
  static uint32_t elapsed(uint32_t now_ms, uint32_t start_ms) {
    return now_ms - start_ms;
  }

  static bool held(bool condition,
                   uint32_t &condition_start_ms,
                   uint32_t now_ms,
                   uint32_t hold_ms) {
    if (!condition) {
      condition_start_ms = 0;
      return false;
    }
    if (condition_start_ms == 0) {
      condition_start_ms = now_ms == 0 ? 1U : now_ms;
    }
    return elapsed(now_ms, condition_start_ms) >= hold_ms;
  }

  float relativeAltitude(float altitude_m) const {
    return altitude_zero_valid_
               ? altitude_m - altitude_zero_m_
               : altitude_m;
  }

  void resetFlightTracking() {
    liftoff_ms_ = 0;
    prior_flight_elapsed_ms_ = 0;
    apogee_ms_ = 0;
    drogue_ms_ = 0;
    altitude_zero_m_ = 0.0f;
    altitude_zero_valid_ = false;
    liftoff_confirmed_ = false;
    liftoff_confirm_accum_ms_ = 0;
    last_ascent_sample_ms_ = 0;
    second_drogue_requested_ = false;
    main_requested_ = false;
    liftoff_condition_ms_ = 0;
    apogee_condition_ms_ = 0;
    drogue_condition_ms_ = 0;
    main_condition_ms_ = 0;
    landing_condition_ms_ = 0;
  }

  void clearConditionTimersAfterLiftoff() {
    liftoff_condition_ms_ = 0;
    apogee_condition_ms_ = 0;
    drogue_condition_ms_ = 0;
    main_condition_ms_ = 0;
    landing_condition_ms_ = 0;
  }

  FlightThresholds thresholds_;
  FlightState state_;
  FlightState previous_state_;
  uint32_t liftoff_ms_;
  uint32_t prior_flight_elapsed_ms_;
  uint32_t apogee_ms_;
  uint32_t drogue_ms_;
  float altitude_zero_m_;
  bool altitude_zero_valid_;
  bool liftoff_confirmed_;
  uint32_t liftoff_confirm_accum_ms_;
  uint32_t last_ascent_sample_ms_;
  bool second_drogue_requested_;
  bool main_requested_;
  uint32_t liftoff_condition_ms_;
  uint32_t apogee_condition_ms_;
  uint32_t drogue_condition_ms_;
  uint32_t main_condition_ms_;
  uint32_t landing_condition_ms_;
};

}  // namespace flight
}  // namespace rocket
