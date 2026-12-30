#include "flight/flight_state_machine.h"

#include <math.h>

namespace rocket {
namespace core {

FlightStateMachine::FlightStateMachine(FcId role, const FlightThresholds &thresholds)
    : role_(role), thresholds_(thresholds) {
  reset();
}

void FlightStateMachine::reset() {
  state_ = FlightState::kSafe;
  previous_state_ = FlightState::kSafe;
  resetFlightTracking();
}

void FlightStateMachine::resetFlightTracking() {
  altitude_zero_valid_ = false;
  altitude_zero_m_ = 0.0f;
  liftoff_confirmed_ = false;
  drogue_commanded_ = false;
  drogue_criteria_latched_ = false;
  main_obs_latched_ = false;
  prior_flight_elapsed_ms_ = 0;
  liftoff_ms_ = 0;
  apogee_ms_ = 0;
  drogue_criteria_ms_ = 0;
  last_ascent_sample_ms_ = 0;
  liftoff_confirm_accum_ms_ = 0;
  clearConditionTimers();
}

void FlightStateMachine::clearConditionTimers() {
  liftoff_hold_start_ = 0;
  apogee_hold_start_ = 0;
  drogue_hold_start_ = 0;
  main_hold_start_ = 0;
  landing_hold_start_ = 0;
}

bool FlightStateMachine::held(bool cond, uint32_t &timer_start_ms, uint32_t now_ms, uint32_t hold_ms) {
  if (!cond) {
    timer_start_ms = 0;
    return false;
  }
  if (timer_start_ms == 0) {
    timer_start_ms = (now_ms == 0) ? 1u : now_ms;
    return hold_ms == 0;
  }
  const uint32_t start = timer_start_ms;
  return elapsedMs(now_ms == 0 ? 1u : now_ms, start) >= hold_ms;
}

uint32_t FlightStateMachine::flightElapsedMs(uint32_t now_ms) const {
  if (liftoff_ms_ == 0) {
    return prior_flight_elapsed_ms_;
  }
  return prior_flight_elapsed_ms_ + elapsedMs(now_ms == 0 ? 1u : now_ms, liftoff_ms_);
}

bool FlightStateMachine::isInFlight() const {
  return state_ == FlightState::kAscent ||
         state_ == FlightState::kApogee ||
         state_ == FlightState::kDescent;
}

bool FlightStateMachine::isPostLaunchLocked() const {
  return isInFlight() || state_ == FlightState::kLanded;
}

void FlightStateMachine::restoreInFlightState(FlightState restored_state,
                                              uint32_t prior_flight_elapsed_ms,
                                              float altitude_zero_m,
                                              bool altitude_zero_valid,
                                              bool liftoff_confirmed,
                                              bool drogue_commanded,
                                              uint32_t now_ms) {
  resetFlightTracking();
  state_ = restored_state;
  previous_state_ = restored_state;
  prior_flight_elapsed_ms_ = prior_flight_elapsed_ms;
  const uint32_t ts = (now_ms == 0) ? 1u : now_ms;
  liftoff_ms_ = ts;
  altitude_zero_m_ = altitude_zero_m;
  altitude_zero_valid_ = altitude_zero_valid;
  liftoff_confirmed_ = liftoff_confirmed;
  drogue_commanded_ = drogue_commanded;
  last_ascent_sample_ms_ = ts;
  if (restored_state == FlightState::kApogee) {
    apogee_ms_ = ts;
  }
}

FlightEvents FlightStateMachine::update(const FlightInputs &inputs) {
  FlightEvents ev;
  previous_state_ = state_;
  const uint32_t ts = (inputs.now_ms == 0) ? 1u : inputs.now_ms;

  switch (state_) {
    case FlightState::kTest:
      if (!inputs.ground_test_active) {
        state_ = FlightState::kSafe;
      } else if (inputs.fatal_fault) {
        state_ = FlightState::kAbort;
      }
      break;

    case FlightState::kSafe:
      resetFlightTracking();
      if (inputs.fatal_fault) {
        state_ = FlightState::kAbort;
      } else if (inputs.ground_test_active) {
        state_ = FlightState::kTest;
      } else if (inputs.physical_safe_high) {
        state_ = FlightState::kReady;
      }
      break;

    case FlightState::kReady:
      if (inputs.fatal_fault) {
        state_ = FlightState::kAbort;
      } else if (!inputs.physical_safe_high) {
        state_ = FlightState::kSafe;
      } else if (inputs.altitude_valid && isfinite(inputs.altitude_m)) {
        // Track pad zero continuously while in READY.
        altitude_zero_m_ = inputs.altitude_m;
        altitude_zero_valid_ = true;
      }
      if (state_ == FlightState::kReady && inputs.arm_authorized && inputs.physical_safe_high) {
        clearConditionTimers();
        state_ = FlightState::kArmed;
      }
      break;

    case FlightState::kArmed:
      if (inputs.fatal_fault) {
        state_ = FlightState::kAbort;
        break;
      }
      if (!inputs.physical_safe_high || inputs.disarm_requested) {
        clearConditionTimers();
        state_ = inputs.physical_safe_high ? FlightState::kReady : FlightState::kSafe;
        break;
      }
      if (liftoff_hold_start_ == 0 && inputs.altitude_valid && isfinite(inputs.altitude_m)) {
        // Track pad pressure drift continuously while waiting on pad in ARMED.
        altitude_zero_m_ = inputs.altitude_m;
        altitude_zero_valid_ = true;
      }
      if (held((inputs.acceleration_valid &&
                inputs.acceleration_magnitude_g > thresholds_.liftoff_accel_g) ||
                   (inputs.vertical_speed_valid &&
                    inputs.vertical_speed_mps > thresholds_.liftoff_vertical_speed_mps),
               liftoff_hold_start_,
               ts,
               thresholds_.liftoff_hold_ms)) {
        prior_flight_elapsed_ms_ = 0;
        liftoff_ms_ = ts;
        apogee_ms_ = 0;
        drogue_criteria_ms_ = 0;
        liftoff_confirmed_ = false;
        drogue_commanded_ = false;
        drogue_criteria_latched_ = false;
        main_obs_latched_ = false;
        liftoff_confirm_accum_ms_ = 0;
        last_ascent_sample_ms_ = ts;
        clearConditionTimers();
        state_ = FlightState::kAscent;
        ev.liftoff_detected = true;
      }
      break;

    case FlightState::kAscent: {
      const uint32_t dt = elapsedMs(ts, last_ascent_sample_ms_);
      last_ascent_sample_ms_ = ts;
      const uint32_t flight_elapsed = flightElapsedMs(ts);
      const float rel_alt =
          (inputs.altitude_valid && altitude_zero_valid_)
              ? (inputs.altitude_m - altitude_zero_m_)
              : 0.0f;

      if (!liftoff_confirmed_ && inputs.altitude_valid && altitude_zero_valid_ &&
          rel_alt >= thresholds_.liftoff_confirm_altitude_m) {
        liftoff_confirm_accum_ms_ += dt;
        if (liftoff_confirm_accum_ms_ >= thresholds_.liftoff_confirm_hold_ms) {
          liftoff_confirmed_ = true;
          ev.liftoff_confirmed_latched = true;
        }
      }

      // Pad-bump guard: revert to READY if liftoff never climbs past 40 m.
      if (!liftoff_confirmed_ && inputs.altitude_valid && altitude_zero_valid_ &&
          flight_elapsed >= thresholds_.false_liftoff_revert_ms) {
        resetFlightTracking();
        state_ = FlightState::kReady;
        ev.false_liftoff_reverted = true;
        break;
      }

      const bool baro_apogee =
          liftoff_confirmed_ &&
          inputs.vertical_speed_valid &&
          inputs.vertical_speed_mps < thresholds_.apogee_vertical_speed_mps &&
          held(true, apogee_hold_start_, ts, thresholds_.apogee_hold_ms);
      if (!inputs.vertical_speed_valid ||
          inputs.vertical_speed_mps >= thresholds_.apogee_vertical_speed_mps) {
        apogee_hold_start_ = 0;
      }
      const bool baro_fallback =
          (!inputs.altitude_valid || !inputs.vertical_speed_valid) &&
          flight_elapsed >= thresholds_.apogee_fallback_ms;
      const bool stuck_ascent_fallback =
          liftoff_confirmed_ &&
          flight_elapsed >= thresholds_.stuck_ascent_fallback_ms;

      if (baro_apogee || baro_fallback || stuck_ascent_fallback) {
        apogee_ms_ = ts;
        clearConditionTimers();
        state_ = FlightState::kApogee;
        ev.apogee_detected = true;
      }
      break;
    }

    case FlightState::kApogee: {
      const uint32_t flight_elapsed = flightElapsedMs(ts);
      const float rel_alt =
          (inputs.altitude_valid && altitude_zero_valid_)
              ? (inputs.altitude_m - altitude_zero_m_)
              : 0.0f;

      if (!drogue_criteria_latched_ &&
          elapsedMs(ts, apogee_ms_) >= thresholds_.after_apogee_ms) {
        const bool alt_ok =
            inputs.altitude_valid && altitude_zero_valid_ &&
            rel_alt >= thresholds_.drogue_min_relative_altitude_m &&
            (!inputs.vertical_speed_valid ||
             inputs.vertical_speed_mps < thresholds_.drogue_max_vertical_speed_mps);
        const bool drogue_held =
            held(alt_ok, drogue_hold_start_, ts, thresholds_.drogue_hold_ms);
        const bool fallback_ok =
            (!inputs.altitude_valid && flight_elapsed >= thresholds_.drogue_fallback_ms) ||
            (liftoff_confirmed_ && flight_elapsed >= thresholds_.stuck_ascent_fallback_ms);
        if (drogue_held || fallback_ok) {
          drogue_criteria_latched_ = true;
          drogue_criteria_ms_ = ts;
        }
      }

      if (drogue_criteria_latched_ && !drogue_commanded_) {
        // ADR-0017 / avionics#20 (2026-12-30): NO unconditional Backup double-fire.
        // Backup remains armed in kApogee and fires ONLY if authority transfers to kBackupTakeover.
        const bool backup_standby =
            (role_ == FcId::kBackup &&
             inputs.authority_state != AuthorityState::kBackupTakeover);
        if (!backup_standby &&
            elapsedMs(ts, drogue_criteria_ms_) >= thresholds_.second_drogue_delay_ms) {
          drogue_commanded_ = true;
          ev.drogue_request = true;
          clearConditionTimers();
          state_ = FlightState::kDescent;
        }
      } else if (drogue_commanded_) {
        state_ = FlightState::kDescent;
      }
      break;
    }

    case FlightState::kDescent: {
      const float rel_alt =
          (inputs.altitude_valid && altitude_zero_valid_)
              ? (inputs.altitude_m - altitude_zero_m_)
              : 0.0f;

      // Telemetry observation only: independent fuse-cutter boards own Main chute.
      if (!main_obs_latched_) {
        const bool main_cond =
            (inputs.altitude_valid && altitude_zero_valid_ &&
             rel_alt <= thresholds_.main_max_relative_altitude_m &&
             (!inputs.vertical_speed_valid ||
              inputs.vertical_speed_mps < thresholds_.main_max_vertical_speed_mps));
        const bool main_held =
            held(main_cond, main_hold_start_, ts, thresholds_.main_hold_ms);
        const bool main_fallback =
            !inputs.altitude_valid &&
            flightElapsedMs(ts) >= thresholds_.main_baro_invalid_fallback_ms;
        if (main_held || main_fallback) {
          main_obs_latched_ = true;
          ev.main_observation_satisfied = true;
        }
      }

      const bool land_cond =
          inputs.water_detected ||
          (inputs.altitude_valid && altitude_zero_valid_ &&
           rel_alt <= thresholds_.landing_max_relative_altitude_m &&
           inputs.vertical_speed_valid &&
           fabsf(inputs.vertical_speed_mps) <= thresholds_.landing_max_vertical_speed_mps);
      if (held(land_cond, landing_hold_start_, ts, thresholds_.landing_hold_ms)) {
        state_ = FlightState::kLanded;
        ev.landed_detected = true;
      }
      break;
    }

    case FlightState::kLanded:
    case FlightState::kAbort:
      break;
  }

  ev.state_changed = (state_ != previous_state_);
  return ev;
}

}  // namespace core
}  // namespace rocket
