#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <Wire.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <stdio.h>
#include <string.h>

#include "ads7253_adc.h"
#include "icm42688_trigger.h"
#include "internal_adc_fallback.h"
#include "payload_pins.h"
#include "payload_record.h"
#include "restart_log.h"

// Completely isolated POF fin-vibration payload firmware (ADR-0030).
// ZERO RF: Wi-Fi is never initialized, BLE is explicitly stopped on boot.
// Append-only CRC-32 self-verifying blocks + circular restart_log.bin.

namespace {

using namespace rocket::payload;

constexpr uint32_t kWdtTimeoutSec = 5;
constexpr uint32_t kSamplePeriodUs = 250;  // 4 kHz dual-channel synchronous
constexpr uint16_t kBlockSamples = 200;    // 50 ms per 4 kHz block (824 B)
constexpr size_t kBlockBufCap = kRecordHeaderLen + (kBlockSamples * kSamplePairBytes) + kRecordCrcLen;
constexpr size_t kBlockQueueDepth = 48;  // >= 40 pre-trigger blocks (8,000 / 200)

struct EncodedBlock {
  uint16_t len = 0;
  uint8_t bytes[kBlockBufCap];
};

SPIClass g_sd_spi(FSPI);
SPIClass g_adc_spi(HSPI);
#if defined(PAYLOAD_USE_INTERNAL_ADC) && (PAYLOAD_USE_INTERNAL_ADC == 1)
InternalAdcFallback g_adc(kPinInternalAdcMeas, kPinInternalAdcRef);
#else
Ads7253Adc g_adc(g_adc_spi, kPinAdcSck, kPinAdcMisoA, kPinAdcMosi, kPinAdcCs);
#endif
Icm42688TriggerDriver g_imu(Wire, kAddrIcm42688);

// Static 32 KB pre-trigger ring buffer (no PSRAM, no dynamic heap).
PreTriggerRingBuffer g_pretrigger;
DualRateRecorderCore g_recorder;
CircularRestartLog g_restart_log;

portMUX_TYPE g_rec_mux = portMUX_INITIALIZER_UNLOCKED;
QueueHandle_t g_block_queue = nullptr;

File g_log_file;
bool g_sd_ready = false;
uint32_t g_record_seq = 0;
uint32_t g_last_flush_ms = 0;
uint32_t g_sd_write_errors = 0;
uint32_t g_queue_drop_count = 0;

PofSamplePair g_batch_pairs[kBlockSamples];
uint16_t g_batch_count = 0;
uint64_t g_batch_ts_us = 0;

void updateRestartLogOnSd() {
  if (!g_sd_ready) {
    return;
  }
  uint8_t img[CircularRestartLog::kSerializedSize];
  File rf = SD.open("/restart_log.bin", FILE_READ);
  if (rf) {
    if (rf.read(img, sizeof(img)) == sizeof(img)) {
      (void)g_restart_log.deserialize(img, sizeof(img));
    }
    rf.close();
  }
  g_restart_log.append(static_cast<uint32_t>(esp_reset_reason()), 0, 0);
  if (g_restart_log.serialize(img, sizeof(img)) == sizeof(img)) {
    File wf = SD.open("/restart_log.bin", FILE_WRITE);
    if (wf) {
      (void)wf.write(img, sizeof(img));
      wf.flush();
      wf.close();
    }
  }
}

bool openAppendOnlyDataFile() {
  char path[24];
  for (uint32_t idx = 1; idx <= 9999; ++idx) {
    snprintf(path, sizeof(path), "/pof_%04u.bin", static_cast<unsigned>(idx));
    if (!SD.exists(path)) {
      g_log_file = SD.open(path, FILE_WRITE);
      return static_cast<bool>(g_log_file);
    }
  }
  return false;
}

void enqueueBlock(PayloadMode mode, const PofSamplePair *samples, uint16_t count, uint64_t ts_us) {
  if (count == 0 || g_block_queue == nullptr) {
    return;
  }
  EncodedBlock blk;
  const size_t n = encodePayloadRecord(++g_record_seq, ts_us, mode, 0,
                                       samples, count, blk.bytes, sizeof(blk.bytes));
  if (n > 0) {
    blk.len = static_cast<uint16_t>(n);
    if (xQueueSend(g_block_queue, &blk, 0) != pdTRUE) {
      g_queue_drop_count++;
    }
  }
}

void accelTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  TickType_t last_wake = xTaskGetTickCount();
  for (;;) {
    esp_task_wdt_reset();
    float mag_g = 0.0f;
    if (g_imu.readAccelMagG(&mag_g)) {
      portENTER_CRITICAL(&g_rec_mux);
      (void)g_recorder.updateAccel(millis(), mag_g);
      portEXIT_CRITICAL(&g_rec_mux);
    }
    vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(10));  // 100 Hz trigger monitor
  }
}

void sampleTask(void *arg) {
  (void)arg;
  esp_task_wdt_add(nullptr);
  uint64_t next_sample_us = esp_timer_get_time();

  for (;;) {
    esp_task_wdt_reset();
    const uint64_t now_us = static_cast<uint64_t>(esp_timer_get_time());
    if (now_us < next_sample_us) {
      const uint64_t wait_us = next_sample_us - now_us;
      if (wait_us > 1000) {
        vTaskDelay(pdMS_TO_TICKS(1));
      } else {
        delayMicroseconds(static_cast<uint32_t>(wait_us));
      }
      continue;
    }
    next_sample_us += kSamplePeriodUs;
    if (now_us > next_sample_us + (kSamplePeriodUs * 4)) {
      next_sample_us = now_us + kSamplePeriodUs;
    }

    PofSamplePair pair;
    if (!g_adc.readPair(&pair)) {
      continue;
    }

    RecorderState st;
    bool log_pad = false;
    portENTER_CRITICAL(&g_rec_mux);
    st = g_recorder.state();
    if (st == RecorderState::kPadStandby) {
      g_pretrigger.push(pair);
      log_pad = g_recorder.shouldLogPadSample();
    }
    portEXIT_CRITICAL(&g_rec_mux);

    if (st == RecorderState::kDumpingPreTrigger) {
      // Flush complete 2 s pre-trigger buffer chronologically with reconstructed timestamps.
      const size_t total_pre = g_pretrigger.count();
      uint64_t block_ts_us =
          (now_us > static_cast<uint64_t>(total_pre) * kSamplePeriodUs)
              ? (now_us - static_cast<uint64_t>(total_pre) * kSamplePeriodUs)
              : 0;
      PofSamplePair dump_buf[kBlockSamples];
      while (!g_pretrigger.empty()) {
        uint16_t n = 0;
        while (n < kBlockSamples && g_pretrigger.popOldest(&dump_buf[n])) {
          n++;
        }
        if (n > 0) {
          enqueueBlock(PayloadMode::kPreTrigger4kHz, dump_buf, n, block_ts_us);
          block_ts_us += static_cast<uint64_t>(n) * kSamplePeriodUs;
        }
      }
      portENTER_CRITICAL(&g_rec_mux);
      g_recorder.markPreTriggerDumpComplete();
      portEXIT_CRITICAL(&g_rec_mux);
      g_batch_count = 0;
      g_batch_ts_us = now_us;
      g_batch_pairs[g_batch_count++] = pair;
    } else if (st == RecorderState::kFlightCapture) {
      if (g_batch_count == 0) {
        g_batch_ts_us = now_us;
      }
      g_batch_pairs[g_batch_count++] = pair;
      if (g_batch_count >= kBlockSamples) {
        enqueueBlock(PayloadMode::kFlight4kHz, g_batch_pairs, g_batch_count, g_batch_ts_us);
        g_batch_count = 0;
      }
    } else if (log_pad) {
      if (g_batch_count == 0) {
        g_batch_ts_us = now_us;
      }
      g_batch_pairs[g_batch_count++] = pair;
      if (g_batch_count >= 25) {  // 500 ms pad block
        enqueueBlock(PayloadMode::kPad50Hz, g_batch_pairs, g_batch_count, g_batch_ts_us);
        g_batch_count = 0;
      }
    }
  }
}

void sdWriterTask(void *arg) {
  (void)arg;
  EncodedBlock blk;
  for (;;) {
    if (xQueueReceive(g_block_queue, &blk, pdMS_TO_TICKS(100)) == pdTRUE) {
      if (g_sd_ready && g_log_file) {
        if (g_log_file.write(blk.bytes, blk.len) != blk.len) {
          g_sd_write_errors++;
        }
        if (static_cast<uint32_t>(millis() - g_last_flush_ms) >= 250) {
          g_log_file.flush();
          g_last_flush_ms = millis();
        }
      }
    } else if (g_sd_ready && g_log_file &&
               static_cast<uint32_t>(millis() - g_last_flush_ms) >= 250) {
      g_log_file.flush();
      g_last_flush_ms = millis();
    }
  }
}

}  // namespace

void setup() {
  // Enforce complete RF isolation (ADR-0030).
  btStop();

  esp_task_wdt_init(kWdtTimeoutSec, true);
  g_block_queue = xQueueCreate(kBlockQueueDepth, sizeof(EncodedBlock));

  g_sd_spi.begin(kPinSdSck, kPinSdMiso, kPinSdMosi, kPinSdCs);
  g_sd_ready = SD.begin(kPinSdCs, g_sd_spi, 16000000);
  if (g_sd_ready) {
    updateRestartLogOnSd();
    if (!openAppendOnlyDataFile()) {
      g_sd_ready = false;
    }
  }
  g_last_flush_ms = millis();

  Wire.begin(kPinI2cSda, kPinI2cScl, 400000);
  (void)g_imu.begin();
  (void)g_adc.begin();

  xTaskCreatePinnedToCore(sampleTask, "PofSample", 6144, nullptr, 5, nullptr, 1);
  xTaskCreatePinnedToCore(accelTask, "PofAccel", 4096, nullptr, 3, nullptr, 1);
  xTaskCreatePinnedToCore(sdWriterTask, "PofSdWrite", 6144, nullptr, 2, nullptr, 0);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
