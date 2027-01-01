// =====================================================================
//  Duet 火箭隊 回收組 — 主傘熔斷機構  飛行狀態判定核心
//  與硬體無關：韌體 (.ino) 與電腦端模擬器 (sim/sim_runner.cpp) 共用同一份。
// =====================================================================
#pragma once
#include <stdint.h>
#include "config.h"
#include "link_proto.h"

enum class FlightState : uint8_t {
  BOOT = 0,       // 開機地面校正
  PAD_DISARMED,   // 待發，解保開關 OFF
  PAD_ARMED,      // 待發，解保開關 ON
  PAD_FAULT,      // 待發，任一顆氣壓計失效，或兩顆差太多（不可發射）
  ASCENT,         // 上升段
  DESCENT,        // 遠地點後，等待主傘高度
  MAIN_FIRING,    // 鎳鉻絲通電中
  MAIN_CONFIRM,   // 通電結束：等下一次通電；最後一次之後看下降速度（只供紀錄）
  MAIN_DESCENT,   // 主傘下降
  LANDED          // 著陸
};
const char* stateName(FlightState s);

// 異常/狀態旗標（位元）
enum Flag : uint32_t {
  F_BARO_FAIL      = 1u << 0,   // 主氣壓計（BMP390）失效過
  F_IMU_FAIL       = 1u << 1,   // 姿態儀失效
  F_LOW_BAT        = 1u << 2,   // 電池低電壓
  F_NO_CONTINUITY  = 1u << 3,   // 解保後鎳鉻絲不導通
  F_TILT_ANOMALY   = 1u << 4,   // 上升段姿態偏離
  // 1u << 5 保留（舊版：遠地點由計時器判定，2026-12-25 移除）
  F_MAIN_EARLY     = 1u << 6,   // 下降過快（阻力傘沒有減速），提早熔斷主傘
  F_FIRE_INHIBITED = 1u << 7,   // 應熔斷時量不到解保訊號（會存檔）。這時仍照樣通電，但那次不算數
  F_MAIN_UNCONFIRMED = 1u << 8, // 兩次通電後，下降速度仍沒有變慢（只供紀錄；擺動時可能誤報）
  F_RESUMED        = 1u << 9,   // 由重開機續航模式進入
  F_BARO_JUMP      = 1u << 10,  // 曾接受過大幅高度跳變
  F_ARM_LOST       = 1u << 11,  // 飛行中解保訊號消失
  F_SD_FAIL        = 1u << 12,  // （韌體設定）SD 卡失效
  F_BARO2_FAIL     = 1u << 13,  // 副氣壓計（BMP280）失效過
  F_BARO_SWITCH    = 1u << 14,  // 飛行中換過氣壓計
  F_LOW_APOGEE     = 1u << 15,  // 已判到遠地點，且飛得低：35 s 限制縮短成 12 s（會存檔）
  F_PEER_USED      = 1u << 16   // 自己的兩顆氣壓計都失效，用過對方的高度
};

enum class Beep : uint8_t { NONE, BOOT, DISARMED, ARMED_OK, ARMED_NO_CONT, FAULT, LOW_BAT, LANDED, NO_LINK };

// 氣壓計編號：0 = 主（U2 BMP390，Wire）、1 = 副（U6 BMP280，Wire1）
constexpr int BARO_COUNT = 2;
constexpr int PEER = 2;          // 高度來源編號：0、1 是自己的，2 = 對方那套（經接線傳來）
struct BaroSample { bool ok; float pa; float temp_c; };

struct SensorFrame {
  uint32_t t_ms;
  BaroSample baro[BARO_COUNT];
  bool  imu_ok;   float ax, ay, az;   // m/s^2（感測器座標）
                  float gx, gy, gz;   // rad/s
  float vbat_v;   // 電池電壓（已換算）
  float cont_v;   // 熔斷迴路電壓（已換算）
  bool  arm_sw;   // 解保後電源是否存在
};

struct Outputs { bool fire; Beep beep; };

// 續航資料（韌體存 RTC 記憶體與 NVS）。flight_ms = 存檔當下起飛後經過時間
struct PersistData { uint32_t magic; float ground_p[BARO_COUNT]; float max_alt; uint32_t flags; uint32_t flight_ms; };
constexpr uint32_t PERSIST_MAGIC = 0xD0E7C0DFu;   // 格式一改就要換，免得把舊版韌體留下的紀錄讀錯

struct Event { uint32_t t_ms; char text[48]; };

class FlightLogic {
 public:
  void begin(uint32_t t_ms);
  // 看門狗/掉電重開機後，有飛行中紀錄時呼叫。
  // same_power = 當機/看門狗重開（沒斷過電）且紀錄來自 RTC 記憶體 → p.flight_ms 可信
  void resume(uint32_t t_ms, const PersistData& p, bool same_power);
  Outputs update(const SensorFrame& f);

  // ---- A、B 連線：收到一包合格的資料時呼叫（在 update 之前）；要送給對方的內容 ----
  void onPeer(uint32_t t, const PeerData& d);
  void onOwnEcho(uint32_t t) { echo_ = true; echo_t_ = t; }   // 收到自己送的封包：訊號線短路。只影響連線提示，不影響熔斷
  PeerData linkData() const;
  bool linkAlive(uint32_t t) const {                          // 最近收得到對方，而且沒收到自己的
    return peer_.any && t - peer_.any_t <= cfg::LINK_PAD_LOST_MS && !(echo_ && t - echo_t_ <= cfg::LINK_PAD_LOST_MS);
  }
  bool peerTrusted(uint32_t t) const { return peer_.good && !peer_.latched && t - peer_.rx_t <= cfg::LINK_TIMEOUT_MS; }
  float peerAlt() const { return peer_.h; }

  // ---- 遙測（高度、速度都是目前選用的那顆氣壓計） ----
  FlightState state() const { return st_; }
  float altAgl() const { return baro_[act_].h; }
  float altRaw() const { return baro_[act_].alt_raw; }
  float vel() const { return baro_[act_].v; }
  int activeBaro() const { return act_; }
  float maxAlt() const { return max_alt_; }
  float tiltDeg() const { return tilt_deg_; }
  float imuApogee() const { return asc_.top; }   // 姿態儀推算的遠地點 m（上升段才更新）
  float accelG() const { return accel_g_; }
  uint32_t flags() const { return flags_; }
  uint8_t fireAttempts() const { return attempts_; }
  bool baroHealthy(int i) const { return baro_[i].healthy; }
  bool imuHealthy() const { return imu_healthy_; }
  bool armed() const { return arm_; }

  // ---- 事件（給韌體寫 SD / Serial） ----
  bool popEvent(Event& e);

  // ---- 續航資料：飛行中每圈寫 RTC，dirty 時另寫 NVS；inFlight=false 代表要清除 ----
  bool persistDirty() const { return persist_dirty_; }
  PersistData persistData(bool& inFlight);
  void clearPersistDirty() { persist_dirty_ = false; }

 private:
  // 每顆氣壓計一組：各自的地面氣壓、濾波器、健康檢查，互不影響
  struct Baro {
    float ground_p = 0;                      // 起飛前地面氣壓；0 = 還沒校正到
    double gp_sum = 0; uint32_t gp_n = 0;
    float alt_raw = 0, h = 0, v = 0, P[2][2] = {{100, 0}, {0, 100}};
    bool kf_init = false, healthy = true;
    bool distrust = false;                   // 和另一顆差太多，或讀到不可能的值：要重新和另一顆一致才恢復
    uint32_t bad_n = 0, good_n = 0, stuck_n = 0, spike_n = 0, still_n = 0;
    float last_p = -1;
    float jump_top = 1e6f;                   // 讀值跳掉又被接受之後，看過的最高高度（沒跳過就維持很大的數）
    bool usable() const { return healthy && kf_init; }
  };

  void setState(FlightState s, uint32_t t);
  void event(uint32_t t, const char* fmt, ...);
  void processBaro(int i, const SensorFrame& f, float dt);
  bool apart(float alt0, float alt1) const;
  void crossCheck(uint32_t t);
  void selectBaro(uint32_t t);
  void resetCounters();
  void updatePeer(uint32_t t);
  void processImu(const SensorFrame& f);
  void kfPredict(Baro& b, float dt) const;
  static void kfUpdate(Baro& b, float z);
  void trackAscent(const SensorFrame& f, uint32_t step_ms);
  FlightState padState() const;
  bool lowApogee() const;
  uint32_t lockoutMs() const;
  bool fireAllowed(uint32_t t) const;
  void startFire(uint32_t t, const char* why);
  void inhibitFire(uint32_t t);
  bool mayFire() const { return arm_ || blind_ < cfg::FIRE_BLIND_MAX; }
  bool tooLow(const Baro& b) const { return (flags_ & F_FIRE_INHIBITED) && b.usable() && b.h < cfg::LAUNCH_ALT_AGL_M; }
  bool checkLanded(uint32_t t);
  bool flown() const;
  void backToPad(uint32_t t);
  static float pressureToAlt(float p, float p0);

  FlightState st_ = FlightState::BOOT;
  uint32_t t_state_ = 0, t_boot_ = 0, t_launch_ = 0;
  bool launched_ = false;
  uint32_t flags_ = 0;

  // 氣壓
  Baro baro_[BARO_COUNT + 1];   // 最後一個是對方那套：高度與速度直接用收到的，不經過濾波
  int act_ = 0;                 // 目前用來判定的氣壓計
  uint32_t apart_n_ = 0;        // 兩顆高度差太多的連續圈數
  float max_alt_ = 0;

  // 姿態
  bool imu_healthy_ = true; uint32_t imu_bad_n_ = 0, imu_good_n_ = 0;
  float acc_avg_[3] = {0, 0, 0}; uint32_t acc_n_ = 0;
  float axis_[3] = {0, 0, 1};   // 地面時的「火箭軸 = 垂直向上」方向（感測器座標）
  float up_[3] = {0, 0, 1};     // 飛行中世界垂直方向在感測器座標的投影
  float tilt_deg_ = 0, accel_g_ = 1.0f, gyro_mag_ = 0;
  uint32_t launch_acc_ms_ = 0, launch_baro_n_ = 0;
  uint32_t last_t_ = 0, imu_t_ = 0;     // 上一圈、上一筆正常姿態儀資料的時間
  // 上升段只靠姿態儀推算的高度與速度。只用來判斷「這次是不是飛得低」，不用來決定何時熔斷
  struct Ascent {
    float a = 0, v = 0, h = 0, top = 0;     // 垂直加速度、速度、高度、到過的最高高度
    uint32_t thrust_ms = 0, coast_ms = 0;   // 有推力的累計時間、之後沒推力的連續時間
    bool burnout = false;
  } asc_;

  // 解保 / 電源
  bool arm_ = false; uint32_t arm_cnt_ = 0;
  float vbat_ = 0, cont_v_ = 0;

  // 判定計數
  uint32_t apogee_n_ = 0, main_n_ = 0, early_ms_ = 0, main_ok_n_ = 0;
  uint32_t landed_since_ = 0; bool landed_timing_ = false;
  uint8_t attempts_ = 0;        // 解保訊號全程正常、通滿的次數（含進行中這次）
  uint8_t blind_ = 0;           // 量不到解保訊號卻照樣通電的次數
  bool pulse_blind_ = false;    // 這次通電，目前量不到解保訊號
  bool lockout_done_ = false;   // 起飛已滿 lockoutMs()，准許熔斷
  uint32_t high_ms_ = 0, low_ms_ = 0;   // 判定起飛後：高於／低於 LAUNCH_ALT_AGL_M 的時間（累計／連續）
  float resume_top_ = -1e6f;    // 重開機後看過的最高高度
  uint32_t resume_t_ = 0; bool resumed_ = false; bool same_power_ = false;

  // 對方那套
  struct Peer {
    bool any = false; uint32_t any_t = 0;        // 收到過任何一包、最後一包的時間（含待發時）
    bool has = false; uint32_t rx_t = 0, flight = 0;   // 上一包有高度的資料：收到時間、對方的起飛後時間
    float h = 0, v = 0, err = 0;                 // 高度、速度、高度變化和速度不符的累計（約 1 s 記憶）
    bool run = false; uint32_t run_t = 0, run_flight = 0;   // 連續合理的起點
    bool good = false;                           // 已連續合理 LINK_TRUST_MS
    bool latched = false;                        // 和自己的氣壓計差太多，不採用
    bool ref = false; uint32_t ref_t = 0; float ref_h = 0, ref_v = 0;   // 上一次採用中的高度，中斷後用來核對
    bool cmp = false; uint32_t cmp_t = 0;        // 正在累計要改變 latched 的時間
    uint32_t high_ms = 0;                        // 採用中的高度高於 LAUNCH_ALT_AGL_M 的累計時間
    bool alive = false;                          // 事件紀錄用
  } peer_;
  bool echo_ = false; uint32_t echo_t_ = 0;     // 最後一次收到自己送的封包

  // 事件佇列
  static constexpr int EVQ = 16;
  Event evq_[EVQ]; int ev_head_ = 0, ev_tail_ = 0;

  bool persist_dirty_ = false, persist_inflight_ = false;
  uint32_t t_persist_ = 0;      // 上次因定時而存檔的時間
};
