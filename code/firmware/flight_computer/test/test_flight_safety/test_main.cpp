#include <assert.h>
#include <unity.h>

#include "flight/actuator_controller.h"
#include "flight/flight_state_machine.h"
#include "flight/hardware_interlock.h"

using rocket::flight::ActuatorController;
using rocket::flight::DeploymentCriteria;
using rocket::flight::FlightEvents;
using rocket::flight::FlightInputs;
using rocket::flight::FlightState;
using rocket::flight::FlightStateMachine;
using rocket::flight::HardwareInterlock;
using rocket::flight::InterlockInputs;

namespace {

// Helper: advance machine in fixed 20 ms ticks from start_ms to end_ms (inclusive).
FlightEvents stepTicks(FlightStateMachine &machine,
                       FlightInputs &inputs,
                       uint32_t start_ms,
                       uint32_t end_ms,
                       uint32_t step_ms = 20) {
  FlightEvents last;
  for (uint32_t t = start_ms; t <= end_ms; t += step_ms) {
    inputs.now_ms = t;
    last = machine.update(inputs);
  }
  return last;
}

void testOpenLegacySafetyNeverPermitsActuation() {
  HardwareInterlock interlock;
  InterlockInputs inputs;
  inputs.software_armed = true;
  inputs.launch_committed = true;

  TEST_ASSERT_FALSE(interlock.permitsActuation(inputs));
  TEST_ASSERT_NOT_EQUAL(0, interlock.evaluate(inputs) &
                               rocket::flight::kInhibitObserveOnlyBuild);
  TEST_ASSERT_NOT_EQUAL(0, interlock.evaluate(inputs) &
                               rocket::flight::kInhibitDedicatedArmCircuit);
}

void testActuatorAlwaysRemainsObserveOnly() {
  ActuatorController controller;
  DeploymentCriteria criteria;
  criteria.drogue = true;
  InterlockInputs inputs;
  inputs.software_armed = true;
  inputs.dedicated_arm_circuit_asserted = true;
  inputs.continuity_confirmed = true;
  inputs.energy_bus_ready = true;
  inputs.launch_committed = true;

  const rocket::flight::ActuatorStatus status =
      controller.update(criteria, inputs);
  TEST_ASSERT_TRUE(status.observe_only);
  TEST_ASSERT_TRUE(status.drogue_criteria_seen);
  TEST_ASSERT_FALSE(status.main_criteria_seen);
  TEST_ASSERT_FALSE(status.physical_output_applied);
  TEST_ASSERT_NOT_EQUAL(0, status.inhibit_mask &
                               rocket::flight::kInhibitObserveOnlyBuild);
}

void testEveryRuntimeInterlockTrueStillCannotClearObserveOnly() {
  InterlockInputs inputs;
  inputs.software_armed = true;
  inputs.dedicated_arm_circuit_asserted = true;
  inputs.continuity_confirmed = true;
  inputs.energy_bus_ready = true;
  inputs.launch_committed = true;
  HardwareInterlock interlock;
  TEST_ASSERT_FALSE(interlock.permitsActuation(inputs));
  TEST_ASSERT_EQUAL_UINT32(rocket::flight::kInhibitObserveOnlyBuild,
                           interlock.evaluate(inputs));
}

void testNominal20msFlightMeetsDrogueAndSecondCo2Timing() {
  FlightStateMachine machine;
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = true;
  inputs.altitude_m = 100.0f;  // Ground reference = 100 m MSL.
  inputs.now_ms = 500;
  machine.update(inputs);
  TEST_ASSERT_EQUAL(FlightState::kPreflight, machine.state());

  // Liftoff (> 3 g for 100 ms).
  inputs.acceleration_valid = true;
  inputs.acceleration_magnitude_g = 5.0f;
  stepTicks(machine, inputs, 1000, 1100);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());
  TEST_ASSERT_FALSE(machine.liftoffConfirmed());

  // Climb past 40 m AGL (140 m MSL) for 5 s -> latches liftoffConfirmed().
  inputs.acceleration_magnitude_g = 1.0f;
  inputs.altitude_m = 500.0f;
  inputs.vertical_speed_valid = true;
  inputs.vertical_speed_mps = 120.0f;
  stepTicks(machine, inputs, 1120, 6200);
  TEST_ASSERT_TRUE(machine.liftoffConfirmed());
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());

  // Reach apogee at 2,700 m AGL (2,800 m MSL, below old 3,000 m but > 2,500 m).
  const uint32_t apogee_start_ms = 23000;
  inputs.altitude_m = 2800.0f;
  inputs.vertical_speed_mps = -1.5f;
  uint32_t drogue_ms = 0;
  uint32_t second_drogue_ms = 0;
  for (uint32_t t = apogee_start_ms; t <= apogee_start_ms + 3500; t += 20) {
    inputs.now_ms = t;
    FlightEvents ev = machine.update(inputs);
    if (ev.drogue_criteria_satisfied) {
      drogue_ms = t;
    }
    if (ev.second_drogue_criteria_satisfied) {
      second_drogue_ms = t;
    }
  }

  TEST_ASSERT_EQUAL(FlightState::kDescent, machine.state());
  TEST_ASSERT_TRUE(drogue_ms > 0);
  // 500 ms apogee_hold + 500 ms after_apogee + 500 ms drogue_hold = ~1.5 s (<< 3.0 s limit).
  TEST_ASSERT_UINT32_WITHIN(100, 1520, drogue_ms - apogee_start_ms);
  TEST_ASSERT_TRUE((drogue_ms - apogee_start_ms) <= 2000);
  // Second CO2 triggers unconditionally 800 ms after first drogue (~2.3 s << 3.8 s limit).
  TEST_ASSERT_TRUE(second_drogue_ms > drogue_ms);
  TEST_ASSERT_UINT32_WITHIN(40, 800, second_drogue_ms - drogue_ms);
  TEST_ASSERT_TRUE(machine.secondDrogueRequested());
}

void testLiftoffHoldRequires100ms() {
  FlightStateMachine machine;
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = true;
  machine.update(inputs);

  inputs.acceleration_valid = true;
  inputs.acceleration_magnitude_g = 3.5f;
  inputs.now_ms = 1000;
  TEST_ASSERT_FALSE(machine.update(inputs).liftoff_detected);
  inputs.now_ms = 1050;
  TEST_ASSERT_FALSE(machine.update(inputs).liftoff_detected);
  TEST_ASSERT_EQUAL(FlightState::kPreflight, machine.state());
  inputs.now_ms = 1100;
  TEST_ASSERT_TRUE(machine.update(inputs).liftoff_detected);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());
}

void testPadBump4gFor250msNeverFiresCo2OnGround() {
  FlightStateMachine machine;
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = true;
  inputs.altitude_m = 50.0f;
  inputs.vertical_speed_valid = true;
  inputs.vertical_speed_mps = 0.0f;
  inputs.now_ms = 1000;
  machine.update(inputs);
  TEST_ASSERT_EQUAL(FlightState::kPreflight, machine.state());

  // Simulate 4 g bump lasting 250 ms while sitting on the pad.
  inputs.acceleration_valid = true;
  inputs.acceleration_magnitude_g = 4.0f;
  stepTicks(machine, inputs, 2000, 2240);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());
  TEST_ASSERT_FALSE(machine.liftoffConfirmed());

  // After bump, rocket sits still on pad (with slight noisy negative vertical speed).
  inputs.acceleration_magnitude_g = 1.0f;
  inputs.altitude_m = 51.0f;  // Only 1 m AGL (<= 40 m).
  inputs.vertical_speed_mps = -0.8f;

  bool reverted = false;
  bool ever_fired_drogue = false;
  bool ever_entered_apogee = false;
  for (uint32_t t = 2260; t <= 40000; t += 20) {
    inputs.now_ms = t;
    FlightEvents ev = machine.update(inputs);
    if (ev.false_liftoff_reverted) {
      reverted = true;
    }
    if (ev.apogee_detected || machine.state() == FlightState::kApogee) {
      ever_entered_apogee = true;
    }
    if (ev.drogue_criteria_satisfied || machine.state() == FlightState::kDescent) {
      ever_fired_drogue = true;
    }
  }

  TEST_ASSERT_TRUE(reverted);
  TEST_ASSERT_FALSE(ever_entered_apogee);
  TEST_ASSERT_FALSE(ever_fired_drogue);
  TEST_ASSERT_EQUAL(FlightState::kPreflight, machine.state());
}

void testMainTimedFallbackRemovedNoTriggerWhenBaroInvalid() {
  FlightStateMachine machine;
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = true;
  inputs.altitude_m = 0.0f;
  inputs.now_ms = 500;
  machine.update(inputs);

  inputs.acceleration_valid = true;
  inputs.acceleration_magnitude_g = 4.0f;
  stepTicks(machine, inputs, 1000, 1100);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());

  // Confirm liftoff above 40 m.
  inputs.acceleration_magnitude_g = 1.0f;
  inputs.altitude_m = 500.0f;
  inputs.vertical_speed_valid = true;
  inputs.vertical_speed_mps = 100.0f;
  stepTicks(machine, inputs, 1120, 6200);
  TEST_ASSERT_TRUE(machine.liftoffConfirmed());

  // Apogee + drogue at 2,700 m.
  inputs.altitude_m = 2700.0f;
  inputs.vertical_speed_mps = -2.0f;
  stepTicks(machine, inputs, 24000, 26000);
  TEST_ASSERT_EQUAL(FlightState::kDescent, machine.state());

  // Barometer fails during descent; even past 125 s / 180 s, flight computer
  // must NOT trigger timed main_fallback_ms (removed per #14/#19).
  inputs.altitude_valid = false;
  inputs.vertical_speed_valid = false;
  for (uint32_t t = 125000; t <= 185000; t += 1000) {
    inputs.now_ms = t;
    FlightEvents ev = machine.update(inputs);
    TEST_ASSERT_FALSE(ev.main_criteria_satisfied);
  }
  TEST_ASSERT_FALSE(machine.mainRequested());

  // Valid altitude < 300 m still records telemetry observation.
  inputs.altitude_valid = true;
  inputs.vertical_speed_valid = true;
  inputs.altitude_m = 250.0f;
  inputs.vertical_speed_mps = -15.0f;
  stepTicks(machine, inputs, 186000, 186600);
  TEST_ASSERT_TRUE(machine.mainRequested());
}

void testBaroFailureTriggers25sApogeeAndDrogueFallback() {
  FlightStateMachine machine;
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = true;
  inputs.altitude_m = 0.0f;
  inputs.now_ms = 500;
  machine.update(inputs);

  inputs.acceleration_valid = true;
  inputs.acceleration_magnitude_g = 4.0f;
  stepTicks(machine, inputs, 1000, 1100);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());

  // Barometer fails right after liftoff.
  inputs.acceleration_magnitude_g = 1.0f;
  inputs.altitude_valid = false;
  inputs.vertical_speed_valid = false;

  // At 24.9 s elapsed (26000 ms), must still be in kAscent.
  inputs.now_ms = 26000;
  machine.update(inputs);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());

  // At 25.0 s elapsed (26100 ms), apogee fallback triggers.
  inputs.now_ms = 26100;
  FlightEvents ev = machine.update(inputs);
  TEST_ASSERT_TRUE(ev.apogee_detected);
  TEST_ASSERT_EQUAL(FlightState::kApogee, machine.state());

  // Drogue fallback triggers ~1.0 s later (500 ms after_apogee + 500 ms drogue_hold).
  stepTicks(machine, inputs, 26120, 27200);
  TEST_ASSERT_EQUAL(FlightState::kDescent, machine.state());
}

void testInFlightRebootRecoveryPreservesLiftoffAndFallbackTiming() {
  FlightStateMachine machine;
  // Simulate MCU reboot 18 s into flight with millis() reset to 50 ms.
  machine.restoreInFlightState(FlightState::kAscent,
                               18000,   // 18 s elapsed before reboot
                               100.0f,  // ground reference altitude
                               true,
                               true,    // liftoff already confirmed
                               50);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());
  TEST_ASSERT_TRUE(machine.liftoffConfirmed());
  TEST_ASSERT_EQUAL_FLOAT(100.0f, machine.altitudeZeroM());

  // If barometer also failed after reboot, 25 s fallback should fire only 7 s
  // after reboot (at now_ms = 7050), NOT 25 s after reboot!
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = false;
  inputs.vertical_speed_valid = false;

  inputs.now_ms = 6950;
  machine.update(inputs);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());

  inputs.now_ms = 7050;
  FlightEvents ev = machine.update(inputs);
  TEST_ASSERT_TRUE(ev.apogee_detected);
  TEST_ASSERT_EQUAL(FlightState::kApogee, machine.state());
}

void testSlowLoopJitterStillDeploysWithinBudget() {
  FlightStateMachine machine;
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = true;
  inputs.altitude_m = 0.0f;
  inputs.now_ms = 0;
  machine.update(inputs);

  inputs.acceleration_valid = true;
  inputs.acceleration_magnitude_g = 5.0f;
  stepTicks(machine, inputs, 1000, 1200, 100);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());

  // Even under degraded 100 ms loop jitter, climbs above 40 m and latches.
  inputs.acceleration_magnitude_g = 1.0f;
  inputs.altitude_m = 1000.0f;
  inputs.vertical_speed_valid = true;
  inputs.vertical_speed_mps = 100.0f;
  stepTicks(machine, inputs, 1300, 7000, 100);
  TEST_ASSERT_TRUE(machine.liftoffConfirmed());

  const uint32_t apogee_start_ms = 23000;
  inputs.altitude_m = 2600.0f;  // > 2,500 m
  inputs.vertical_speed_mps = -2.0f;
  uint32_t drogue_ms = 0;
  for (uint32_t t = apogee_start_ms; t <= apogee_start_ms + 3000; t += 100) {
    inputs.now_ms = t;
    if (machine.update(inputs).drogue_criteria_satisfied) {
      drogue_ms = t;
      break;
    }
  }
  TEST_ASSERT_TRUE(drogue_ms > 0);
  TEST_ASSERT_TRUE((drogue_ms - apogee_start_ms) <= 2000);
}

void testLandingAndTerminalState() {
  FlightStateMachine machine;
  FlightInputs inputs;
  inputs.legacy_safety_high = true;
  inputs.altitude_valid = true;
  inputs.altitude_m = 0.0f;
  inputs.now_ms = 0;
  machine.update(inputs);

  inputs.acceleration_valid = true;
  inputs.acceleration_magnitude_g = 4.0f;
  stepTicks(machine, inputs, 100, 200);
  TEST_ASSERT_EQUAL(FlightState::kAscent, machine.state());

  inputs.acceleration_magnitude_g = 1.0f;
  inputs.altitude_m = 500.0f;
  inputs.vertical_speed_valid = true;
  inputs.vertical_speed_mps = 80.0f;
  stepTicks(machine, inputs, 220, 5300);
  TEST_ASSERT_TRUE(machine.liftoffConfirmed());

  inputs.altitude_m = 2600.0f;
  inputs.vertical_speed_mps = -1.0f;
  stepTicks(machine, inputs, 6000, 8000);
  TEST_ASSERT_EQUAL(FlightState::kDescent, machine.state());

  inputs.water_detected = true;
  stepTicks(machine, inputs, 9000, 9600);
  TEST_ASSERT_EQUAL(FlightState::kLanded, machine.state());

  inputs.legacy_safety_high = false;
  inputs.now_ms = 9700;
  machine.update(inputs);
  TEST_ASSERT_EQUAL(FlightState::kLanded, machine.state());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testOpenLegacySafetyNeverPermitsActuation);
  RUN_TEST(testActuatorAlwaysRemainsObserveOnly);
  RUN_TEST(testEveryRuntimeInterlockTrueStillCannotClearObserveOnly);
  RUN_TEST(testNominal20msFlightMeetsDrogueAndSecondCo2Timing);
  RUN_TEST(testLiftoffHoldRequires100ms);
  RUN_TEST(testPadBump4gFor250msNeverFiresCo2OnGround);
  RUN_TEST(testMainTimedFallbackRemovedNoTriggerWhenBaroInvalid);
  RUN_TEST(testBaroFailureTriggers25sApogeeAndDrogueFallback);
  RUN_TEST(testInFlightRebootRecoveryPreservesLiftoffAndFallbackTiming);
  RUN_TEST(testSlowLoopJitterStillDeploysWithinBudget);
  RUN_TEST(testLandingAndTerminalState);
  return UNITY_END();
}
