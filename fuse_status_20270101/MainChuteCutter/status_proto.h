// =====================================================================
//  待發時的無線狀態廣播（ESP-NOW，每秒 1 包，只送不收）與飛行紀錄的格式
//  與硬體無關：韌體、接收程式、電腦端測試共用。
//  這裡沒有任何「收命令」的格式。解保只能靠插銷，無線不能解保、不能燒斷。
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "link_proto.h"   // linkCrc

// ---------- 狀態廣播 ----------
enum StatusBit : uint8_t {
  SB_ARMED = 1u << 0,   // 插銷已拔（開關接通）
  SB_CONT  = 1u << 1,   // 電熱絲有接通。插銷還插著時量不到，一定是 0
  SB_BARO1 = 1u << 2, SB_BARO2 = 1u << 3, SB_IMU = 1u << 4,
  SB_LINK  = 1u << 5,   // 收得到另一套（接線）
  SB_LOG   = 1u << 6,   // 飛行紀錄可用
  SB_BENCH = 1u << 7    // 台架版韌體，不可上飛
};
struct StatusData {
  char side = '?';                    // 'A'、'B'，沒設定過是 '?'
  uint8_t state = 0, hint = 0, bits = 0;   // FlightState、Beep（原本蜂鳴器要表達的意思）、StatusBit
  uint32_t flags = 0, uptime_s = 0, id = 0;
  float vbat_v = 0;
};
constexpr int STATUS_LEN = 25;
constexpr uint8_t STATUS_VERSION = 1;

inline uint16_t clampU16(float x) { return !(x > 0) ? 0 : x > 65535.0f ? 65535 : (uint16_t)lroundf(x); }
inline int16_t clampI16(float x) { return !isfinite(x) ? 0 : (int16_t)lroundf(fmaxf(-32767.0f, fminf(32767.0f, x))); }

//  'R' 'C' | 版本 | A/B | 狀態 | 提示 | 位元 | 旗標(4) | 電池 mV(2) | 開機秒數(4) | 識別碼(4) | 序號(2) | CRC16(2)
inline void statusEncode(const StatusData& d, uint16_t seq, uint8_t o[STATUS_LEN]) {
  int n = 0;
  auto p = [&](uint32_t x, int bytes) { for (int i = 0; i < bytes; ++i) o[n++] = (uint8_t)(x >> (8 * i)); };
  p('R', 1); p('C', 1); p(STATUS_VERSION, 1); p((uint8_t)d.side, 1); p(d.state, 1); p(d.hint, 1); p(d.bits, 1);
  p(d.flags, 4); p(clampU16(d.vbat_v * 1000), 2); p(d.uptime_s, 4); p(d.id, 4); p(seq, 2);
  p(linkCrc(o, n), 2);
}
inline bool statusDecode(const uint8_t* b, int len, StatusData& d, uint16_t& seq) {
  if (len != STATUS_LEN || b[0] != 'R' || b[1] != 'C' || b[2] != STATUS_VERSION) return false;
  int n = 3;
  auto g = [&](int bytes) { uint32_t x = 0; for (int i = 0; i < bytes; ++i) x |= (uint32_t)b[n++] << (8 * i); return x; };
  if (linkCrc(b, STATUS_LEN - 2) != (uint16_t)(b[STATUS_LEN - 2] | (b[STATUS_LEN - 1] << 8))) return false;
  d.side = (char)g(1); d.state = (uint8_t)g(1); d.hint = (uint8_t)g(1); d.bits = (uint8_t)g(1);
  d.flags = g(4); d.vbat_v = g(2) / 1000.0f; d.uptime_s = g(4); d.id = g(4); seq = (uint16_t)g(2);
  return true;
}

// ---------- 飛行紀錄：一筆 44 bytes ----------
enum RecBit : uint8_t { RB_ARM = 1, RB_FIRE = 2, RB_IMU = 4 };
struct LogRec {
  uint32_t t_ms;                 // 開機後時間
  uint32_t flags;
  float pa[2];                   // 主、副氣壓計；讀不到是 NAN
  float alt;                     // 濾波後高度 m
  int16_t vel;                   // 0.1 m/s
  int16_t acc[3];                // 0.01 m/s²
  int16_t gyro[3];               // 0.002 rad/s
  uint16_t vbat, cont;           // mV
  uint8_t state, bits, baro, tilt;   // baro：1 主、2 副、3 對方；tilt：度
  uint16_t spare;
};
static_assert(sizeof(LogRec) == 44, "LogRec 大小變了，舊紀錄會讀錯");
constexpr uint32_t LOG_MAGIC = 0x52434C31u;   // 檔頭；格式一改就要換

constexpr const char* LOG_CSV_HEAD = "t_ms,state,p1_pa,p2_pa,alt_f,vel,ax,ay,az,gx,gy,gz,tilt,vbat,cont_v,arm,fire,imu,baro,flags";
inline int logCsv(const LogRec& r, char* s, size_t n) {
  return snprintf(s, n, "%lu,%u,%.1f,%.1f,%.2f,%.1f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%u,%.2f,%.2f,%d,%d,%d,%u,0x%05lX",
      (unsigned long)r.t_ms, r.state, r.pa[0], r.pa[1], r.alt, r.vel / 10.0f, r.acc[0] / 100.0f, r.acc[1] / 100.0f, r.acc[2] / 100.0f,
      r.gyro[0] * 0.002f, r.gyro[1] * 0.002f, r.gyro[2] * 0.002f, r.tilt, r.vbat / 1000.0f, r.cont / 1000.0f,
      !!(r.bits & RB_ARM), !!(r.bits & RB_FIRE), !!(r.bits & RB_IMU), r.baro, (unsigned long)r.flags);
}

// 記憶體裡的紀錄。待發時只留最後 PRE 筆，起飛後一直往後加，滿了就停（保留前面的）
class LogRing {
 public:
  void init(LogRec* buf, uint32_t cap) { b_ = buf; cap_ = cap; }
  // 每圈餵一筆；每 EVERY 筆留 1 筆，狀態或輸出改變、通電中每筆都留
  void add(const LogRec& r, bool pad) {
    if (!cap_) return;
    const bool keep = ++skip_ >= EVERY || r.state != last_state_ || r.bits != last_bits_ || (r.bits & RB_FIRE);
    last_state_ = r.state; last_bits_ = r.bits;
    if (!keep) return;
    skip_ = 0;
    if (pad) { if (head_ - tail_ >= PRE) tail_ = head_ - PRE + 1; }
    else if (head_ - tail_ >= cap_) { ++lost_; return; }
    b_[head_++ % cap_] = r;
  }
  uint32_t pending() const { return head_ - tail_; }
  uint32_t lost() const { return lost_; }
  // 取出最前面連續的一段，寫完後呼叫 drop
  const LogRec* peek(uint32_t& n, uint32_t most) const {
    const uint32_t i = cap_ ? tail_ % cap_ : 0; n = head_ - tail_;
    if (n > most) n = most;
    if (n > cap_ - i) n = cap_ - i;
    return b_ + i;
  }
  void drop(uint32_t n) { tail_ += n; }
  static constexpr uint32_t EVERY = 5, PRE = 50;   // 50 Hz → 10 Hz；起飛判定前留 5 s
 private:
  LogRec* b_ = nullptr;
  uint32_t cap_ = 0, head_ = 0, tail_ = 0, skip_ = 0, lost_ = 0;
  uint8_t last_state_ = 0xFF, last_bits_ = 0;
};
