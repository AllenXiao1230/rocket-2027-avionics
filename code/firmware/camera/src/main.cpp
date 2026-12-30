#include "avi_writer.h"
#include "camera_pins.h"
#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"

#include <Arduino.h>
#include <FS.h>
#include <SD_MMC.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Standalone flight recorder + UART monitor endpoint for OV5640/ESP32-CAM.
//
// Auto-starts segmented MJPEG-AVI recording to microSD (1-bit SD_MMC) on boot.
// Segments rotate and finalize cleanly every kSegmentDurationMs or
// kSegmentMaxFrames so power loss or splashdown never corrupts prior clips.
//
// UART protocol, host -> camera:
//   STATUS
//   CAPTURE
//   BURST START <interval_ms>
//   BURST STOP
//   REC START
//   REC STOP
//   REC ROTATE
//
// UART protocol, camera -> host:
//   CAM_STATUS {...json...}
//   CAM_FRAME <jpeg_len> <frame_count> <capture_ms>
//   <raw jpeg bytes>
//   CAM_FRAME_END
//   CAM_ERROR <message>

namespace {

constexpr uint32_t kUartBaud = 921600;
constexpr uint32_t kWatchdogTimeoutSec = 10;

// Target ~10 fps VGA MJPEG (~300 KB/s, ~1.0 GB/h -> 5 h fits easily on 32 GB).
constexpr uint32_t kRecordFrameIntervalMs = 100;
constexpr uint32_t kRecordTargetFps = 10;
constexpr uint32_t kSegmentDurationMs = 60000;
constexpr uint32_t kSegmentMaxFrames = 600;
constexpr uint32_t kFlushEveryFrames = 10;
constexpr uint32_t kSdRetryIntervalMs = 3000;
constexpr uint8_t kMaxConsecutiveWriteErrors = 5;

// Debounced GPIO13 flight-event sync pulse widths (from Main MCP23017 CAM_1/CAM_2).
constexpr int kSyncPulsePin = 13;
constexpr uint32_t kSyncGlitchMinMs = 20;
constexpr int64_t kSyncGlitchMinUs = 20000;
constexpr size_t kSyncRingCapacity = 8;
constexpr uint32_t kSyncArmMinMs = 60;
constexpr uint32_t kSyncArmMaxMs = 175;       // Nominal 100 ms -> EVENT_ARM
constexpr uint32_t kSyncLiftoffMaxMs = 375;   // Nominal 250 ms -> EVENT_LIFTOFF
constexpr uint32_t kSyncDrogueMaxMs = 700;    // Nominal 500 ms -> EVENT_APOGEE_DROGUE

struct FrameIndexItem {
  uint32_t movi_rel_offset;
  uint32_t jpeg_len;
};

// Static index buffer in DRAM/PSRAM-safe fixed storage (600 * 8 B = 4.8 KB).
FrameIndexItem segmentIndex[kSegmentMaxFrames];

uint32_t frameWidth = 640;
uint32_t frameHeight = 480;

// SD / recording state
bool sdReady = false;
bool autoRecordEnabled = true;
bool recordingActive = false;
uint32_t lastSdRetryMs = 0;
uint32_t lastRecordFrameMs = 0;
uint32_t sessionNumber = 0;
uint32_t segmentNumber = 0;
uint32_t segmentStartMs = 0;
uint32_t segmentFrameCount = 0;
uint32_t segmentMoviBytes = 0;
uint32_t segmentMaxFrameBytes = 0;
uint32_t totalRecordedFrames = 0;
uint32_t totalSegmentsCompleted = 0;
uint32_t sdWriteErrors = 0;
uint8_t consecutiveWriteErrors = 0;
uint32_t syncEventsCount = 0;
const char *lastSyncEvent = "NONE";
struct SyncPulseEvent {
  uint32_t width_ms;
  uint32_t rise_ms;
};

portMUX_TYPE g_sync_mux = portMUX_INITIALIZER_UNLOCKED;
volatile bool g_isr_pulse_high = false;
volatile int64_t g_isr_pulse_start_us = 0;
volatile uint32_t g_isr_pulse_rise_ms = 0;
SyncPulseEvent g_sync_ring[kSyncRingCapacity];
volatile uint8_t g_sync_head = 0;
volatile uint8_t g_sync_tail = 0;

void IRAM_ATTR onSyncPulseEdge() {
  const int64_t now_us = esp_timer_get_time();
  const uint32_t now_ms = static_cast<uint32_t>(now_us / 1000LL);
  const bool high = (gpio_get_level(static_cast<gpio_num_t>(kSyncPulsePin)) != 0);
  portENTER_CRITICAL_ISR(&g_sync_mux);
  if (high && !g_isr_pulse_high) {
    g_isr_pulse_high = true;
    g_isr_pulse_start_us = now_us;
    g_isr_pulse_rise_ms = now_ms;
  } else if (!high && g_isr_pulse_high) {
    g_isr_pulse_high = false;
    const int64_t width_us = now_us - g_isr_pulse_start_us;
    if (width_us >= kSyncGlitchMinUs) {
      const uint8_t next = static_cast<uint8_t>((g_sync_head + 1U) % kSyncRingCapacity);
      if (next != g_sync_tail) {
        g_sync_ring[g_sync_head].width_ms = static_cast<uint32_t>(width_us / 1000LL);
        g_sync_ring[g_sync_head].rise_ms = g_isr_pulse_rise_ms;
        g_sync_head = next;
      }
    }
  }
  portEXIT_CRITICAL_ISR(&g_sync_mux);
}
char sessionDir[32] = {0};
File segmentFile;
File indexCsvFile;

// UART monitor state (backward compatible)
bool burstEnabled = false;
uint32_t burstIntervalMs = 1000;
uint32_t lastBurstMs = 0;
uint32_t framesCaptured = 0;
uint32_t captureFailures = 0;
uint32_t lastCaptureMs = 0;
uint32_t lastFrameBytes = 0;
char commandBuffer[96] = {0};
size_t commandLen = 0;

void formatJsonStatus(char *buf, size_t cap) {
  if (buf == nullptr || cap == 0) {
    return;
  }
  snprintf(
      buf,
      cap,
      "{\"burst\":%s,\"interval_ms\":%lu,\"frames\":%lu,\"failures\":%lu,"
      "\"last_capture_ms\":%lu,\"last_frame_bytes\":%lu,\"sd_ready\":%s,"
      "\"recording\":%s,\"auto_record\":%s,\"session\":%lu,\"segment\":%lu,"
      "\"rec_frames\":%lu,\"segments_done\":%lu,\"sd_errors\":%lu,"
      "\"sync_events\":%lu,\"last_event\":\"%s\",\"uptime_ms\":%lu,"
      "\"free_heap\":%lu,\"psram\":%s}",
      burstEnabled ? "true" : "false",
      static_cast<unsigned long>(burstIntervalMs),
      static_cast<unsigned long>(framesCaptured),
      static_cast<unsigned long>(captureFailures),
      static_cast<unsigned long>(lastCaptureMs),
      static_cast<unsigned long>(lastFrameBytes),
      sdReady ? "true" : "false",
      recordingActive ? "true" : "false",
      autoRecordEnabled ? "true" : "false",
      static_cast<unsigned long>(sessionNumber),
      static_cast<unsigned long>(segmentNumber),
      static_cast<unsigned long>(totalRecordedFrames),
      static_cast<unsigned long>(totalSegmentsCompleted),
      static_cast<unsigned long>(sdWriteErrors),
      static_cast<unsigned long>(syncEventsCount),
      lastSyncEvent,
      static_cast<unsigned long>(millis()),
      static_cast<unsigned long>(ESP.getFreeHeap()),
      psramFound() ? "true" : "false");
}

void sendStatus() {
  char json[384];
  formatJsonStatus(json, sizeof(json));
  Serial.print("CAM_STATUS ");
  Serial.println(json);
}

void closeSegment(bool writeIndex) {
  if (!segmentFile) {
    recordingActive = false;
    return;
  }

  bool finalizeOk = true;
  const uint32_t elapsedMs = millis() - segmentStartMs;
  uint32_t actualFps = kRecordTargetFps;
  if (segmentFrameCount > 0 && elapsedMs >= 1000) {
    const uint32_t computed = (segmentFrameCount * 1000U + elapsedMs / 2U) / elapsedMs;
    actualFps = constrain(computed, 1U, 30U);
  }

  uint32_t idx1Bytes = 0;
  if (writeIndex && segmentFrameCount > 0) {
    idx1Bytes = segmentFrameCount * rocket::camera::kAviIndexEntrySize;
    uint8_t idxHeader[8];
    rocket::camera::writeFourCc(idxHeader, "idx1");
    rocket::camera::writeLe32(idxHeader + 4, idx1Bytes);
    if (segmentFile.write(idxHeader, sizeof(idxHeader)) != sizeof(idxHeader)) {
      finalizeOk = false;
    } else {
      uint8_t entry[rocket::camera::kAviIndexEntrySize];
      for (uint32_t i = 0; i < segmentFrameCount; ++i) {
        rocket::camera::buildIndexEntry(
            entry, segmentIndex[i].movi_rel_offset, segmentIndex[i].jpeg_len);
        if (segmentFile.write(entry, sizeof(entry)) != sizeof(entry)) {
          finalizeOk = false;
          break;
        }
      }
    }
  }

  rocket::camera::AviHeaderParams params;
  params.width = frameWidth;
  params.height = frameHeight;
  params.fps = actualFps;
  params.total_frames = segmentFrameCount;
  params.movi_data_bytes = segmentMoviBytes;
  params.max_frame_bytes = segmentMaxFrameBytes;
  params.idx1_bytes = finalizeOk ? idx1Bytes : 0U;
  params.has_index = finalizeOk && writeIndex && segmentFrameCount > 0;

  uint8_t header[rocket::camera::kAviHeaderSize];
  rocket::camera::buildAviHeader(header, params);
  if (!segmentFile.seek(0) || segmentFile.write(header, sizeof(header)) != sizeof(header)) {
    finalizeOk = false;
  }
  segmentFile.flush();
  segmentFile.close();

  if (indexCsvFile) {
    indexCsvFile.flush();
  }

  if (segmentFrameCount > 0 && finalizeOk) {
    totalSegmentsCompleted++;
  }
  recordingActive = false;
  segmentFrameCount = 0;
  segmentMoviBytes = 0;
  segmentMaxFrameBytes = 0;
}

void teardownSd() {
  closeSegment(false);
  if (indexCsvFile) {
    indexCsvFile.close();
  }
  SD_MMC.end();
  sdReady = false;
  recordingActive = false;
}

bool createSessionDirectory() {
  for (uint32_t candidate = 1; candidate <= 9999; ++candidate) {
    esp_task_wdt_reset();
    snprintf(sessionDir, sizeof(sessionDir), "/flight_%04u",
             static_cast<unsigned>(candidate));
    if (!SD_MMC.exists(sessionDir)) {
      if (SD_MMC.mkdir(sessionDir)) {
        sessionNumber = candidate;
        segmentNumber = 0;
        char csvPath[48];
        snprintf(csvPath, sizeof(csvPath), "%s/index.csv", sessionDir);
        indexCsvFile = SD_MMC.open(csvPath, FILE_WRITE);
        if (indexCsvFile) {
          indexCsvFile.println("segment,frame,uptime_ms,jpeg_bytes,event");
          indexCsvFile.flush();
        }
        return true;
      }
      return false;
    }
  }
  return false;
}

bool initSdCard() {
  // 1-bit SD_MMC mode avoids GPIO4 flash LED and is standard on AI-Thinker.
  if (!SD_MMC.begin("/sdcard", true)) {
    sdReady = false;
    return false;
  }

  const uint8_t cardType = SD_MMC.cardType();
  if (cardType == CARD_NONE) {
    SD_MMC.end();
    sdReady = false;
    return false;
  }

  if (!createSessionDirectory()) {
    SD_MMC.end();
    sdReady = false;
    return false;
  }

  sdReady = true;
  consecutiveWriteErrors = 0;
  return true;
}

bool openNextSegment(uint32_t nowMs) {
  if (!sdReady) {
    return false;
  }
  closeSegment(true);

  segmentNumber++;
  char path[64];
  snprintf(path, sizeof(path), "%s/seg_%04u.avi", sessionDir,
           static_cast<unsigned>(segmentNumber));
  segmentFile = SD_MMC.open(path, FILE_WRITE);
  if (!segmentFile) {
    sdWriteErrors++;
    consecutiveWriteErrors++;
    Serial.println("CAM_ERROR sd_open_segment_failed");
    if (consecutiveWriteErrors >= kMaxConsecutiveWriteErrors) {
      teardownSd();
      lastSdRetryMs = nowMs;
    }
    return false;
  }

  rocket::camera::AviHeaderParams placeholder;
  placeholder.width = frameWidth;
  placeholder.height = frameHeight;
  placeholder.fps = kRecordTargetFps;
  uint8_t header[rocket::camera::kAviHeaderSize];
  rocket::camera::buildAviHeader(header, placeholder);

  if (segmentFile.write(header, sizeof(header)) != sizeof(header)) {
    segmentFile.close();
    sdWriteErrors++;
    consecutiveWriteErrors++;
    Serial.println("CAM_ERROR sd_header_write_failed");
    if (consecutiveWriteErrors >= kMaxConsecutiveWriteErrors) {
      teardownSd();
      lastSdRetryMs = nowMs;
    }
    return false;
  }
  segmentFile.flush();

  segmentStartMs = nowMs;
  segmentFrameCount = 0;
  segmentMoviBytes = 0;
  segmentMaxFrameBytes = 0;
  recordingActive = true;
  consecutiveWriteErrors = 0;
  return true;
}

bool appendFrameToSegment(const camera_fb_t *fb, uint32_t nowMs) {
  if (!sdReady || !fb || fb->len == 0) {
    return false;
  }
  if (!recordingActive && !openNextSegment(nowMs)) {
    return false;
  }

  const uint32_t jpegLen = static_cast<uint32_t>(fb->len);
  const uint32_t padByte = jpegLen & 1U;
  const uint32_t moviRelOffset = 4U + segmentMoviBytes;

  uint8_t chunkHeader[rocket::camera::kAviChunkHeaderSize];
  rocket::camera::buildVideoChunkHeader(chunkHeader, jpegLen);

  bool ok = (segmentFile.write(chunkHeader, sizeof(chunkHeader)) == sizeof(chunkHeader)) &&
            (segmentFile.write(fb->buf, jpegLen) == jpegLen);
  if (ok && padByte != 0) {
    const uint8_t zero = 0;
    ok = (segmentFile.write(&zero, 1) == 1);
  }

  if (!ok) {
    sdWriteErrors++;
    consecutiveWriteErrors++;
    Serial.println("CAM_ERROR sd_frame_write_failed");
    if (consecutiveWriteErrors >= kMaxConsecutiveWriteErrors) {
      teardownSd();
      lastSdRetryMs = nowMs;
    }
    return false;
  }

  consecutiveWriteErrors = 0;
  if (segmentFrameCount < kSegmentMaxFrames) {
    segmentIndex[segmentFrameCount].movi_rel_offset = moviRelOffset;
    segmentIndex[segmentFrameCount].jpeg_len = jpegLen;
  }
  segmentFrameCount++;
  segmentMoviBytes += rocket::camera::kAviChunkHeaderSize + jpegLen + padByte;
  if (jpegLen > segmentMaxFrameBytes) {
    segmentMaxFrameBytes = jpegLen;
  }
  totalRecordedFrames++;

  if (indexCsvFile) {
    indexCsvFile.printf("%u,%u,%u,%u,\n",
                        static_cast<unsigned>(segmentNumber),
                        static_cast<unsigned>(segmentFrameCount),
                        static_cast<unsigned>(nowMs),
                        static_cast<unsigned>(jpegLen));
  }

  if ((segmentFrameCount % kFlushEveryFrames) == 0) {
    segmentFile.flush();
    if (indexCsvFile) {
      indexCsvFile.flush();
    }
  }

  if (segmentFrameCount >= kSegmentMaxFrames ||
      (nowMs - segmentStartMs) >= kSegmentDurationMs) {
    openNextSegment(nowMs);
  }
  return true;
}

bool captureFrameForUart() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (fb == nullptr) {
    captureFailures++;
    Serial.println("CAM_ERROR capture_failed");
    sendStatus();
    return false;
  }

  const uint32_t nowMs = millis();
  lastFrameBytes = fb->len;
  lastCaptureMs = nowMs;
  framesCaptured++;

  if (autoRecordEnabled && sdReady) {
    appendFrameToSegment(fb, nowMs);
  }

  Serial.printf("CAM_FRAME %u %u %u\n",
                static_cast<unsigned>(fb->len),
                static_cast<unsigned>(framesCaptured),
                static_cast<unsigned>(lastCaptureMs));
  Serial.write(fb->buf, fb->len);
  Serial.print("\nCAM_FRAME_END\n");
  Serial.flush();

  esp_camera_fb_return(fb);
  sendStatus();
  return true;
}

void recordOneFrame(uint32_t nowMs) {
  camera_fb_t *fb = esp_camera_fb_get();
  if (fb == nullptr) {
    captureFailures++;
    return;
  }

  lastFrameBytes = fb->len;
  lastCaptureMs = nowMs;
  framesCaptured++;

  appendFrameToSegment(fb, nowMs);
  esp_camera_fb_return(fb);
}

void handleCommand(char *command) {
  if (command == nullptr) {
    return;
  }
  while (*command != '\0' && isspace(static_cast<unsigned char>(*command))) {
    command++;
  }
  size_t len = strlen(command);
  while (len > 0 && isspace(static_cast<unsigned char>(command[len - 1]))) {
    command[--len] = '\0';
  }
  if (len == 0) {
    return;
  }
  for (size_t i = 0; i < len; ++i) {
    command[i] = static_cast<char>(toupper(static_cast<unsigned char>(command[i])));
  }

  if (strcmp(command, "STATUS") == 0) {
    sendStatus();
    return;
  }

  if (strcmp(command, "CAPTURE") == 0) {
    captureFrameForUart();
    return;
  }

  if (strcmp(command, "BURST STOP") == 0) {
    burstEnabled = false;
    sendStatus();
    return;
  }

  if (strncmp(command, "BURST START", 11) == 0) {
    const char *lastSpace = strrchr(command, ' ');
    if (lastSpace != nullptr && lastSpace[1] != '\0') {
      const unsigned long requested = strtoul(lastSpace + 1, nullptr, 10);
      if (requested > 0) {
        burstIntervalMs = constrain(requested, 500UL, 60000UL);
      }
    }
    burstEnabled = true;
    lastBurstMs = 0;
    sendStatus();
    return;
  }

  if (strcmp(command, "REC START") == 0) {
    autoRecordEnabled = true;
    if (!sdReady) {
      initSdCard();
    }
    if (sdReady && !recordingActive) {
      openNextSegment(millis());
    }
    sendStatus();
    return;
  }

  if (strcmp(command, "REC STOP") == 0) {
    autoRecordEnabled = false;
    closeSegment(true);
    sendStatus();
    return;
  }

  if (strcmp(command, "REC ROTATE") == 0) {
    if (sdReady && autoRecordEnabled) {
      openNextSegment(millis());
    }
    sendStatus();
    return;
  }

  Serial.print("CAM_ERROR unknown_command ");
  Serial.println(command);
}

void pollSerialCommands() {
  while (Serial.available() > 0) {
    const char ch = static_cast<char>(Serial.read());
    if (ch == '\n' || ch == '\r') {
      if (commandLen > 0) {
        commandBuffer[commandLen] = '\0';
        handleCommand(commandBuffer);
        commandLen = 0;
        commandBuffer[0] = '\0';
      }
      continue;
    }

    if (commandLen < sizeof(commandBuffer) - 1) {
      commandBuffer[commandLen++] = ch;
    } else {
      commandLen = 0;
      commandBuffer[0] = '\0';
      Serial.println("CAM_ERROR command_too_long");
    }
  }
}

void pollSyncPulse(uint32_t nowMs) {
  while (true) {
    bool ready = false;
    SyncPulseEvent ev{0, 0};
    portENTER_CRITICAL(&g_sync_mux);
    if (g_sync_tail != g_sync_head) {
      ev = g_sync_ring[g_sync_tail];
      g_sync_tail = static_cast<uint8_t>((g_sync_tail + 1U) % kSyncRingCapacity);
      ready = true;
    }
    portEXIT_CRITICAL(&g_sync_mux);

    if (!ready) {
      break;
    }
    if (ev.width_ms < kSyncGlitchMinMs) {
      continue;
    }
    const char *eventName = nullptr;
    if (ev.width_ms >= kSyncArmMinMs && ev.width_ms <= kSyncArmMaxMs) {
      eventName = "EVENT_ARM";
    } else if (ev.width_ms > kSyncArmMaxMs && ev.width_ms <= kSyncLiftoffMaxMs) {
      eventName = "EVENT_LIFTOFF";
    } else if (ev.width_ms > kSyncLiftoffMaxMs && ev.width_ms <= kSyncDrogueMaxMs) {
      eventName = "EVENT_APOGEE_DROGUE";
    }
    if (eventName != nullptr) {
      syncEventsCount++;
      lastSyncEvent = eventName;
      if (sdReady && autoRecordEnabled) {
        openNextSegment(nowMs);
        if (indexCsvFile) {
          indexCsvFile.printf("%u,0,%u,0,%s\n",
                              static_cast<unsigned>(segmentNumber),
                              static_cast<unsigned>(ev.rise_ms),
                              eventName);
          indexCsvFile.flush();
        }
      }
      sendStatus();
    }
  }
}

void setupCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode = psramFound() ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY;
  config.fb_location = psramFound() ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;

  if (psramFound()) {
    config.frame_size = FRAMESIZE_VGA;
    frameWidth = 640;
    frameHeight = 480;
    config.jpeg_quality = 14;
    config.fb_count = 2;
  } else {
    config.frame_size = FRAMESIZE_QVGA;
    frameWidth = 320;
    frameHeight = 240;
    config.jpeg_quality = 16;
    config.fb_count = 1;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("CAM_ERROR camera_init_failed 0x%x\n", err);
    delay(2000);
    ESP.restart();
  }

  sensor_t *sensor = esp_camera_sensor_get();
  if (sensor != nullptr && sensor->id.PID == OV5640_PID) {
    sensor->set_vflip(sensor, 1);
    sensor->set_brightness(sensor, 0);
    sensor->set_saturation(sensor, 0);
  }
}

}  // namespace

void setup() {
  Serial.begin(kUartBaud);
  Serial.setDebugOutput(false);
  delay(300);

  esp_task_wdt_init(kWatchdogTimeoutSec, true);
  esp_task_wdt_add(nullptr);

  pinMode(kSyncPulsePin, INPUT_PULLDOWN);
  attachInterrupt(digitalPinToInterrupt(kSyncPulsePin), onSyncPulseEdge, CHANGE);

  commandLen = 0;
  commandBuffer[0] = '\0';
  Serial.println("CAM_BOOT Rocket ESP32-CAM OV5640 SD+UART Recorder");
  setupCamera();

  lastSdRetryMs = millis();
  if (initSdCard() && autoRecordEnabled) {
    openNextSegment(millis());
  } else {
    Serial.println("CAM_ERROR sd_init_failed_retrying");
  }

  sendStatus();
}

void loop() {
  esp_task_wdt_reset();
  pollSerialCommands();

  const uint32_t now = millis();
  pollSyncPulse(now);

  if (autoRecordEnabled && !sdReady && (now - lastSdRetryMs) >= kSdRetryIntervalMs) {
    lastSdRetryMs = now;
    if (initSdCard()) {
      openNextSegment(now);
      sendStatus();
    }
  }

  bool didWork = false;
  if (burstEnabled) {
    if (lastBurstMs == 0 || (now - lastBurstMs) >= burstIntervalMs) {
      lastBurstMs = now;
      captureFrameForUart();
      didWork = true;
    }
  } else if (autoRecordEnabled && sdReady) {
    if (lastRecordFrameMs == 0) {
      lastRecordFrameMs = now;
      recordOneFrame(now);
      didWork = true;
    } else if (static_cast<uint32_t>(now - lastRecordFrameMs) >= kRecordFrameIntervalMs) {
      lastRecordFrameMs += kRecordFrameIntervalMs;
      if (static_cast<uint32_t>(now - lastRecordFrameMs) >= kRecordFrameIntervalMs) {
        lastRecordFrameMs = now;
      }
      recordOneFrame(now);
      didWork = true;
    }
  }
  if (!didWork) {
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
