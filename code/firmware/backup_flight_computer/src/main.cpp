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
#include "board/backup_rev2_pins.h"
#include "comms/espnow_maint.h"
#include "comms/peer_uart.h"
#include "comms/usb_service.h"
#include "drivers/bmp580_driver.h"
#include "drivers/icm42688_driver.h"
#include "drivers/max_m10s_ubx_rx_only.h"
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
constexpr uint32_t kPeerTxPeriodMs = 50;      // 20 Hz
constexpr uint32_t kUsbMirrorPeriodMs = 100;  // 10 Hz
constexpr uint32_t kCheckpointPeriodMs = 1000;
constexpr uint32_t kCommitTimeoutMs = 500;
constexpr size_t kSdQueueDepth = 64;

struct TelemetryFrameBlob {
  uint8_t bytes[protocol::kTelemetryV3FrameLength];
};

SemaphoreHandle_t g_i2c_b_mutex = nullptr;
SemaphoreHandle_t g_state_mutex = nullptr;
portMUX_TYPE g_data_mux = portMUX_INITIALIZER_UNLOCKED;
QueueHandle_t g_sd_queue = nullptr;

// Hardware drivers.
drivers::Bmp580Driver g_bmp(Wire, board::kAddrBmp580);
drivers::Icm42688Driver g_imu(Wire, board::kAddrIcm42688);
drivers::MaxM10sUbxRxOnlyDriver g_gnss(Serial1);
drivers::ServoRecoveryDriver g_servo(board::kPinReleaseBackup,
                                     board::kPinPwmBackup,
                                     board::kLedcChServo);
comms::BackupPeerUartLink g_peer_uart(Serial2);
comms::BackupUsbService g_usb;
comms::EspNowMaint g_espnow;
storage::SdBinLogger g_sd_logger("v3_bkp");
storage::FlightCheckpointStore g_checkpoint("rk27_bkp");

// Pure FlightCore modules.
core::BaroAltitudeEstimator g_alt_est;
core::AttitudeEstimator g_att_est([] {
  core::AttitudeConfig cfg;
  cfg.enable_magnetometer = false;  // Backup 6-axis (no magnetometer on I2C_B)
  return cfg;
}());
core::FlightStateMachine g_fsm(core::FcId::kBackup);
core::PeerEvaluator g_peer_eval;
core::RecoveryManager g_recovery;
core::AttestationManager g_attest(board::missionIdentity());
core::ChallengeManager g_challenge(nullptr, 0);
core::BackupTwoPhaseCommit g_two_phase(kCommitTimeoutMs);
core::TelemetryV3Builder g_v3_builder;

// Shared state.
uint8_t g_boot_session_id = 1;
core::ImuSample g_latest_imu;
core::AttitudeEstimate g_latest_att;
core::GnssSample g_latest_gnss;
uint32_t g_latest_utc_s = 0;
bool g_latest_utc_valid = false;
bool g_gnss_stream_ok = false;

core::FlightState g_cached_state = core::FlightState::kSafe;
uint16_t g_cached_fault_flags = 0;
uint16_t g_cached_inhibit_bits = 0;
uint8_t g_cached_gnss_qual_flags = 0;
uint8_t g_last_event_code = 0;
uint8_t g_last_event_seq = 0;

bool g_software_armed = false;
bool g_ground_test_active = false;
bool g_servo_stall_latched = false;
bool g_brownout_fault = false;
std::atomic<bool> g_ground_test_actuate_req{false};
std::atomic<bool> g_nvs_flush_req{false};
std::atomic<bool> g_sd_flush_req{false};
std::atomic<bool> g_cached_liftoff_confirmed{false};
uint32_t g_peer_tx_seq = 0;
uint32_t g_sd_drop_count = 0;

TelemetryFrameBlob g_latest_frame;
bool g_have_latest_frame = false;
core::PeerStatusData g_latest_local_peer_status;

bool readPhysicalSafeHigh() {
  // main_Rev2: BACKUP_SAFE active-LOW = SAFE, HIGH = armable.
  return digitalRead(board::kPinBackupSafe) == HIGH;
}

void recordEvent(uint8_t code) {
  g_last_event_code = code;
  g_last_event_seq++;
}

void imuAhrsTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  TickType_t last_wake = xTaskGetTickCount();

  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_us = micros();

    core::ImuSample imu_s;
    bool imu_ok = false;
    if (xSemaphoreTake(g_i2c_b_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      imu_ok = g_imu.read(now_us, &imu_s);
      xSemaphoreGive(g_i2c_b_mutex);
    }

    core::FlightState phase;
    portENTER_CRITICAL(&g_data_mux);
    phase = g_cached_state;
    if (imu_ok) {
      g_latest_imu = imu_s;
    }
    portEXIT_CRITICAL(&g_data_mux);

    if (imu_ok) {
      const core::AttitudeEstimate att = g_att_est.update(imu_s, nullptr, phase);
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
    if (xSemaphoreTake(g_i2c_b_mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
      (void)g_bmp.read(now_ms, &baro_s);
      xSemaphoreGive(g_i2c_b_mutex);
    }

    core::ImuSample imu_copy;
    core::AttitudeEstimate att_copy;
    core::GnssSample gnss_copy;
    uint32_t utc_s = 0;
    bool utc_valid = false;
    bool gnss_ok = false;
    portENTER_CRITICAL(&g_data_mux);
    imu_copy = g_latest_imu;
    att_copy = g_latest_att;
    gnss_copy = g_latest_gnss;
    utc_s = g_latest_utc_s;
    utc_valid = g_latest_utc_valid;
    gnss_ok = g_gnss_stream_ok;
    portEXIT_CRITICAL(&g_data_mux);

    core::AltitudeFilterInputs alt_in;
    alt_in.now_ms = now_ms;
    alt_in.baro_valid = baro_s.valid;
    alt_in.baro_altitude_m = baro_s.altitude_m;
    alt_in.gps_valid = gnss_copy.alt_valid;
    alt_in.gps_altitude_m = gnss_copy.alt_m;
    const core::AltitudeEstimate alt_est = g_alt_est.update(alt_in);

    if (imu_copy.valid && core::elapsedUs(micros(), imu_copy.timestamp_us) > 100000U) {
      imu_copy.valid = false;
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

    core::RecoveryOutput rec_out;
    core::FlightState cur_state = core::FlightState::kSafe;

    if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      // Sample eval_now_ms AFTER taking g_state_mutex to eliminate cross-core millis() underflow.
      const uint32_t eval_now_ms = millis();
      const core::MissionConfigIdentity id = board::missionIdentity();
      g_attest.setBackupGnssQualified(gnss_ok, id.gnss_expected_cfg_id);

      const bool local_recovery_capable =
          g_imu.isReady() && g_bmp.isReady() && !g_recovery.isLockedOut();

      core::LocalEvalContext eval_ctx;
      eval_ctx.now_ms = eval_now_ms;
      eval_ctx.local_fc_id = core::FcId::kBackup;
      eval_ctx.local_state = g_fsm.state();
      eval_ctx.local_config_valid = true;
      eval_ctx.local_recovery_capable = local_recovery_capable;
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
      if (!g_sd_logger.isReady()) faults |= protocol::kV3FaultSd;
      if (!gnss_ok) faults |= protocol::kV3FaultGnss;
      if (peer_sum.peer_stale) faults |= protocol::kV3FaultPeerStale;
      if (peer_sum.mismatch_latched) faults |= protocol::kV3FaultCfgMismatchLatch;
      if (inhibit_fault) faults |= protocol::kV3FaultInhibitFault;
      if (g_brownout_fault) faults |= protocol::kV3FaultBrownout;
      if (imu_copy.accel_saturated || imu_copy.gyro_saturated) {
        faults |= protocol::kV3FaultSensorSaturated;
      }
      if (g_servo_stall_latched) {
        faults |= protocol::kV3FaultServoStall;
      }

      core::FlightInputs fin;
      fin.now_ms = eval_now_ms;
      fin.physical_safe_high = phys_safe_high;
      fin.arm_authorized = g_software_armed;
      fin.disarm_requested = !g_software_armed && (g_fsm.state() == core::FlightState::kArmed);
      fin.ground_test_active = g_ground_test_active;
      fin.fatal_fault = false;
      fin.acceleration_valid = accel_valid;
      fin.acceleration_magnitude_g = accel_mag_g;
      fin.altitude_valid = alt_est.altitude_valid;
      fin.altitude_m = alt_est.altitude_m;
      fin.vertical_speed_valid = alt_est.vertical_speed_valid;
      fin.vertical_speed_mps = alt_est.vertical_speed_mps;
      fin.water_detected = false;

      const core::FlightEvents fev = g_fsm.update(fin);
      cur_state = g_fsm.state();

      // 2026-12-30 decision (avionics#25): tear down ESP-NOW on LAUNCH_CONFIRMED (lock-free).
      if (core::FlightStateMachine::shouldStopMaintenance(g_fsm.liftoffConfirmed(), espnow_active)) {
        g_espnow.requestHardDisable();
        // Keep the inhibit until Core 0 acknowledges shutdown.
      }
      if (fev.state_changed) {
        g_sd_flush_req.store(true);
        if (cur_state == core::FlightState::kArmed && prev_state != core::FlightState::kArmed) {
          g_attest.lockForArmed();
          recordEvent(1);
        }
        if (prev_state == core::FlightState::kTest && cur_state != core::FlightState::kTest) {
          g_ground_test_active = false;
          g_recovery.reset();
        }
        prev_state = cur_state;
      }
      if (fev.liftoff_detected) {
        recordEvent(2);
      }
      if (fev.drogue_request) {
        recordEvent(auth == core::AuthorityState::kBackupTakeover ? 5 : 3);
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
          (g_attest.gnssQualFlags() & protocol::kV3GnssQualBackupQualified) != 0;
      ilock.espnow_disabled = !espnow_active;
      ilock.fresh_auth_required = g_attest.freshAuthRequired();
      ilock.fatal_fault = false;
      ilock.channel_locked_out = g_recovery.isLockedOut();
      ilock.battery_ready = true;
      ilock.has_recovery_authority =
          (cur_state == core::FlightState::kTest) ||
          (eval_ctx.local_config_valid && local_recovery_capable);
      ilock.liftoff_confirmed = g_fsm.liftoffConfirmed();
      ilock.allow_autonomous_inflight_recovery = g_fsm.isInFlight();

      const bool already_executed = g_recovery.commandExecuted();
      rec_out = g_recovery.update(eval_now_ms, ilock, fev.drogue_request || test_actuate_req);
      if (rec_out.stall_cutoff_triggered) {
        g_servo_stall_latched = true;
        faults |= protocol::kV3FaultServoStall;
      }

      core::AltitudeEstimate alt_agl = alt_est;
      if (alt_est.altitude_valid && g_fsm.altitudeZeroValid()) {
        alt_agl.altitude_m = alt_est.altitude_m - g_fsm.altitudeZeroM();
      } else {
        alt_agl.altitude_valid = false;
      }

      core::TelemetryV3Sample snap;
      snap.fc_id = core::FcId::kBackup;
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
      snap.main_ch_state = core::ChannelState::kInhibited;
      snap.local_inhibit_bits = rec_out.inhibit_bits;
      snap.fault_flags = faults;
      snap.last_event_code = g_last_event_code;
      snap.last_event_seq = g_last_event_seq;
      snap.espnow_active = espnow_active;
      snap.gnss_locked = g_attest.isGnssLocked();
      snap.recovery_capable = local_recovery_capable;
      snap.imu = imu_copy;
      snap.baro = baro_s;
      snap.gnss = gnss_copy;
      snap.altitude = alt_agl;
      snap.attitude = att_copy;
      snap.peer = peer_sum;  // Symmetric: Backup SD logs Main's summary here.

      TelemetryFrameBlob blob;
      if (g_v3_builder.encodeNext(snap, blob.bytes, sizeof(blob.bytes))) {
        portENTER_CRITICAL(&g_data_mux);
        g_latest_frame = blob;
        g_have_latest_frame = true;
        g_cached_state = cur_state;
        g_cached_fault_flags = faults;
        g_cached_inhibit_bits = rec_out.inhibit_bits;
        g_cached_gnss_qual_flags = snap.gnss_qual_flags;
        portEXIT_CRITICAL(&g_data_mux);
        g_cached_liftoff_confirmed.store(g_fsm.liftoffConfirmed(), std::memory_order_release);

        if (xQueueSend(g_sd_queue, &blob, 0) != pdTRUE) {
          g_sd_drop_count++;
        }
      }

      core::PeerStatusData self_peer;
      self_peer.fc_id = core::FcId::kBackup;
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
      self_peer.recovery_capable = local_recovery_capable;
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
          cp.takeover_latched = g_peer_eval.takeoverLatched();
          g_checkpoint.saveRtcOnly(cp);
          g_nvs_flush_req.store(true, std::memory_order_release);
        } else if (cur_state == core::FlightState::kSafe ||
                   cur_state == core::FlightState::kLanded) {
          g_checkpoint.clear();
        }
      }

      xSemaphoreGive(g_state_mutex);
    }

    g_servo.apply(rec_out);
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(kControlPeriodMs));
  }
}

void gnssTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_ms = millis();
    g_gnss.poll(now_ms);

    core::GnssSample sample;
    (void)g_gnss.latestSample(now_ms, &sample);
    uint32_t utc = 0;
    const bool utc_ok = g_gnss.latestUtc(&utc);
    const bool qualified = g_gnss.streamQualified(now_ms);

    portENTER_CRITICAL(&g_data_mux);
    g_latest_gnss = sample;
    g_gnss_stream_ok = qualified;
    if (utc_ok) {
      g_latest_utc_s = utc;
      g_latest_utc_valid = true;
    }
    portEXIT_CRITICAL(&g_data_mux);

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void peerUartTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  uint32_t last_hb_ms = 0;
  uint8_t last_backup_nonce[8] = {0};

  for (;;) {
    esp_task_wdt_reset();
    const uint32_t now_ms = millis();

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

    for (int i = 0; i < 8; ++i) {
      const comms::BackupPeerRxEvent ev = g_peer_uart.poll(now_ms);
      if (ev.type == comms::BackupPeerRxType::kNone) {
        break;
      }
      if (ev.type == comms::BackupPeerRxType::kHeartbeat) {
        if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
          g_peer_eval.onPeerFrame(ev.heartbeat);
          const bool main_gnss_ok =
              (ev.heartbeat.gnss_qual_flags & protocol::kV3GnssQualMainQualified) != 0;
          g_attest.setMainGnssQualified(main_gnss_ok, ev.heartbeat.gnss_expected_cfg_id);
          xSemaphoreGive(g_state_mutex);
        }
      } else if (ev.type == comms::BackupPeerRxType::kChallengeRelay) {
        esp_fill_random(last_backup_nonce, sizeof(last_backup_nonce));
        if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
          protocol::ChallengeRespV3 dummy;
          (void)g_challenge.issueChallengeWithCounter(now_ms,
                                                      ev.session_id,
                                                      ev.session_counter,
                                                      ev.challenge_req.source_id,
                                                      ev.challenge_req.cmd_code,
                                                      ev.main_nonce,
                                                      last_backup_nonce,
                                                      10000,
                                                      &dummy);
          xSemaphoreGive(g_state_mutex);
        }
        (void)g_peer_uart.sendChallengeNonceAck(ev.session_id, last_backup_nonce);
      } else if (ev.type == comms::BackupPeerRxType::kSignedCmdRelay) {
        const auto code = static_cast<protocol::CmdV3CmdCode>(ev.signed_cmd.cmd_code);

        // Fail-closed: default reject until mutex acquired and all checks pass.
        uint16_t reject = protocol::kCmdV3RejectPeerTimeout;
        core::FlightState cur_state = core::FlightState::kSafe;
        if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(15)) == pdTRUE) {
          // Independent full HMAC-SHA256 MAC64, session, TTL, and one-time counter verification.
          reject = g_challenge.verifyAndConsume(now_ms, ev.signed_cmd);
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
              core::CommandRouter::checkPermission(ev.signed_cmd, rctx);
          reject |= route.reject_bits;

          if (code == protocol::CmdV3CmdCode::kArmRequest) {
            const auto id = board::missionIdentity();
            core::LocalEvalContext eval_ctx;
            eval_ctx.now_ms = now_ms;
            eval_ctx.local_fc_id = core::FcId::kBackup;
            eval_ctx.local_state = cur_state;
            eval_ctx.local_config_valid = g_imu.isReady() && g_bmp.isReady();
            eval_ctx.local_recovery_capable =
                g_imu.isReady() && g_bmp.isReady() && !g_recovery.isLockedOut();
            eval_ctx.local_cfg_rev = id.mission_cfg_rev;
            eval_ctx.local_manifest_hash32 = id.manifest_hash32;
            eval_ctx.local_gnss_expected_cfg_id = id.gnss_expected_cfg_id;
            const core::EvaluatedPeerSummary peer_sum = g_peer_eval.evaluate(eval_ctx);
            core::PreArmGateInputs pin;
            pin.main_battery_ready = peer_sum.fresh &&
                (peer_sum.inhibit_bits & protocol::kV3InhibitBatteryNotReady) == 0u;
            pin.main_physical_safe_high =
                peer_sum.fresh &&
                ((peer_sum.inhibit_bits & protocol::kV3InhibitPhysicalSafeAsserted) == 0);
            pin.backup_physical_safe_high = readPhysicalSafeHigh();
            pin.main_config_valid = peer_sum.fresh && peer_sum.cfg_match;
            pin.backup_config_valid = eval_ctx.local_config_valid;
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
          } else if (code == protocol::CmdV3CmdCode::kGroundTestEnter) {
#if !defined(BUILD_SAFETY_GROUND_TEST)
            reject |= protocol::kCmdV3RejectSafetyBuildLocked;
#endif
          }

          // Two-phase commit: DO NOT apply ARM/DISARM/TEST until Main sends kCommandCommit.
          if (reject == 0 &&
              (code == protocol::CmdV3CmdCode::kArmRequest ||
               code == protocol::CmdV3CmdCode::kDisarmRequest ||
               code == protocol::CmdV3CmdCode::kGroundTestEnter ||
               code == protocol::CmdV3CmdCode::kGroundTestActuate ||
               code == protocol::CmdV3CmdCode::kGroundTestExit)) {
            g_two_phase.stageApproved(ev.session_id, ev.signed_cmd.cmd_code, now_ms);
          }
          cur_state = g_fsm.state();
          xSemaphoreGive(g_state_mutex);
        } else {
          reject |= protocol::kCmdV3RejectPeerTimeout;
        }

        const uint8_t status = static_cast<uint8_t>(
            reject == 0 ? protocol::CmdV3AckStatus::kAccepted
                        : protocol::CmdV3AckStatus::kRejected);
        (void)g_peer_uart.sendCommandDecisionAck(ev.session_id,
                                                 status,
                                                 reject,
                                                 static_cast<uint8_t>(cur_state));
      } else if (ev.type == comms::BackupPeerRxType::kCommandCommit) {
        if (xSemaphoreTake(g_state_mutex, pdMS_TO_TICKS(15)) == pdTRUE) {
          if (g_two_phase.consumeCommit(ev.session_id, ev.cmd_code, now_ms)) {
            const auto code = static_cast<protocol::CmdV3CmdCode>(ev.cmd_code);
            if (code == protocol::CmdV3CmdCode::kArmRequest) {
              if (readPhysicalSafeHigh()) {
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
              if (g_ground_test_active) {
                g_ground_test_actuate_req.store(true);
              }
#endif
            } else if (code == protocol::CmdV3CmdCode::kGroundTestExit) {
              g_ground_test_active = false;
              g_ground_test_actuate_req.store(false);
              g_recovery.reset();
            }
          }
          xSemaphoreGive(g_state_mutex);
        }
      }
    }

    g_two_phase.pollTimeout(now_ms);

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void usbServiceTask(void *arg) {
  (void)arg;
  uint32_t last_mirror_ms = 0;
  for (;;) {
    const uint32_t now_ms = millis();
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
    snap.fc_id = static_cast<uint8_t>(core::FcId::kBackup);
    snap.flight_state = static_cast<uint8_t>(st);
    snap.fault_flags = g_cached_fault_flags;
    snap.inhibit_bits = g_cached_inhibit_bits;
    snap.gnss_qual_flags = g_cached_gnss_qual_flags;
    snap.uptime_ms = millis();
    portEXIT_CRITICAL(&g_data_mux);

    const bool liftoff_conf = g_cached_liftoff_confirmed.load(std::memory_order_acquire);
    if (core::FlightStateMachine::shouldStopMaintenance(liftoff_conf, g_espnow.isActive())) {
      g_espnow.hardDisable();
    } else if (g_espnow.isActive()) {
      g_espnow.updateSnapshot(snap);
      g_espnow.poll();
    }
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
  g_servo.init();
  pinMode(board::kPinBackupSafe, INPUT_PULLUP);
  pinMode(board::kPinIcmInt1B, INPUT);

  g_usb.begin(board::kUsbSerialBaud);
  esp_task_wdt_init(kWdtTimeoutSec, true);

  g_i2c_b_mutex = xSemaphoreCreateMutex();
  g_state_mutex = xSemaphoreCreateMutex();
  g_sd_queue = xQueueCreate(kSdQueueDepth, sizeof(TelemetryFrameBlob));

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

  Wire.begin(board::kPinI2cBSda, board::kPinI2cBScl, board::kI2cBClockPrimaryHz);
  Wire.setTimeOut(board::kI2cTimeoutMs);
  if (!g_imu.begin()) {
    Wire.setClock(board::kI2cBClockFallbackHz);
    (void)g_imu.begin();
  }
  (void)g_bmp.begin();

  g_gnss.begin(board::kPinGnssRx, board::kGnssBaudDefault);
  g_peer_uart.begin(board::kPinPeerRx, board::kPinPeerTx, board::kPeerUartBaud);
  (void)g_sd_logger.begin(board::kPinSdSck, board::kPinSdMiso, board::kPinSdMosi, board::kPinSdCs);

  if (!g_fsm.liftoffConfirmed() && g_fsm.state() < core::FlightState::kAscent) {
    (void)g_espnow.begin();
  }

  // Core 1: deterministic flight control & 6-axis AHRS.
  xTaskCreatePinnedToCore(imuAhrsTask, "ImuAhrs", 6144, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(flightControlTask, "FlightCtrl", 8192, nullptr, 4, nullptr, 1);

  // Core 0: RX-only GNSS, crossed Peer UART, USB mirror, ESP-NOW maint, SD logger.
  xTaskCreatePinnedToCore(gnssTask, "GnssTask", 4096, nullptr, 3, nullptr, 0);
  xTaskCreatePinnedToCore(peerUartTask, "PeerUart", 4096, nullptr, 4, nullptr, 0);
  xTaskCreatePinnedToCore(usbServiceTask, "UsbService", 6144, nullptr, 2, nullptr, 0);
  xTaskCreatePinnedToCore(espNowMaintTask, "EspNowMaint", 4096, nullptr, 1, nullptr, 0);
  xTaskCreatePinnedToCore(sdLoggerTask, "SdLogger", 8192, nullptr, 2, nullptr, 0);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
