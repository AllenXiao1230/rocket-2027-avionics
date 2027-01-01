#include "comms/espnow_maint.h"

#include <CommandV3.h>
#include <TelemetryProtocol.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <string.h>

namespace rocket {
namespace comms {

namespace {

constexpr uint8_t kDiagReplyLen = 21;
constexpr uint8_t kMaxMaintPeers = 4;
constexpr size_t kMaxCmdFrameLen = 64;

portMUX_TYPE g_snap_mux = portMUX_INITIALIZER_UNLOCKED;
MaintSnapshot g_snap;
bool g_diag_req_pending = false;
uint8_t g_last_peer_mac[6] = {0};
bool g_has_last_peer = false;
uint8_t g_cmd_buf[kMaxCmdFrameLen] = {0};
size_t g_cmd_len = 0;
bool g_cmd_pending = false;

struct __attribute__((packed)) DiagReplyPacket {
  uint8_t magic0;      // 0xA5
  uint8_t magic1;      // 0x5A
  uint8_t version;     // 3
  uint8_t length;      // 21
  uint8_t msg_type;    // 0xE0 = read-only maintenance reply
  uint8_t fc_id;
  uint8_t flight_state;
  uint16_t fault_flags;
  uint16_t inhibit_bits;
  uint16_t battery_mv;
  uint8_t gnss_qual_flags;
  uint8_t cal_status;
  uint32_t uptime_ms;
  uint16_t crc16;      // CRC-16/CCITT-FALSE over bytes 0..18
};

static_assert(sizeof(DiagReplyPacket) == kDiagReplyLen, "DiagReplyPacket must be 21 bytes");

// Arduino-ESP32 2.0.17 / ESP-IDF 4.4 esp_now_recv_cb_t signature (Wi-Fi task context, not ISR).
void onEspNowRecv(const uint8_t *mac_addr, const uint8_t *data, int data_len) {
  if (mac_addr == nullptr || data == nullptr || data_len < 4) {
    return;
  }
  if (data[0] != 0xA5 || data[1] != 0x5A || data[2] != 0x03) {
    return;
  }
  const uint8_t cmd = data[3];
  if (data_len == 4 &&
      (cmd == static_cast<uint8_t>(protocol::CmdV3CmdCode::kMaintDiagPeek) ||
       cmd == static_cast<uint8_t>(protocol::CmdV3CmdCode::kCalRead))) {
    portENTER_CRITICAL(&g_snap_mux);
    memcpy(g_last_peer_mac, mac_addr, 6);
    g_has_last_peer = true;
    g_diag_req_pending = true;
    portEXIT_CRITICAL(&g_snap_mux);
    return;
  }
  // Forward framed Command v3 ChallengeReq (16 B) or SignedCmd (34 B) for DISARM validation.
  if (data_len <= static_cast<int>(kMaxCmdFrameLen) &&
      (data_len == static_cast<int>(protocol::kCmdV3LenChallengeReq) ||
       data_len == static_cast<int>(protocol::kCmdV3LenSignedCmd))) {
    portENTER_CRITICAL(&g_snap_mux);
    if (!g_cmd_pending) {
      memcpy(g_last_peer_mac, mac_addr, 6);
      g_has_last_peer = true;
      memcpy(g_cmd_buf, data, static_cast<size_t>(data_len));
      g_cmd_len = static_cast<size_t>(data_len);
      g_cmd_pending = true;
    }
    portEXIT_CRITICAL(&g_snap_mux);
  }
}

bool ensurePeerRegistered(const uint8_t peer_mac[6]) {
  if (esp_now_is_peer_exist(peer_mac)) {
    return true;
  }
  esp_now_peer_num_t num{};
  if (esp_now_get_peer_num(&num) == ESP_OK && num.total_num >= kMaxMaintPeers) {
    return false;
  }
  esp_now_peer_info_t peer_info;
  memset(&peer_info, 0, sizeof(peer_info));
  memcpy(peer_info.peer_addr, peer_mac, 6);
  peer_info.channel = EspNowMaint::kWifiChannel;
  peer_info.encrypt = false;
  return esp_now_add_peer(&peer_info) == ESP_OK;
}

}  // namespace

void EspNowMaint::ensureMutex() {
  if (mutex_ != nullptr) {
    return;
  }
  SemaphoreHandle_t created = xSemaphoreCreateMutex();
  bool used = false;
  portENTER_CRITICAL(&init_mux_);
  if (mutex_ == nullptr) {
    mutex_ = created;
    used = true;
  }
  portEXIT_CRITICAL(&init_mux_);
  if (!used && created != nullptr) {
    vSemaphoreDelete(created);
  }
}

bool EspNowMaint::begin() {
  ensureMutex();
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(100)) != pdTRUE) {
    return false;
  }
  disable_requested_.store(false, std::memory_order_release);
  if (active_.load(std::memory_order_acquire)) {
    xSemaphoreGive(mutex_);
    return true;
  }
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  // Lock explicitly to Wi-Fi Channel 1 (separated from recovery fuse-cutter Ch 11).
  (void)esp_wifi_set_promiscuous(true);
  (void)esp_wifi_set_channel(kWifiChannel, WIFI_SECOND_CHAN_NONE);
  (void)esp_wifi_set_promiscuous(false);

  if (esp_now_init() != ESP_OK) {
    WiFi.mode(WIFI_OFF);
    xSemaphoreGive(mutex_);
    return false;
  }
  if (esp_now_register_recv_cb(onEspNowRecv) != ESP_OK) {
    esp_now_deinit();
    WiFi.mode(WIFI_OFF);
    xSemaphoreGive(mutex_);
    return false;
  }
  portENTER_CRITICAL(&g_snap_mux);
  g_diag_req_pending = false;
  g_cmd_pending = false;
  g_cmd_len = 0;
  portEXIT_CRITICAL(&g_snap_mux);
  active_.store(true, std::memory_order_release);
  xSemaphoreGive(mutex_);
  return true;
}

void EspNowMaint::requestHardDisable() {
  disable_requested_.store(true, std::memory_order_release);
}

void EspNowMaint::hardDisable() {
  disable_requested_.store(true, std::memory_order_release);
  ensureMutex();
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(200)) != pdTRUE) {
    return;
  }
  if (!active_.load(std::memory_order_acquire)) {
    disable_requested_.store(false, std::memory_order_release);
    xSemaphoreGive(mutex_);
    return;
  }
  esp_now_unregister_recv_cb();
  const esp_err_t stopped = esp_now_deinit();
  WiFi.disconnect(true);
  const bool wifi_off = WiFi.mode(WIFI_OFF) && WiFi.getMode() == WIFI_OFF;
  if ((stopped != ESP_OK && stopped != ESP_ERR_ESPNOW_NOT_INIT) || !wifi_off) {
    // Core 0 retries. Core 1 continues reporting the active-radio inhibit.
    xSemaphoreGive(mutex_);
    return;
  }
  active_.store(false, std::memory_order_release);
  portENTER_CRITICAL(&g_snap_mux);
  g_diag_req_pending = false;
  g_cmd_pending = false;
  g_cmd_len = 0;
  portEXIT_CRITICAL(&g_snap_mux);
  disable_requested_.store(false, std::memory_order_release);
  xSemaphoreGive(mutex_);
}

void EspNowMaint::updateSnapshot(const MaintSnapshot &snap) {
  portENTER_CRITICAL(&g_snap_mux);
  g_snap = snap;
  portEXIT_CRITICAL(&g_snap_mux);
}

bool EspNowMaint::popCommandFrame(uint8_t *out, size_t cap, size_t *out_len) {
  if (out == nullptr || out_len == nullptr || !active_.load(std::memory_order_acquire)) {
    return false;
  }
  bool got = false;
  portENTER_CRITICAL(&g_snap_mux);
  if (g_cmd_pending && g_cmd_len > 0 && g_cmd_len <= cap) {
    memcpy(out, g_cmd_buf, g_cmd_len);
    *out_len = g_cmd_len;
    g_cmd_pending = false;
    g_cmd_len = 0;
    got = true;
  } else if (g_cmd_pending) {
    g_cmd_pending = false;
    g_cmd_len = 0;
  }
  portEXIT_CRITICAL(&g_snap_mux);
  return got;
}

bool EspNowMaint::sendRawToLastPeer(const uint8_t *data, size_t len) {
  if (data == nullptr || len == 0 || !active_.load(std::memory_order_acquire)) {
    return false;
  }
  ensureMutex();
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) != pdTRUE) {
    return false;
  }
  if (!active_.load(std::memory_order_acquire)) {
    xSemaphoreGive(mutex_);
    return false;
  }
  bool has_peer = false;
  uint8_t peer_mac[6] = {0};
  portENTER_CRITICAL(&g_snap_mux);
  has_peer = g_has_last_peer;
  if (has_peer) {
    memcpy(peer_mac, g_last_peer_mac, 6);
  }
  portEXIT_CRITICAL(&g_snap_mux);

  bool ok = false;
  if (has_peer && ensurePeerRegistered(peer_mac)) {
    ok = (esp_now_send(peer_mac, data, len) == ESP_OK);
  }
  xSemaphoreGive(mutex_);
  return ok;
}

void EspNowMaint::poll() {
  if (disable_requested_.load(std::memory_order_acquire)) {
    hardDisable();
    return;
  }
  if (!active_.load(std::memory_order_acquire)) {
    return;
  }
  ensureMutex();
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
    return;
  }
  if (!active_.load(std::memory_order_acquire)) {
    xSemaphoreGive(mutex_);
    return;
  }
  bool pending = false;
  uint8_t peer_mac[6] = {0};
  MaintSnapshot snap_copy;
  portENTER_CRITICAL(&g_snap_mux);
  if (g_diag_req_pending) {
    pending = true;
    g_diag_req_pending = false;
    memcpy(peer_mac, g_last_peer_mac, 6);
    snap_copy = g_snap;
  }
  portEXIT_CRITICAL(&g_snap_mux);

  if (!pending) {
    xSemaphoreGive(mutex_);
    return;
  }

  if (!ensurePeerRegistered(peer_mac)) {
    xSemaphoreGive(mutex_);
    return;
  }

  DiagReplyPacket reply;
  reply.magic0 = 0xA5;
  reply.magic1 = 0x5A;
  reply.version = 3;
  reply.length = kDiagReplyLen;
  reply.msg_type = 0xE0;
  reply.fc_id = snap_copy.fc_id;
  reply.flight_state = snap_copy.flight_state;
  reply.fault_flags = snap_copy.fault_flags;
  reply.inhibit_bits = snap_copy.inhibit_bits;
  reply.battery_mv = snap_copy.battery_mv;
  reply.gnss_qual_flags = snap_copy.gnss_qual_flags;
  reply.cal_status = snap_copy.cal_status;
  reply.uptime_ms = snap_copy.uptime_ms;
  reply.crc16 = protocol::crc16CcittFalse(reinterpret_cast<const uint8_t *>(&reply), kDiagReplyLen - 2);
  (void)esp_now_send(peer_mac, reinterpret_cast<const uint8_t *>(&reply), sizeof(reply));
  xSemaphoreGive(mutex_);
}

}  // namespace comms
}  // namespace rocket
