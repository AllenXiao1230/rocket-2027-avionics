#include <Arduino.h>
#include <CommandV3.h>
#include <TelemetryV3.h>
#include <Wire.h>
#include <atomic>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <math.h>
#include <string.h>

#include "attestation/attestation_manager.h"
#include "board/main_rev2_pins.h"
#include "comms/espnow_maint.h"
#include "comms/peer_uart.h"
#include "comms/usb_service.h"
#include "drivers/aux_peripherals.h"
#include "drivers/bmp580_driver.h"
#include "drivers/bq25887_opt.h"
#include "drivers/ds3231_driver.h"
#include "drivers/icm42688_driver.h"
#include "drivers/lis3mdl_driver.h"
#include "drivers/lora_sx1262.h"
#include "drivers/max_m10s_ubx.h"
#include "drivers/mcp23017_driver.h"
#include "drivers/servo_recovery.h"
#include "flight/flight_state_machine.h"
#include "flight/peer_evaluator.h"
#include "navigation/altitude_estimator.h"
#include "navigation/attitude_estimator.h"
#include "recovery/recovery_manager.h"
#include "security/challenge_response.h"
#include "security/dual_cmd_coordinator.h"
#include "security/psk_store.h"
#include "storage/flight_checkpoint.h"
#include "storage/sd_bin_logger.h"
#include "telemetry/telemetry_v3_builder.h"

namespace {

using namespace rocket;

constexpr uint32_t kWdtTimeoutSec = 5;
constexpr uint32_t kImuPeriodMs = 5;          // 200 Hz
constexpr uint32_t kControlPeriodMs = 20;     // 50 Hz
constexpr uint32_t kAuxPeriodMs = 20;         // 50 Hz MCP23017 poll; slow aux every 5th tick (100 ms)
constexpr uint32_t kPeerTxPeriodMs = 50;      // 20 Hz
constexpr uint32_t kUsbMirrorPeriodMs = 100;  // 10 Hz
constexpr uint32_t kCheckpointPeriodMs = 1000;
constexpr uint32_t kDualAcceptTimeoutMs = 500;
constexpr uint32_t kLoraRetryIntervalMs = 2000;
constexpr size_t kSdQueueDepth = 64;

struct TelemetryFrameBlob {
  uint8_t bytes[protocol::kTelemetryV3FrameLength];
};

struct CommandQueueItem {
  protocol::CmdV3Transport transport = protocol::CmdV3Transport::kUnknown;
  comms::UsbCmdEventType type = comms::UsbCmdEventType::kNone;
  protocol::ChallengeReqV3 challenge_req;
  protocol::SignedCmdV3 signed_cmd;
  uint8_t raw[40] = {0};
  size_t raw_len = 0;
};

struct ReplyPacket {
  protocol::CmdV3Transport transport = protocol::CmdV3Transport::kUnknown;
  uint8_t bytes[40] = {0};
  size_t len = 0;
};

// Shared synchronization primitives.
SemaphoreHandle_t g_i2c_a_mutex = nullptr;
SemaphoreHandle_t g_i2c_ext_mutex = nullptr;
SemaphoreHandle_t g_state_mutex = nullptr;
portMUX_TYPE g_data_mux = portMUX_INITIALIZER_UNLOCKED;

QueueHandle_t g_sd_queue = nullptr;
QueueHandle_t g_cmd_queue = nullptr;
QueueHandle_t g_lora_reply_queue = nullptr;
QueueHandle_t g_usb_reply_queue = nullptr;
QueueHandle_t g_cam_pulse_queue = nullptr;

// Hardware drivers.
drivers::Bmp580Driver g_bmp(Wire, board::kAddrBmp580);
drivers::Icm42688Driver g_imu(Wire, board::kAddrIcm42688, board::kAddrIcm42688Conflict);
drivers::Lis3mdlDriver g_mag(Wire, board::kAddrLis3mdl);
drivers::Ds3231Driver g_rtc(Wire, board::kAddrDs3231);
drivers::Mcp23017Driver g_mcp(Wire1, board::kAddrMcp23017);
drivers::Bq25887OptionalDriver g_bq(Wire1, board::kAddrBq25887);
drivers::MaxM10sUbxDriver g_gnss(Serial1);
drivers::LoraSx1262Driver g_lora;
drivers::ServoRecoveryDriver g_servo(board::kPinReleaseMain,
                                     board::kPinPwmMain,
                                     board::kLedcChServo);
drivers::AuxPeripherals g_aux;

comms::PeerUartLink g_peer_uart(Serial2);
comms::UsbService g_usb;
comms::EspNowMaint g_espnow;
storage::SdBinLogger g_sd_logger("v3_main");
storage::FlightCheckpointStore g_checkpoint("rk27_main");

// Pure FlightCore modules (protected by g_state_mutex where shared across tasks).
core::BaroAltitudeEstimator g_alt_est;
core::AttitudeEstimator g_att_est([] {
  core::AttitudeConfig cfg;
  cfg.enable_magnetometer = true;  // Main 9-axis (mag gated by calibration_valid)
  return cfg;
}());
core::FlightStateMachine g_fsm(core::FcId::kMain);
core::PeerEvaluator g_peer_eval;
core::RecoveryManager g_recovery;
core::AttestationManager g_attest(board::missionIdentity());
core::ChallengeManager g_challenge(nullptr, 0);
core::MainDualCmdCoordinator g_dual_coord(kDualAcceptTimeoutMs);
core::TelemetryV3Builder g_v3_builder;
core::LoRaScheduler g_lora_sched;

// Tear-free shared sensor/state snapshots.
uint8_t g_boot_session_id = 1;
core::ImuSample g_latest_imu;
core::MagSample g_latest_mag;
core::AttitudeEstimate g_latest_att;
core::GnssSample g_latest_gnss;
uint32_t g_latest_utc_s = 0;
bool g_latest_utc_valid = false;

bool g_bq_present = false;
uint8_t g_bq_aux_byte = 0;
uint16_t g_battery_mv = 0;
bool g_battery_valid = false;
uint32_t g_battery_sample_ms = 0;
bool g_water_detected = false;
bool g_mag_switch_active = false;

core::FlightState g_cached_state = core::FlightState::kSafe;
bool g_cached_espnow_active = false;
bool g_cached_fault_active = false;
uint16_t g_cached_inhibit_bits = 0;
uint16_t g_cached_fault_flags = 0;
uint8_t g_cached_gnss_qual_flags = 0;
uint8_t g_last_event_code = 0;
uint8_t g_last_event_seq = 0;

bool g_software_armed = false;
bool g_ground_test_active = false;
bool g_servo_stall_latched = false;
bool g_brownout_fault = false;
std::atomic<bool> g_ground_test_actuate_req{false};
std::atomic<bool> g_nvs_flush_req{false};
std::atomic<bool> g_gnss_config_req{false};
std::atomic<bool> g_pending_rtc_write{false};
std::atomic<uint32_t> g_pending_rtc_unix{0};
std::atomic<bool> g_sd_flush_req{false};
std::atomic<bool> g_cached_liftoff_confirmed{false};
bool g_gnss_utc_seen = false;
uint32_t g_gnss_last_utc_ms = 0;
uint32_t g_peer_tx_seq = 0;
uint32_t g_cmd_seq_counter = 1;
uint32_t g_pending_chal_counter = 0;
uint32_t g_sd_drop_count = 0;

TelemetryFrameBlob g_latest_frame;
bool g_have_latest_frame = false;
core::PeerStatusData g_latest_local_peer_status;

bool readPhysicalSafeHigh() {
  // main_Rev2: active-LOW = SAFE (key inserted), HIGH = armable.
  return digitalRead(board::kPinMainSafe) == HIGH;
}

void pushReply(protocol::CmdV3Transport transport, const uint8_t *bytes, size_t len) {
  ReplyPacket pkt;
  pkt.transport = transport;
  if (len > sizeof(pkt.bytes)) {
    return;
  }
  memcpy(pkt.bytes, bytes, len);
  pkt.len = len;
  if (transport == protocol::CmdV3Transport::kLoraPad && g_lora_reply_queue != nullptr) {
    (void)xQueueSend(g_lora_reply_queue, &pkt, 0);
  } else if (transport == protocol::CmdV3Transport::kUsbUart && g_usb_reply_queue != nullptr) {
    (void)xQueueSend(g_usb_reply_queue, &pkt, 0);
  } else if (transport == protocol::CmdV3Transport::kEspnowMaint) {
    (void)g_espnow.sendRawToLastPeer(bytes, len);
  }
}

void recordEvent(uint8_t code) {
  g_last_event_code = code;
  g_last_event_seq++;
}

void enqueueCamPulse(uint16_t duration_ms) {
  if (g_cam_pulse_queue != nullptr) {
    (void)xQueueSend(g_cam_pulse_queue, &duration_ms, 0);
  }
}

void imuAhrsTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  TickType_t last_wake = xTaskGetTickCount();
  uint32_t last_mag_ms = 0;

  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_us = micros();
    const uint32_t now_ms = millis();

    core::ImuSample imu_s;
    core::MagSample mag_s;
    bool imu_ok = false;
    bool mag_ok = false;

    if (xSemaphoreTake(g_i2c_a_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      imu_ok = g_imu.read(now_us, &imu_s);
      if (core::elapsedMs(now_ms, last_mag_ms) >= 12) {
        last_mag_ms = now_ms;
        mag_ok = g_mag.read(now_us, &mag_s);
      }
      xSemaphoreGive(g_i2c_a_mutex);
    }

    core::FlightState phase;
    portENTER_CRITICAL(&g_data_mux);
    phase = g_cached_state;
    if (imu_ok) {
      g_latest_imu = imu_s;
    }
    if (mag_ok) {
      g_latest_mag = mag_s;
    }
    const core::MagSample mag_copy = g_latest_mag;
    portEXIT_CRITICAL(&g_data_mux);

    if (imu_ok) {
      const core::AttitudeEstimate att =
          g_att_est.update(imu_s, mag_copy.valid ? &mag_copy : nullptr, phase);
      portENTER_CRITICAL(&g_data_mux);
      g_latest_att = att;
      portEXIT_CRITICAL(&g_data_mux);
    }

    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kImuPeriodMs));
  }
}

void flightControlTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  TickType_t last_wake = xTaskGetTickCount();
  uint32_t last_checkpoint_ms = millis();
  core::FlightState prev_state = g_fsm.state();

  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_ms = millis();

    core::BaroSample baro_s;
    if (xSemaphoreTake(g_i2c_a_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      (void)g_bmp.read(now_ms, &baro_s);
      xSemaphoreGive(g_i2c_a_mutex);
    }

    core::ImuSample imu_copy;
    core::MagSample mag_copy;
    core::AttitudeEstimate att_copy;
    core::GnssSample gnss_copy;
    uint32_t utc_s = 0;
    bool utc_valid = false;
    uint8_t bq_aux = 0;
    uint16_t batt_mv = 0;
    bool batt_valid = false;
    uint32_t battery_sample_ms = 0;
    bool water_wet = false;
    portENTER_CRITICAL(&g_data_mux);
    imu_copy = g_latest_imu;
    mag_copy = g_latest_mag;
    att_copy = g_latest_att;
    gnss_copy = g_latest_gnss;
    utc_s = g_latest_utc_s;
    utc_valid = g_latest_utc_valid;
    bq_aux = g_bq_aux_byte;
    batt_mv = g_battery_mv;
    batt_valid = g_battery_valid;
    battery_sample_ms = g_battery_sample_ms;
    water_wet = g_water_detected;
    portEXIT_CRITICAL(&g_data_mux);

    core::AltitudeFilterInputs alt_in;
    alt_in.now_ms = now_ms;
    alt_in.baro_valid = baro_s.valid;
    alt_in.baro_altitude_m = baro_s.altitude_m;
    alt_in.gps_valid = gnss_copy.alt_valid;
    alt_in.gps_altitude_m = gnss_copy.alt_m;
    const core::AltitudeEstimate alt_est = g_alt_est.update(alt_in);

    // Expire stale IMU / Mag snapshots so I2C stalls raise fault flags instead of freezing values.
    const uint32_t now_us = micros();
    if (imu_copy.valid && core::elapsedUs(now_us, imu_copy.timestamp_us) > 100000U) {
      imu_copy.valid = false;
    }
    if (mag_copy.valid && core::elapsedUs(now_us, mag_copy.timestamp_us) > 250000U) {
      mag_copy.valid = false;
    }

    float accel_mag_g = 0.0f;
    bool accel_valid = false;
    if (imu_copy.valid) {
      const float ax = imu_copy.accel_mps2_b[0];
      const float ay = imu_copy.accel_mps2_b[1];
      const float az = imu_copy.accel_mps2_b[2];
      accel_mag_g = sqrtf(ax * ax + ay * ay + az * az) / 9.80665f;
      accel_valid = isfinite(accel_mag_g);
    }

    const bool phys_safe_high = readPhysicalSafeHigh();
    const bool espnow_active = g_espnow.isActive();

    core::TelemetryV3Sample snap;
    core::RecoveryOutput rec_out;
    core::FlightState cur_state = core::FlightState::kSafe;

    if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      // Sample eval_now_ms AFTER taking g_state_mutex to eliminate cross-core millis() skew.
      const uint32_t eval_now_ms = millis();
      const core::MissionConfigIdentity id = board::missionIdentity();

      core::LocalEvalContext eval_ctx;
      eval_ctx.now_ms = eval_now_ms;
      eval_ctx.local_fc_id = core::FcId::kMain;
      eval_ctx.local_state = g_fsm.state();
      eval_ctx.local_config_valid = true;
      eval_ctx.local_recovery_capable = !g_recovery.isLockedOut();
      eval_ctx.local_cfg_rev = id.mission_cfg_rev;
      eval_ctx.local_manifest_hash32 = id.manifest_hash32;
      eval_ctx.local_gnss_expected_cfg_id = id.gnss_expected_cfg_id;

      const core::EvaluatedPeerSummary peer_sum = g_peer_eval.evaluate(eval_ctx);
      const core::AuthorityState auth = g_peer_eval.authorityState(eval_ctx);

      if (!phys_safe_high && !g_fsm.isPostLaunchLocked()) {
        g_software_armed = false;
      }

      const bool peer_inhibit_consistent =
          peer_sum.fresh &&
          (((peer_sum.inhibit_bits & protocol::kV3InhibitPhysicalSafeAsserted) != 0) ==
           !phys_safe_high);
      const bool inhibit_fault =
          peer_sum.fresh && !peer_inhibit_consistent &&
          (g_fsm.state() == core::FlightState::kReady ||
           g_fsm.state() == core::FlightState::kArmed);
      if (inhibit_fault) {
        g_attest.onInhibitFault();
      }

      uint16_t faults = 0;
      if (!g_imu.isReady() || !imu_copy.valid) faults |= protocol::kV3FaultImu;
      if (!g_bmp.isReady() || !baro_s.valid || g_bmp.isStuck()) faults |= protocol::kV3FaultBaro;
      if (!g_mag.isReady()) faults |= protocol::kV3FaultMag;
      if (g_imu.i2cConflictDetected()) faults |= protocol::kV3FaultI2cConflict;
      if (!g_mcp.isReady()) faults |= protocol::kV3FaultIoExpander;
      if (!g_lora.isReady()) faults |= protocol::kV3FaultLora;
      if (!g_sd_logger.isReady()) faults |= protocol::kV3FaultSd;
      if (!gnss_copy.pos_valid) faults |= protocol::kV3FaultGnss;
      if (peer_sum.peer_stale) faults |= protocol::kV3FaultPeerStale;
      if (peer_sum.mismatch_latched) faults |= protocol::kV3FaultCfgMismatchLatch;
      if (inhibit_fault) faults |= protocol::kV3FaultInhibitFault;
      if (g_brownout_fault) faults |= protocol::kV3FaultBrownout;
      if (imu_copy.accel_saturated || imu_copy.gyro_saturated) {
        faults |= protocol::kV3FaultSensorSaturated;
      }
      if (imu_copy.fifo_overrun) faults |= protocol::kV3FaultFifoOverrun;
      batt_valid = core::mainBatteryValid(batt_valid, batt_mv, eval_now_ms, battery_sample_ms);
      if (batt_valid && batt_mv < core::kMainBatteryMinMv) faults |= protocol::kV3FaultBatteryLow;
      if (g_servo_stall_latched) faults |= protocol::kV3FaultServoStall;

      const bool fatal_fault = g_imu.i2cConflictDetected();

      core::FlightInputs fin;
      fin.now_ms = eval_now_ms;
      fin.physical_safe_high = phys_safe_high;
      fin.arm_authorized = g_software_armed;
      fin.disarm_requested = !g_software_armed && (g_fsm.state() == core::FlightState::kArmed);
      fin.ground_test_active = g_ground_test_active;
      fin.fatal_fault = fatal_fault;
      fin.acceleration_valid = accel_valid;
      fin.acceleration_magnitude_g = accel_mag_g;
      fin.altitude_valid = alt_est.altitude_valid;
      fin.altitude_m = alt_est.altitude_m;
      fin.vertical_speed_valid = alt_est.vertical_speed_valid;
      fin.vertical_speed_mps = alt_est.vertical_speed_mps;
      fin.water_detected = water_wet;

      const core::FlightEvents fev = g_fsm.update(fin);
      cur_state = g_fsm.state();

      // 2026-12-30 decision (avionics#25): tear down ESP-NOW on LAUNCH_CONFIRMED (never block Core 1).
      if (core::FlightStateMachine::shouldStopMaintenance(g_fsm.liftoffConfirmed(), espnow_active)) {
        g_espnow.requestHardDisable();
        // Keep the inhibit until Core 0 acknowledges shutdown.
      }

      if (fev.state_changed) {
        g_sd_flush_req.store(true);
        if (cur_state == core::FlightState::kArmed && prev_state != core::FlightState::kArmed) {
          g_attest.lockForArmed();
          enqueueCamPulse(board::kCamPulseArmMs);
          recordEvent(1);
        }
        if (prev_state == core::FlightState::kTest && cur_state != core::FlightState::kTest) {
          g_ground_test_active = false;
          g_recovery.reset();
        }
        prev_state = cur_state;
      }
      if (fev.liftoff_detected) {
        enqueueCamPulse(board::kCamPulseLiftoffMs);
        recordEvent(2);
      }
      if (fev.drogue_request) {
        enqueueCamPulse(board::kCamPulseDrogueMs);
        recordEvent(3);
      }
      if (fev.landed_detected) {
        recordEvent(4);
      }

      const bool test_actuate_req =
          (cur_state == core::FlightState::kTest) && g_ground_test_actuate_req.exchange(false);
      core::InterlockInputs ilock;
      ilock.flight_state = cur_state;
      ilock.software_armed = g_software_armed;
      ilock.physical_safe_high = phys_safe_high;
      ilock.ground_test_session_active = g_ground_test_active;
      ilock.peer_inhibit_consistent = peer_inhibit_consistent;
      ilock.config_matched = peer_sum.cfg_match;
      ilock.gnss_qualified =
          (g_attest.gnssQualFlags() & protocol::kV3GnssQualMainQualified) != 0;
      ilock.espnow_disabled = !espnow_active;
      ilock.fresh_auth_required = g_attest.freshAuthRequired();
      ilock.fatal_fault = fatal_fault;
      ilock.channel_locked_out = g_recovery.isLockedOut();
      ilock.battery_ready = core::mainBatteryReady(batt_valid, batt_mv);
      ilock.has_recovery_authority = eval_ctx.local_config_valid && eval_ctx.local_recovery_capable;
      ilock.liftoff_confirmed = g_fsm.liftoffConfirmed();
      ilock.allow_autonomous_inflight_recovery = g_fsm.isInFlight();

      const bool already_executed = g_recovery.commandExecuted();
      rec_out = g_recovery.update(eval_now_ms, ilock, fev.drogue_request || test_actuate_req);
      if (rec_out.stall_cutoff_triggered) {
        g_servo_stall_latched = true;
        faults |= protocol::kV3FaultServoStall;
      }

      // Compute pad-relative AGL for telemetry and peer summary (never transmit raw MSL as AGL).
      core::AltitudeEstimate alt_agl = alt_est;
      if (alt_est.altitude_valid && g_fsm.altitudeZeroValid()) {
        alt_agl.altitude_m = alt_est.altitude_m - g_fsm.altitudeZeroM();
      } else {
        alt_agl.altitude_valid = false;
      }

      snap.fc_id = core::FcId::kMain;
      snap.boot_session_id = g_boot_session_id;
      snap.uptime_ms = eval_now_ms;
      snap.utc_unix_s = utc_s;
      snap.utc_valid = utc_valid;
      snap.mission_cfg_rev = id.mission_cfg_rev;
      snap.manifest_hash32 = id.manifest_hash32;
      snap.gnss_expected_cfg_id = id.gnss_expected_cfg_id;
      snap.gnss_qual_flags = g_attest.gnssQualFlags();
      snap.config_attest_valid = true;
      snap.authority_state = auth;
      snap.flight_state = cur_state;
      snap.drogue_ch_state = rec_out.channel_state;
      snap.main_ch_state = core::ChannelState::kInhibited;  // Independent fuse-cutter
      snap.local_inhibit_bits = rec_out.inhibit_bits;
      snap.fault_flags = faults;
      snap.last_event_code = g_last_event_code;
      snap.last_event_seq = g_last_event_seq;
      snap.espnow_active = espnow_active;
      snap.gnss_locked = g_attest.isGnssLocked();
      snap.recovery_capable = !g_recovery.isLockedOut() && !fatal_fault;
      snap.imu = imu_copy;
      snap.mag = mag_copy;
      snap.baro = baro_s;
      snap.gnss = gnss_copy;
      snap.altitude = alt_agl;
      snap.attitude = att_copy;
      snap.aux_sense_valid = true;
      snap.bq_and_aux_sense = bq_aux;
      snap.battery_valid = batt_valid;
      snap.battery_mv = batt_mv;
      snap.peer = peer_sum;

      TelemetryFrameBlob blob;
      if (g_v3_builder.encodeNext(snap, blob.bytes, sizeof(blob.bytes))) {
        portENTER_CRITICAL(&g_data_mux);
        g_latest_frame = blob;
        g_have_latest_frame = true;
        g_cached_state = cur_state;
        g_cached_espnow_active = espnow_active;
        g_cached_fault_active = (faults != 0);
        g_cached_inhibit_bits = rec_out.inhibit_bits;
        g_cached_fault_flags = faults;
        g_cached_gnss_qual_flags = snap.gnss_qual_flags;
        portEXIT_CRITICAL(&g_data_mux);
        g_cached_liftoff_confirmed.store(g_fsm.liftoffConfirmed(), std::memory_order_release);

        if (xQueueSend(g_sd_queue, &blob, 0) != pdTRUE) {
          g_sd_drop_count++;
        }
      }

      core::PeerStatusData self_peer;
      self_peer.fc_id = core::FcId::kMain;
      self_peer.boot_session_id = g_boot_session_id;
      self_peer.sequence = ++g_peer_tx_seq;
      self_peer.rx_timestamp_ms = eval_now_ms;
      self_peer.mission_cfg_rev = id.mission_cfg_rev;
      self_peer.manifest_hash32 = id.manifest_hash32;
      self_peer.gnss_expected_cfg_id = id.gnss_expected_cfg_id;
      self_peer.gnss_qual_flags = snap.gnss_qual_flags;
      self_peer.authority_state = auth;
      self_peer.flight_state = cur_state;
      self_peer.drogue_ch_state = rec_out.channel_state;
      self_peer.inhibit_bits = rec_out.inhibit_bits;
      self_peer.fault_flags = faults;
      self_peer.alt_valid = alt_agl.altitude_valid;
      self_peer.alt_agl_m = alt_agl.altitude_m;
      self_peer.vel_z_valid = alt_agl.vertical_speed_valid;
      self_peer.vel_z_mps = alt_agl.vertical_speed_mps;
      self_peer.recovery_capable = snap.recovery_capable;
      self_peer.dual_accept = false;
      self_peer.valid = true;

      portENTER_CRITICAL(&g_data_mux);
      g_latest_local_peer_status = self_peer;
      portEXIT_CRITICAL(&g_data_mux);

      // Record the transition before applying the first output. Do not wait
      // for the periodic checkpoint or for the end of the one-shot.
      const bool accepted = !already_executed && g_recovery.commandExecuted();
      if (accepted || fev.drogue_request ||
          core::elapsedMs(eval_now_ms, last_checkpoint_ms) >= kCheckpointPeriodMs) {
        last_checkpoint_ms = eval_now_ms;
        if (g_fsm.isInFlight()) {
          storage::FlightCheckpointData cp;
          cp.boot_session_id = g_boot_session_id;
          cp.active = true;
          cp.flight_state = cur_state;
          cp.liftoff_confirmed = g_fsm.liftoffConfirmed();
          cp.altitude_zero_valid = g_fsm.altitudeZeroValid();
          cp.altitude_zero_m = g_fsm.altitudeZeroM();
          cp.flight_elapsed_ms = g_fsm.flightElapsedMs(eval_now_ms);
          cp.drogue_locked_out = g_recovery.checkpointLockedOut();
          cp.mismatch_latched = g_peer_eval.mismatchLatched();
          cp.takeover_latched = false;
          // Pure RAM RTC write on Core 1; NVS Flash flush deferred to Core 0!
          g_checkpoint.saveRtcOnly(cp);
          g_nvs_flush_req.store(true, std::memory_order_release);
        } else if (cur_state == core::FlightState::kSafe ||
                   cur_state == core::FlightState::kLanded) {
          g_checkpoint.clear();
        }
      }

      xSemaphoreGive(g_state_mutex);
    }

    // Apply physical output strictly through compile-time gated driver.
    g_servo.apply(rec_out);

    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kControlPeriodMs));
  }
}

void auxSensorTask(void *arg) {
  (void)arg;
  TickType_t last_wake = xTaskGetTickCount();
  uint32_t tick_count = 0;
  for (;;) {
    const uint32_t now_ms = millis();

    // 50 Hz MCP23017 polling keeps camera sync pulse widths accurate (100/250/500 ms).
    if (xSemaphoreTake(g_i2c_ext_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      g_mcp.poll(now_ms);
      if (!g_mcp.isPulseActive() && g_cam_pulse_queue != nullptr) {
        uint16_t pulse_ms = 0;
        if (xQueueReceive(g_cam_pulse_queue, &pulse_ms, 0) == pdTRUE) {
          g_mcp.triggerCameraPulse(now_ms, pulse_ms);
        }
      }
      xSemaphoreGive(g_i2c_ext_mutex);
    }

    if (g_pending_rtc_write.exchange(false)) {
      const uint32_t epoch = g_pending_rtc_unix.load();
      if (g_rtc.isReady() && xSemaphoreTake(g_i2c_a_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        (void)g_rtc.writeUnixSeconds(epoch);
        xSemaphoreGive(g_i2c_a_mutex);
      }
    }

    if ((tick_count++ % 5U) == 0U) {
      uint16_t batt_mv = g_aux.readBatteryMv();
      bool batt_valid = (batt_mv > 1000 && batt_mv != UINT16_MAX);
      const bool wet = g_aux.readWaterDetected();
      const bool mag_sw = g_aux.readMagSwitchActive();

      uint8_t bq_chg = 0;
      bool bq_ok = false;
      if (g_bq_present && xSemaphoreTake(g_i2c_ext_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        drivers::Bq25887Reading r;
        if (g_bq.read(&r) && r.valid) {
          batt_mv = r.vbat_mv;
          batt_valid = true;
          bq_chg = r.chg_status;
          bq_ok = true;
        }
        xSemaphoreGive(g_i2c_ext_mutex);
      }

      uint32_t rtc_unix = 0;
      bool rtc_ok = false;
      if (g_rtc.isReady() && xSemaphoreTake(g_i2c_a_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
        rtc_ok = g_rtc.readUnixSeconds(&rtc_unix);
        xSemaphoreGive(g_i2c_a_mutex);
      }

      uint8_t bq_aux_byte = static_cast<uint8_t>(
          (bq_ok ? 0x01U : 0x00U) |
          ((bq_chg & 0x07U) << 1) |
          (wet ? 0x10U : 0x00U) |
          (mag_sw ? 0x20U : 0x00U));

      core::FlightState st;
      bool fault_active;
      portENTER_CRITICAL(&g_data_mux);
      g_battery_mv = batt_mv;
      g_battery_valid = batt_valid;
      g_battery_sample_ms = now_ms;
      g_water_detected = wet;
      g_mag_switch_active = mag_sw;
      g_bq_aux_byte = bq_aux_byte;
      if (rtc_ok && (!g_gnss_utc_seen || core::elapsedMs(now_ms, g_gnss_last_utc_ms) > 5000U)) {
        g_latest_utc_s = rtc_unix;
        g_latest_utc_valid = true;
      }
      st = g_cached_state;
      fault_active = g_cached_fault_active;
      portEXIT_CRITICAL(&g_data_mux);

      g_aux.updateBuzzer(now_ms, st, fault_active);
    }

    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kAuxPeriodMs));
  }
}

void gnssTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_ms = millis();
    g_gnss.poll(now_ms);

    if (g_gnss_config_req.exchange(false)) {
      core::FlightState st = core::FlightState::kSafe;
      bool locked = false;
      if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        st = g_fsm.state();
        locked = g_attest.isGnssLocked();
        xSemaphoreGive(g_state_mutex);
      }
      const bool ok = g_gnss.configureSafeMode(st,
                                               !readPhysicalSafeHigh(),
                                               locked,
                                               board::kGnssExpectedCfgId);
      if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        g_attest.setMainGnssQualified(ok, g_gnss.observedCfgId());
        xSemaphoreGive(g_state_mutex);
      }
    }

    core::GnssSample sample;
    (void)g_gnss.latestSample(now_ms, &sample);
    uint32_t utc = 0;
    const bool utc_ok = g_gnss.latestUtc(&utc);

    portENTER_CRITICAL(&g_data_mux);
    g_latest_gnss = sample;
    if (utc_ok) {
      g_latest_utc_s = utc;
      g_latest_utc_valid = true;
      g_gnss_utc_seen = true;
      g_gnss_last_utc_ms = now_ms;
    }
    portEXIT_CRITICAL(&g_data_mux);

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// Called with g_state_mutex held, including the final two-phase commit check.
bool mainPackReadyForArm() {
  portENTER_CRITICAL(&g_data_mux);
  const uint16_t mv = g_battery_mv;
  const bool valid = g_battery_valid;
  const uint32_t sampled = g_battery_sample_ms;
  portEXIT_CRITICAL(&g_data_mux);
  return core::mainBatteryReady(core::mainBatteryValid(valid, mv, millis(), sampled), mv);
}

void applyDualDecision(const core::DualDecisionResult &res) {
  if (!res.valid) {
    return;
  }
  protocol::DualAckV3 ack = res.ack;
  bool both_ok = res.should_apply_and_commit;
  bool applied = false;
  if (both_ok) {
    if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      const auto code = static_cast<protocol::CmdV3CmdCode>(res.cmd.cmd_code);
      if (code == protocol::CmdV3CmdCode::kArmRequest) {
        if (g_fsm.state() != core::FlightState::kReady || !readPhysicalSafeHigh() ||
            !mainPackReadyForArm()) {
          both_ok = false;
          ack.main_status = static_cast<uint8_t>(protocol::CmdV3AckStatus::kRejected);
          ack.main_reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
        } else {
          g_software_armed = true;
          g_attest.clearFreshAuthAfterNewSession();
        }
      } else if (code == protocol::CmdV3CmdCode::kDisarmRequest) {
        g_software_armed = false;
      } else if (code == protocol::CmdV3CmdCode::kGroundTestEnter) {
#if defined(BUILD_SAFETY_GROUND_TEST)
        g_ground_test_active = true;
#endif
      } else if (code == protocol::CmdV3CmdCode::kGroundTestActuate) {
#if defined(BUILD_SAFETY_GROUND_TEST)
        if (g_ground_test_active && (res.cmd.param0 == 0 || res.cmd.param0 == 1)) {
          g_ground_test_actuate_req.store(true);
        }
#endif
      } else if (code == protocol::CmdV3CmdCode::kGroundTestExit) {
        g_ground_test_active = false;
        g_ground_test_actuate_req.store(false);
        g_recovery.reset();
      } else if (code == protocol::CmdV3CmdCode::kRtcSync) {
        g_pending_rtc_unix.store(res.cmd.param0);
        g_pending_rtc_write.store(true);
      } else if (code == protocol::CmdV3CmdCode::kGnssConfigWrite) {
        g_gnss_config_req.store(true);
      }
      ack.main_state = static_cast<uint8_t>(g_fsm.state());
      applied = both_ok;
      xSemaphoreGive(g_state_mutex);
    } else {
      // Fail-closed: cannot acquire state lock to commit command.
      both_ok = false;
      ack.main_status = static_cast<uint8_t>(protocol::CmdV3AckStatus::kRejected);
      ack.main_reject_bits |= protocol::kCmdV3RejectPeerTimeout;
    }
  }
  ack.overall_status = static_cast<uint8_t>(
      (both_ok && applied) ? protocol::CmdV3AckStatus::kAccepted
                           : protocol::CmdV3AckStatus::kRejected);

  if (both_ok && applied) {
    (void)g_peer_uart.sendCommandCommit(res.ack.session_id, res.cmd.cmd_code);
  }

  uint8_t frame[protocol::kCmdV3LenDualAck];
  if (protocol::encodeDualAckV3(ack, frame, sizeof(frame))) {
    pushReply(res.transport, frame, sizeof(frame));
  }
}

void peerUartTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  uint32_t last_hb_ms = 0;

  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_ms = millis();

    // Send 20 Hz COBS heartbeat to Backup (U15).
    if (core::elapsedMs(now_ms, last_hb_ms) >= kPeerTxPeriodMs) {
      last_hb_ms = now_ms;
      core::PeerStatusData self_copy;
      portENTER_CRITICAL(&g_data_mux);
      self_copy = g_latest_local_peer_status;
      portEXIT_CRITICAL(&g_data_mux);
      if (self_copy.valid) {
        (void)g_peer_uart.sendHeartbeat(self_copy);
      }
    }

    // Drain incoming COBS events from Backup.
    for (int i = 0; i < 8; ++i) {
      const comms::PeerRxEvent ev = g_peer_uart.poll(now_ms);
      if (ev.type == comms::PeerRxEventType::kNone) {
        break;
      }
      if (ev.type == comms::PeerRxEventType::kHeartbeat) {
        if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
          g_peer_eval.onPeerFrame(ev.heartbeat);
          const bool bkp_gnss_ok =
              (ev.heartbeat.gnss_qual_flags & protocol::kV3GnssQualBackupQualified) != 0;
          g_attest.setBackupGnssQualified(bkp_gnss_ok, ev.heartbeat.gnss_expected_cfg_id);
          xSemaphoreGive(g_state_mutex);
        }
      } else if (ev.type == comms::PeerRxEventType::kChallengeNonceAck) {
        core::PendingChallengeState chal;
        if (g_dual_coord.onBackupNonce(ev.nonce_ack.session_id, &chal)) {
          protocol::ChallengeRespV3 resp;
          bool issued = false;
          if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
            issued = g_challenge.issueChallengeWithCounter(now_ms,
                                                           chal.session_id,
                                                           g_pending_chal_counter,
                                                           chal.req.source_id,
                                                           chal.req.cmd_code,
                                                           chal.main_nonce,
                                                           ev.nonce_ack.backup_nonce,
                                                           10000,
                                                           &resp);
            xSemaphoreGive(g_state_mutex);
          }
          if (issued) {
            uint8_t frame[protocol::kCmdV3LenChallengeResp];
            if (protocol::encodeChallengeRespV3(resp, frame, sizeof(frame))) {
              pushReply(chal.transport, frame, sizeof(frame));
            }
          }
        }
      } else if (ev.type == comms::PeerRxEventType::kCommandDecisionAck) {
        applyDualDecision(g_dual_coord.onBackupDecision(ev.cmd_ack.session_id,
                                                        ev.cmd_ack.status,
                                                        ev.cmd_ack.reject_bits,
                                                        ev.cmd_ack.backup_state));
      }
    }

    // Process incoming Command v3 requests queued from USB or LoRa.
    CommandQueueItem item;
    if (xQueueReceive(g_cmd_queue, &item, 0) == pdTRUE) {
      if (item.type == comms::UsbCmdEventType::kChallengeReq) {
        uint32_t sid = esp_random();
        if (sid == 0) sid = 1;
        g_pending_chal_counter = g_cmd_seq_counter++;
        if (g_pending_chal_counter == 0) {
          g_pending_chal_counter = g_cmd_seq_counter++;
        }
        uint8_t main_nonce[8];
        esp_fill_random(main_nonce, sizeof(main_nonce));
        g_dual_coord.beginChallenge(sid, now_ms, item.transport, item.challenge_req, main_nonce);
        (void)g_peer_uart.sendChallengeRelay(sid, g_pending_chal_counter, main_nonce, item.raw, item.raw_len);
      } else if (item.type == comms::UsbCmdEventType::kSignedCmd) {
        const auto code = static_cast<protocol::CmdV3CmdCode>(item.signed_cmd.cmd_code);

        // Fail-closed: default reject until mutex is acquired and all checks pass.
        uint16_t reject = protocol::kCmdV3RejectPeerTimeout;
        core::FlightState cur_state = core::FlightState::kSafe;
        if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(15)) == pdTRUE) {
          reject = g_challenge.verifyAndConsume(now_ms, item.signed_cmd);
          xSemaphoreGive(g_state_mutex);
        }

        if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(15)) == pdTRUE) {
          cur_state = g_fsm.state();
          core::CommandRouteContext rctx;
          rctx.now_ms = now_ms;
          rctx.flight_state = cur_state;
          rctx.physical_safe_low = !readPhysicalSafeHigh();
          rctx.espnow_disabled = !g_espnow.isActive();

          const core::CommandDecision route =
              core::CommandRouter::checkPermission(item.signed_cmd, rctx);
          reject |= route.reject_bits;

          if (code == protocol::CmdV3CmdCode::kArmRequest) {
            const auto id = board::missionIdentity();
            core::LocalEvalContext eval_ctx;
            eval_ctx.now_ms = now_ms;
            eval_ctx.local_fc_id = core::FcId::kMain;
            eval_ctx.local_state = cur_state;
            eval_ctx.local_config_valid = true;
            eval_ctx.local_recovery_capable = !g_recovery.isLockedOut();
            eval_ctx.local_cfg_rev = id.mission_cfg_rev;
            eval_ctx.local_manifest_hash32 = id.manifest_hash32;
            eval_ctx.local_gnss_expected_cfg_id = id.gnss_expected_cfg_id;
            const core::EvaluatedPeerSummary peer_sum = g_peer_eval.evaluate(eval_ctx);
            core::PreArmGateInputs pin;
            pin.main_battery_ready = mainPackReadyForArm();
            pin.main_physical_safe_high = readPhysicalSafeHigh();
            pin.backup_physical_safe_high =
                peer_sum.fresh &&
                ((peer_sum.inhibit_bits & protocol::kV3InhibitPhysicalSafeAsserted) == 0);
            pin.main_config_valid = true;
            pin.backup_config_valid = peer_sum.fresh && peer_sum.cfg_match;
            pin.peer_fresh = peer_sum.fresh;
            pin.peer_cfg_match = peer_sum.cfg_match;
            pin.peer_gnss_match = peer_sum.gnss_match;
            pin.main_gnss_qualified =
                (g_attest.gnssQualFlags() & protocol::kV3GnssQualMainQualified) != 0;
            pin.backup_gnss_qualified =
                (g_attest.gnssQualFlags() & protocol::kV3GnssQualBackupQualified) != 0;
            pin.espnow_disabled = !g_espnow.isActive();
            pin.dual_acceptance_valid = (reject == 0);
            reject |= g_attest.evaluatePreArm(pin).reject_bits;
          }
          xSemaphoreGive(g_state_mutex);
        } else {
          reject |= protocol::kCmdV3RejectPeerTimeout;
        }

        g_dual_coord.beginSignedCmd(item.signed_cmd.session_id,
                                    now_ms,
                                    item.transport,
                                    item.signed_cmd,
                                    reject,
                                    cur_state);

        // Re-encode SignedCmdV3 with Main's verified physical transport so Backup enforces ADR-0041.
        uint8_t relay_raw[protocol::kCmdV3LenSignedCmd];
        if (protocol::encodeSignedCmdV3(item.signed_cmd, relay_raw, sizeof(relay_raw))) {
          (void)g_peer_uart.sendSignedCmdRelay(relay_raw, sizeof(relay_raw));
        } else {
          (void)g_peer_uart.sendSignedCmdRelay(item.raw, item.raw_len);
        }
      }
    }

    // Fail-closed timeouts for pending Dual Acceptance transactions.
    applyDualDecision(g_dual_coord.pollTimeout(now_ms));

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void enqueueCommandFromRaw(protocol::CmdV3Transport transport,
                           const uint8_t *buf,
                           size_t len) {
  if (len == protocol::kCmdV3LenChallengeReq &&
      buf[4] == protocol::kCmdV3MsgChallengeReq) {
    CommandQueueItem item;
    if (protocol::decodeChallengeReqV3(buf, len, &item.challenge_req)) {
      item.transport = transport;
      item.type = comms::UsbCmdEventType::kChallengeReq;
      memcpy(item.raw, buf, len);
      item.raw_len = len;
      (void)xQueueSend(g_cmd_queue, &item, 0);
    }
  } else if (len == protocol::kCmdV3LenSignedCmd &&
             buf[4] == protocol::kCmdV3MsgSignedCmd) {
    CommandQueueItem item;
    if (protocol::decodeSignedCmdV3(buf, len, &item.signed_cmd)) {
      item.transport = transport;
      item.type = comms::UsbCmdEventType::kSignedCmd;
      item.signed_cmd.transport = static_cast<uint8_t>(transport);
      memcpy(item.raw, buf, len);
      item.raw_len = len;
      (void)xQueueSend(g_cmd_queue, &item, 0);
    }
  }
}

void loraTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  uint32_t last_retry_ms = 0;

  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_ms = millis();

    if (!g_lora.isReady()) {
      if (core::elapsedMs(now_ms, last_retry_ms) >= kLoraRetryIntervalMs) {
        last_retry_ms = now_ms;
        (void)g_lora.begin();
      }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    core::FlightState st;
    portENTER_CRITICAL(&g_data_mux);
    st = g_cached_state;
    portEXIT_CRITICAL(&g_data_mux);

    const bool pad_phase =
        st == core::FlightState::kSafe ||
        st == core::FlightState::kReady ||
        st == core::FlightState::kArmed ||
        st == core::FlightState::kTest;
    const core::LoRaSlotAction slot = g_lora_sched.poll(now_ms, st);

    uint8_t rx_buf[64];
    size_t rx_len = 0;
    // Pass pad_phase directly so LoraSx1262Driver enters RX immediately on DIO1 TX-done
    // (eliminates preamble collision against ground_receiver's immediate uplink reply).
    const drivers::LoraEvent ev = g_lora.poll(now_ms,
                                              pad_phase,
                                              rx_buf,
                                              sizeof(rx_buf),
                                              &rx_len);
    if (ev == drivers::LoraEvent::kRxPacket && rx_len > 0 && pad_phase) {
      enqueueCommandFromRaw(protocol::CmdV3Transport::kLoraPad, rx_buf, rx_len);
    }

    if (!g_lora.isTransmitting()) {
      ReplyPacket reply;
      if (slot.tx_due) {
        TelemetryFrameBlob blob;
        bool have = false;
        portENTER_CRITICAL(&g_data_mux);
        if (g_have_latest_frame) {
          blob = g_latest_frame;
          have = true;
        }
        portEXIT_CRITICAL(&g_data_mux);
        if (have) {
          (void)g_lora.startTransmit(blob.bytes, sizeof(blob.bytes), now_ms);
        }
      } else if (slot.rx_window_allowed &&
                 xQueueReceive(g_lora_reply_queue, &reply, 0) == pdTRUE) {
        (void)g_lora.startTransmit(reply.bytes, reply.len, now_ms);
      } else if (slot.rx_window_allowed) {
        (void)g_lora.enterReceive(true);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void usbServiceTask(void *arg) {
  (void)arg;
  uint32_t last_mirror_ms = 0;
  for (;;) {
    const uint32_t now_ms = millis();

    const comms::UsbCmdEvent ev = g_usb.poll();
    if (ev.type != comms::UsbCmdEventType::kNone) {
      CommandQueueItem item;
      item.transport = protocol::CmdV3Transport::kUsbUart;
      item.type = ev.type;
      item.challenge_req = ev.challenge_req;
      item.signed_cmd = ev.signed_cmd;
      if (ev.type == comms::UsbCmdEventType::kSignedCmd) {
        item.signed_cmd.transport = static_cast<uint8_t>(protocol::CmdV3Transport::kUsbUart);
      }
      memcpy(item.raw, ev.raw, ev.raw_len);
      item.raw_len = ev.raw_len;
      (void)xQueueSend(g_cmd_queue, &item, 0);
    }

    ReplyPacket reply;
    while (xQueueReceive(g_usb_reply_queue, &reply, 0) == pdTRUE) {
      g_usb.writeBytes(reply.bytes, reply.len);
    }

    if (core::elapsedMs(now_ms, last_mirror_ms) >= kUsbMirrorPeriodMs) {
      last_mirror_ms = now_ms;
      TelemetryFrameBlob blob;
      bool have = false;
      portENTER_CRITICAL(&g_data_mux);
      if (g_have_latest_frame) {
        blob = g_latest_frame;
        have = true;
      }
      portEXIT_CRITICAL(&g_data_mux);
      if (have) {
        g_usb.writeBytes(blob.bytes, sizeof(blob.bytes));
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void espNowMaintTask(void *arg) {
  (void)arg;
  for (;;) {
    core::FlightState st;
    comms::MaintSnapshot snap;
    portENTER_CRITICAL(&g_data_mux);
    st = g_cached_state;
    snap.fc_id = static_cast<uint8_t>(core::FcId::kMain);
    snap.flight_state = static_cast<uint8_t>(st);
    snap.fault_flags = g_cached_fault_flags;
    snap.inhibit_bits = g_cached_inhibit_bits;
    snap.battery_mv = g_battery_mv;
    snap.gnss_qual_flags = g_cached_gnss_qual_flags;
    snap.uptime_ms = millis();
    snap.cal_status = g_mag.calibrationValid() ? 1 : 0;
    portEXIT_CRITICAL(&g_data_mux);

    const bool liftoff_conf = g_cached_liftoff_confirmed.load(std::memory_order_acquire);
    if (core::FlightStateMachine::shouldStopMaintenance(liftoff_conf, g_espnow.isActive())) {
      g_espnow.hardDisable();
    } else if (g_espnow.isActive()) {
      g_espnow.updateSnapshot(snap);
      g_espnow.poll();
      uint8_t esp_cmd[64];
      size_t esp_len = 0;
      if (g_espnow.popCommandFrame(esp_cmd, sizeof(esp_cmd), &esp_len)) {
        enqueueCommandFromRaw(protocol::CmdV3Transport::kEspnowMaint, esp_cmd, esp_len);
      }
    }
    // Deferred NVS checkpoint flush runs strictly on Core 0 so Core 1 never stalls on Flash cache.
    if (g_nvs_flush_req.exchange(false, std::memory_order_acq_rel)) {
      g_checkpoint.flushNvs();
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void sdLoggerTask(void *arg) {
  (void)arg;
  TelemetryFrameBlob blob;
  for (;;) {
    if (xQueueReceive(g_sd_queue, &blob, pdMS_TO_TICKS(50)) == pdTRUE) {
      g_sd_logger.appendFrame(blob.bytes, millis());
    } else if (g_sd_flush_req.exchange(false)) {
      (void)g_sd_logger.flushNow(millis());
    } else {
      g_sd_logger.pollFlush(millis());
    }
  }
}

}  // namespace

void setup() {
  // Ensure recovery outputs are LOW before anything else runs.
  g_servo.init();
  pinMode(board::kPinMainSafe, INPUT_PULLUP);
  pinMode(board::kPinGnssPps, INPUT);

  g_usb.begin(board::kUsbSerialBaud);
  esp_task_wdt_init(kWdtTimeoutSec, true);

  g_i2c_a_mutex = xSemaphoreCreateMutex();
  g_i2c_ext_mutex = xSemaphoreCreateMutex();
  g_state_mutex = xSemaphoreCreateMutex();
  g_sd_queue = xQueueCreate(kSdQueueDepth, sizeof(TelemetryFrameBlob));
  g_cmd_queue = xQueueCreate(8, sizeof(CommandQueueItem));
  g_lora_reply_queue = xQueueCreate(4, sizeof(ReplyPacket));
  g_usb_reply_queue = xQueueCreate(4, sizeof(ReplyPacket));
  g_cam_pulse_queue = xQueueCreate(8, sizeof(uint16_t));

  g_boot_session_id = g_checkpoint.allocateNextBootSession();

  // Load Command v3 PSK from NVS (flight_live fails closed to 0 if unprovisioned).
  uint8_t cmd_psk[32] = {0};
  const size_t cmd_psk_len = storage::loadCommandPsk(
      cmd_psk, board::kBenchCommandPsk, board::kBenchCommandPskLen);
  g_challenge.setPsk(cmd_psk, cmd_psk_len);
  memset(cmd_psk, 0, sizeof(cmd_psk));

  const esp_reset_reason_t rst_reason = esp_reset_reason();
  g_brownout_fault = (rst_reason == ESP_RST_BROWNOUT);

  storage::FlightCheckpointData cp;
  if (rst_reason == ESP_RST_POWERON || !readPhysicalSafeHigh()) {
    g_checkpoint.clear();
  } else if (g_checkpoint.loadActive(&cp)) {
    // Keep newly allocated g_boot_session_id so Ground Station detects in-flight reboot.
    g_fsm.restoreInFlightState(cp.flight_state,
                               cp.flight_elapsed_ms,
                               cp.altitude_zero_m,
                               cp.altitude_zero_valid,
                               cp.liftoff_confirmed,
                               cp.drogue_locked_out,
                               millis());
    g_peer_eval.restoreLatches(cp.mismatch_latched, cp.takeover_latched);
    if (cp.flight_state == core::FlightState::kAscent ||
        cp.flight_state == core::FlightState::kApogee ||
        cp.flight_state == core::FlightState::kDescent) {
      g_software_armed = true;
      g_attest.lockForArmed();
    }
    if (cp.drogue_locked_out) {
      g_recovery.restoreLockedOut();
    }
    g_cached_state = cp.flight_state;
    g_cached_liftoff_confirmed.store(cp.liftoff_confirmed, std::memory_order_release);
  }

  // Primary sensor bus I2C_A (400 kHz, fallback 100 kHz).
  Wire.begin(board::kPinI2cASda, board::kPinI2cAScl, board::kI2cAClockPrimaryHz);
  Wire.setTimeOut(board::kI2cTimeoutMs);
  if (!g_imu.begin()) {
    Wire.setClock(board::kI2cAClockFallbackHz);
    (void)g_imu.begin();
  }
  (void)g_bmp.begin();
  (void)g_mag.begin();
  (void)g_rtc.begin(g_imu.i2cConflictDetected());

  // Expansion & optional BQ25887 bus I2C_EXT.
  Wire1.begin(board::kPinI2cExtSda, board::kPinI2cExtScl, board::kI2cExtClockHz);
  Wire1.setTimeOut(board::kI2cTimeoutMs);
  (void)g_mcp.begin();
  g_bq_present = g_bq.begin();

  g_aux.begin();
  g_gnss.begin(board::kPinGnssRx, board::kPinGnssTx, board::kGnssBaudDefault);
  g_peer_uart.begin(board::kPinPeerRx, board::kPinPeerTx, board::kPeerUartBaud);
  (void)g_lora.begin();
  (void)g_sd_logger.begin(board::kPinSdSck, board::kPinSdMiso, board::kPinSdMosi, board::kPinSdCs);

  // Pad/Ground ESP-NOW (Ch 1) stays active through ARMED until LAUNCH_CONFIRMED (2026-12-30).
  if (!g_fsm.liftoffConfirmed() && g_fsm.state() < core::FlightState::kAscent) {
    (void)g_espnow.begin();
  }

  // Core 1: deterministic flight control & sensor fusion.
  xTaskCreatePinnedToCore(imuAhrsTask, "ImuAhrs", 6144, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(flightControlTask, "FlightCtrl", 8192, nullptr, 4, nullptr, 1);
  xTaskCreatePinnedToCore(auxSensorTask, "AuxSensor", 4096, nullptr, 2, nullptr, 1);

  // Core 0: communications, GNSS, SD logging.
  xTaskCreatePinnedToCore(gnssTask, "GnssTask", 4096, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(peerUartTask, "PeerUart", 4096, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(loraTask, "LoRaTask", 6144, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(usbServiceTask, "UsbService", 6144, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(espNowMaintTask, "EspNowMaint", 4096, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(sdLoggerTask, "SdLogger", 8192, nullptr, 2, nullptr, 0);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
