#include "comms/espnow_maint.h"

#include <CommandV3.h>
#include <WiFi.h>
#include <esp_now.h>
#include <string.h>

namespace rocket {
namespace comms {

namespace {

constexpr uint8_t kDiagReplyLen = 21;
constexpr uint8_t kMaxMaintPeers = 4;

portMUX_TYPE g_snap_mux = portMUX_INITIALIZER_UNLOCKED;
MaintSnapshot g_snap;
volatile bool g_diag_req_pending = false;
uint8_t g_last_peer_mac[6] = {0};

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

uint16_t crc16CcittFalse(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFFU;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int b = 0; b < 8; ++b) {
      crc = (crc & 0x8000U) != 0U
                ? static_cast<uint16_t>((crc << 1) ^ 0x1021U)
                : static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

// Arduino-ESP32 2.0.17 / ESP-IDF 4.4 esp_now_recv_cb_t signature.
void onEspNowRecv(const uint8_t *mac_addr, const uint8_t *data, int data_len) {
  if (mac_addr == nullptr || data == nullptr || data_len < 4) {
    return;
  }
  // Strictly read-only: accept ONLY kMaintDiagPeek (8) or kCalRead (9) requests.
  if (data[0] == 0xA5 && data[1] == 0x5A && data[2] == 0x03) {
    const uint8_t cmd = data[3];
    if (cmd == static_cast<uint8_t>(protocol::CmdV3CmdCode::kMaintDiagPeek) ||
        cmd == static_cast<uint8_t>(protocol::CmdV3CmdCode::kCalRead)) {
      portENTER_CRITICAL_ISR(&g_snap_mux);
      memcpy(g_last_peer_mac, mac_addr, 6);
      g_diag_req_pending = true;
      portEXIT_CRITICAL_ISR(&g_snap_mux);
    }
  }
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
  if (active_.load(std::memory_order_acquire)) {
    xSemaphoreGive(mutex_);
    return true;
  }
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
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
  portEXIT_CRITICAL(&g_snap_mux);
  active_.store(true, std::memory_order_release);
  xSemaphoreGive(mutex_);
  return true;
}

void EspNowMaint::hardDisable() {
  ensureMutex();
  if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(200)) != pdTRUE) {
    return;
  }
  if (!active_.load(std::memory_order_acquire)) {
    xSemaphoreGive(mutex_);
    return;
  }
  active_.store(false, std::memory_order_release);
  esp_now_unregister_recv_cb();
  esp_now_deinit();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  portENTER_CRITICAL(&g_snap_mux);
  g_diag_req_pending = false;
  portEXIT_CRITICAL(&g_snap_mux);
  xSemaphoreGive(mutex_);
}

void EspNowMaint::updateSnapshot(const MaintSnapshot &snap) {
  portENTER_CRITICAL(&g_snap_mux);
  g_snap = snap;
  portEXIT_CRITICAL(&g_snap_mux);
}

void EspNowMaint::poll() {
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

  if (!esp_now_is_peer_exist(peer_mac)) {
    esp_now_peer_num_t num{};
    if (esp_now_get_peer_num(&num) == ESP_OK && num.total_num >= kMaxMaintPeers) {
      xSemaphoreGive(mutex_);
      return;
    }
    esp_now_peer_info_t peer_info;
    memset(&peer_info, 0, sizeof(peer_info));
    memcpy(peer_info.peer_addr, peer_mac, 6);
    peer_info.channel = 0;
    peer_info.encrypt = false;
    if (esp_now_add_peer(&peer_info) != ESP_OK) {
      xSemaphoreGive(mutex_);
      return;
    }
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
  reply.crc16 = crc16CcittFalse(reinterpret_cast<const uint8_t *>(&reply), kDiagReplyLen - 2);
  (void)esp_now_send(peer_mac, reinterpret_cast<const uint8_t *>(&reply), sizeof(reply));
  xSemaphoreGive(mutex_);
}

}  // namespace comms
}  // namespace rocket
