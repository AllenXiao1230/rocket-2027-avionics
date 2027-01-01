// =====================================================================
//  A、B 兩套熔斷板互傳的封包格式（9,600 bps，每 0.1 s 一包，一包 23 bytes 約 24 ms）
//  與硬體無關：韌體與電腦端模擬器共用。只傳自己量到的，不轉傳對方的資料。
//  0xA5 0x5A | 版本 | 序號 | 旗標 | 起飛後 ms(4) | 主高度(2) 主速度(2) 副高度(2) 副速度(2) | 送出者的板子識別碼(4) | CRC16(2)
//  兩條訊號線短在一起時，會收到自己送的封包。靠識別碼認出來，不當成對方
//  高度單位 0.2 m、速度單位 0.1 m/s，低位元組在前
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>

struct PeerData {
  bool launched = false;               // 對方已判定起飛，而且還沒判定著陸
  uint32_t flight_ms = 0;              // 對方的起飛後時間
  bool ok[2] = {false, false};         // 對方的主、副氣壓計這一刻可不可信
  float h[2] = {0, 0}, v[2] = {0, 0};  // 離地高度 m、垂直速度 m/s
};

constexpr int LINK_FRAME_LEN = 23;
constexpr uint8_t LINK_VERSION = 2;      // 2：加上識別碼。兩板韌體新舊不同時互相收不到，待發時會報連線異常

// 晶片 MAC 由低位元組排起，前 3 bytes 是廠商碼，同批晶片都一樣，所以取後 4 bytes
inline uint32_t linkIdFromMac(uint64_t mac) { return (uint32_t)(mac >> 16); }

inline uint16_t linkCrc(const uint8_t* b, int n) {   // CRC-16/CCITT-FALSE
  uint16_t c = 0xFFFF;
  for (int i = 0; i < n; ++i) {
    c ^= (uint16_t)(b[i] << 8);
    for (int k = 0; k < 8; ++k) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
  }
  return c;
}

inline void linkEncode(const PeerData& d, uint8_t seq, uint32_t id, uint8_t out[LINK_FRAME_LEN]) {
  auto i16 = [](float x) { return (uint16_t)(int16_t)lroundf(fmaxf(-32000.0f, fminf(32000.0f, x))); };
  uint8_t n = 0;
  auto put16 = [&](uint16_t x) { out[n++] = (uint8_t)x; out[n++] = (uint8_t)(x >> 8); };
  bool ok[2];
  for (int i = 0; i < 2; ++i) ok[i] = d.ok[i] && isfinite(d.h[i]) && isfinite(d.v[i]);
  out[n++] = 0xA5; out[n++] = 0x5A; out[n++] = LINK_VERSION; out[n++] = seq;
  out[n++] = (uint8_t)((d.launched ? 1 : 0) | (ok[0] ? 2 : 0) | (ok[1] ? 4 : 0));
  put16((uint16_t)d.flight_ms); put16((uint16_t)(d.flight_ms >> 16));
  for (int i = 0; i < 2; ++i) { put16(ok[i] ? i16(d.h[i] * 5) : 0); put16(ok[i] ? i16(d.v[i] * 10) : 0); }
  put16((uint16_t)id); put16((uint16_t)(id >> 16));
  put16(linkCrc(out, n));
}

enum LinkGot : uint8_t { LINK_NONE = 0, LINK_PEER, LINK_OWN };   // 還沒湊滿一包／對方的／自己送的繞回來

// 一次餵一個 byte；湊滿一包而且檢查碼正確時，回傳是誰送的。自己送的不會寫進 d。
// 檢查碼錯時從收到的內容裡重新找開頭，不會因為一包壞掉而連下一包也丟掉
class LinkRx {
 public:
  explicit LinkRx(uint32_t own) : own_(own) {}   // own：本機的識別碼
  LinkGot feed(uint8_t c, PeerData& d) {
    buf_[n_++] = c;
    for (;;) {
      if (n_ >= 1 && buf_[0] != 0xA5) { drop(); continue; }
      if (n_ >= 2 && buf_[1] != 0x5A) { drop(); continue; }
      if (n_ >= 3 && buf_[2] != LINK_VERSION) { drop(); continue; }
      if (n_ < LINK_FRAME_LEN) return LINK_NONE;
      if (linkCrc(buf_, LINK_FRAME_LEN - 2) != u16(LINK_FRAME_LEN - 2)) { ++bad_; drop(); continue; }
      break;
    }
    n_ = 0;
    if (((uint32_t)u16(17) | ((uint32_t)u16(19) << 16)) == own_) { ++echo_; return LINK_OWN; }
    const uint8_t f = buf_[4];
    d.launched = f & 1; d.ok[0] = f & 2; d.ok[1] = f & 4;
    d.flight_ms = (uint32_t)u16(5) | ((uint32_t)u16(7) << 16);
    for (int i = 0; i < 2; ++i) { d.h[i] = (int16_t)u16(9 + 4 * i) / 5.0f; d.v[i] = (int16_t)u16(11 + 4 * i) / 10.0f; }
    ++good_;
    return LINK_PEER;
  }
  uint32_t good() const { return good_; }     // 收對幾包、檢查碼錯幾包
  uint32_t bad() const { return bad_; }
  uint32_t echo() const { return echo_; }     // 收到幾包自己送的：不是 0 就是訊號線短路

 private:
  uint16_t u16(int i) const { return (uint16_t)(buf_[i] | (buf_[i + 1] << 8)); }
  void drop() { --n_; for (int i = 0; i < n_; ++i) buf_[i] = buf_[i + 1]; }   // 丟掉最前面一個 byte
  uint8_t buf_[LINK_FRAME_LEN] = {};
  int n_ = 0;
  uint32_t own_;
  uint32_t good_ = 0, bad_ = 0, echo_ = 0;
};
