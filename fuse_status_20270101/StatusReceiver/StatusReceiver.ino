// =====================================================================
//  熔斷板狀態接收程式：任何一塊 ESP32 開發板燒這個，插電腦開序列埠（115200）就能看 A、B 的狀態
//  只收不送。頻道和格式與熔斷板共用 config.h、status_proto.h（platformio.ini 的 receiver 環境）。
//  未上機。
// =====================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "../MainChuteCutter/config.h"
#include "../MainChuteCutter/flight_logic.h"
#include "../MainChuteCutter/status_proto.h"

struct Got { uint8_t b[STATUS_LEN]; };
QueueHandle_t q;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t*, const uint8_t* d, int len)
#else
void onRecv(const uint8_t*, const uint8_t* d, int len)
#endif
{ if (len == STATUS_LEN) xQueueSend(q, d, 0); }

// 順序照原本蜂鳴器的意思；安全／待發射／故障照三套系統狀態對照表
const char* meaning(const StatusData& d) {
  switch ((Beep)d.hint) {
    case Beep::BOOT:          return "開機校正中";
    case Beep::DISARMED:      return "安全：插銷還插著";
    case Beep::ARMED_OK:      return "待發射：插銷已拔，電熱絲有接通";
    case Beep::ARMED_NO_CONT: return "不可發射：電熱絲沒有接通";
    case Beep::FAULT:         return "故障：氣壓計異常";
    case Beep::LOW_BAT:       return "不可發射：電池電壓太低";
    case Beep::NO_LINK:       return "不可發射：收不到另一套";
    default:                  return "—";
  }
}

void setup() {
  Serial.begin(115200);
  q = xQueueCreate(8, sizeof(Got));
  WiFi.persistent(false);
  const bool ok = q && WiFi.mode(WIFI_STA) && esp_wifi_set_ps(WIFI_PS_NONE) == ESP_OK &&
                  esp_wifi_set_channel(cfg::STATUS_CHANNEL, WIFI_SECOND_CHAN_NONE) == ESP_OK &&
                  esp_now_init() == ESP_OK && esp_now_register_recv_cb(onRecv) == ESP_OK;
  Serial.printf("receiver %s, channel %d\n", ok ? "OK" : "FAILED", cfg::STATUS_CHANNEL);
}

void loop() {
  static uint32_t last[2] = {};
  static bool lost[2] = {true, true};
  Got g;
  StatusData d;
  uint16_t seq;
  if (xQueueReceive(q, &g, pdMS_TO_TICKS(200)) == pdTRUE && statusDecode(g.b, STATUS_LEN, d, seq)) {
    if (d.side == 'A' || d.side == 'B') { last[d.side - 'A'] = millis(); lost[d.side - 'A'] = false; }
    Serial.printf("[%c %08lX #%u] %s%s | 電池 %.2f V | 氣壓計 %d%d 姿態儀 %d 互傳 %d 紀錄 %d | 開機 %lu s | flags 0x%05lX\n",
                  d.side, (unsigned long)d.id, seq, meaning(d), (d.bits & SB_BENCH) ? "【台架版，不可上飛】" : "", d.vbat_v,
                  !!(d.bits & SB_BARO1), !!(d.bits & SB_BARO2), !!(d.bits & SB_IMU), !!(d.bits & SB_LINK), !!(d.bits & SB_LOG),
                  (unsigned long)d.uptime_s, (unsigned long)d.flags);
  }
  for (int i = 0; i < 2; ++i)                      // 5 秒沒收到要講出來，不可以讓人以為還正常
    if (!lost[i] && millis() - last[i] > 5000) { lost[i] = true; Serial.printf("[%c] 超過 5 秒沒收到\n", 'A' + i); }
}
