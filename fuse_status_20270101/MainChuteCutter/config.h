// =====================================================================
//  Duet 火箭隊 回收組 — 主傘熔斷機構  設定檔
//  標「待確認」的數值必須等火箭規格 / OpenRocket 模擬 / 地面測試定案後回填。
//  這個檔案同時給 ESP32-S3 韌體與電腦端模擬器使用，請勿 include Arduino.h。
// =====================================================================
#pragma once
#include <stdint.h>

namespace cfg {

// ---------- 迴圈 ----------
constexpr uint32_t LOOP_HZ          = 50;               // 主迴圈頻率（濾波用實際間隔計算，迴圈變慢時速度不會失真）

// ---------- 任務參數 ----------
constexpr float    MAIN_DEPLOY_AGL_M   = 300.0f;   // 主傘熔斷高度 AGL（2026-11-16 定案，見 SPEC.md）
constexpr uint32_t APOGEE_LOCKOUT_MS   = 10000;         // 起飛後幾 ms 內不判遠地點（避開跨音速氣壓誤差；本隊燃燒 9.0 s、最大馬赫 0.9）
constexpr uint32_t MAIN_LOCKOUT_MS     = 35000;         // 起飛滿此時間前一律不准熔斷（高度、速度兩條路徑都受限；隊長 12-23、12-24）。唯一例外見下

// ---------- 低空例外：遠地點太低時，上面的 35 s 縮短成 12 s（隊長 2026-12-25） ----------
// 馬達提早熄火時遠地點很低，等 35 s 主傘會太晚開或不開。
// 判到遠地點的那一刻檢查一次，四項都成立才縮短：
//   1. 已判到遠地點，而且姿態儀推算的上升速度低於 25 m/s（氣壓孔堵住時，上升途中就會誤判遠地點）
//   2. 馬達已熄火（姿態儀先量到推力，之後推力消失）
//   3. 氣壓量到的遠地點低於 1,000 m
//   4. 姿態儀推算的遠地點低於 1,500 m
// 結果（旗標 LOW_APOGEE）會存檔。姿態儀失效，或判到遠地點前重開機，都維持 35 s。
constexpr uint32_t LOW_APOGEE_LOCKOUT_MS = 12000;
constexpr float    LOW_APOGEE_M        = 1000.0f;
constexpr float    LOW_APOGEE_IMU_M    = 1500.0f;       // 比氣壓的門檻寬，容許推算誤差；用來擋「氣壓孔堵住，讀值偏低」
constexpr float    LOW_APOGEE_CLIMB_MPS = 25.0f;        // 25 m/s 時離真正的遠地點約 2.5 s，等到 12 s 准許熔斷時已接近遠地點
constexpr float    THRUST_G            = 1.5f;          // 沿箭軸大於此值算有推力（停在架上是 1 g）…
constexpr uint32_t THRUST_MIN_MS       = 1000;          // …累計滿此時間，才算姿態儀真的量到馬達推力（碰撞不算）
constexpr float    BURNOUT_G           = 0.3f;          // 之後沿箭軸小於此值（熄火後只剩阻力，是 0 或負值）…
constexpr uint32_t BURNOUT_HOLD_MS     = 200;           // …連續滿此時間，算馬達已熄火

// ---------- 提早開主傘：阻力傘沒有減速（隊長 2026-12-24，ROCAFA-Recycle Issue 2） ----------
// 主傘沒有任何「時間到就熔斷」的路徑。時間只用來「禁止」熔斷（MAIN_LOCKOUT_MS）與確認持續時間。
// 門檻是配合本檔的濾波參數（50 Hz、40 m 尖峰閘）模擬出來的，改濾波要重新確認門檻。未實測。
constexpr float    EARLY_DESC_MPS      = 38.0f;    // 濾波後下降速度大於此值
constexpr uint32_t EARLY_HOLD_MS       = 2000;     // 連續時間；中間低於門檻就重新計時
constexpr uint32_t EARLY_STEP_MAX_MS   = 100;      // 單圈最多累計的時間（程式卡住一下不能抵掉連續 2 s）

// ---------- 起飛判定 ----------
constexpr float    LAUNCH_ACCEL_G      = 3.0f;     // 合成加速度門檻
constexpr uint32_t LAUNCH_ACCEL_HOLD_MS = 100;     // 需持續時間（濾掉碰撞、搬運）
constexpr float    LAUNCH_ALT_AGL_M    = 40.0f;    // 姿態儀失效時改用氣壓：高度門檻
constexpr float    LAUNCH_VEL_MPS      = 10.0f;    //                       上升速度門檻
constexpr uint32_t LAUNCH_BARO_N       = 10;       //                       連續樣本數

// ---------- 誤判起飛（待發時被碰撞，或拆裝箭體時艙內氣壓變化） ----------
// 判定起飛後，高度超過 LAUNCH_ALT_AGL_M 累計滿 FLOWN_HOLD_MS 才算真的飛了。
// 沒飛過一律不准熔斷，並在起飛判定 10 s 後、低高度連續 5 s 時自動回到待發，之後真的發射才會重新判定。
constexpr uint32_t FLOWN_HOLD_MS       = 5000;
constexpr float    RESUME_DROP_M       = 25.0f;    // 斷電重開後，要再下降這麼多才准熔斷（分辨人在地面；模擬可擋到 ±120 Pa 的陣風）。
                                                   // 讀值突然跳掉又被接受之後也一樣（可能是氣壓計壞掉）

// ---------- 遠地點判定 ----------
constexpr float    APOGEE_VEL_MPS      = -1.0f;    // 濾波後速度低於此值
constexpr float    APOGEE_DROP_M       = 2.0f;     // 且高度低於最高點至少此值
constexpr uint32_t APOGEE_N            = 5;        // 連續樣本數

// ---------- 主傘熔斷 ----------
constexpr float    MAIN_DESC_VEL_MPS   = -1.0f;    // 必須正在下降
constexpr uint32_t MAIN_CONFIRM_N      = 15;       // 高度 ≤ 熔斷高度須連續 0.3 s（0.5 s 會在約 289 m 才通電，低於 VP-07 下限 290 m）
constexpr uint32_t FIRE_PULSE_MS       = 3000;     // 鎳鉻絲通電時間【待確認：地面燒斷測試 × 2 倍裕度】
constexpr uint8_t  FIRE_PULSES         = 2;        // 固定通電幾次，不看主傘開了沒（隊長 2026-12-25 審查：擺動會讓速度讀值短暫變慢，靠它判斷會漏掉補燒）
constexpr uint8_t  FIRE_BLIND_MAX      = 4;        // 量不到解保訊號時，最多照樣通電幾次。超過後要等訊號恢復才再通電
constexpr uint32_t FIRE_GAP_MS         = 1000;     // 兩次通電的間隔（第一次沒燒斷時，每多 1 s 主傘晚開約 20 m；隊長 2026-12-31 要求 150 m 以上張開，由 2.5 s 縮短）
// 最後一次通電後看下降速度，只寫進紀錄，不影響通電
constexpr uint32_t MAIN_CONFIRM_WINDOW_MS = 2500;  // 看多久
constexpr float    MAIN_OK_RATE_MPS    = 12.0f;    // 下降速度小於此值視為主傘已開（主傘下約 9 m/s、最快約 11.5 m/s；只有阻力傘約 20–23 m/s。未實測）
constexpr uint32_t MAIN_OK_N           = 10;

// ---------- 著陸判定 ----------
constexpr float    LANDED_VEL_MPS      = 0.8f;
constexpr uint32_t LANDED_HOLD_MS      = 5000;
constexpr uint32_t LANDED_MIN_FLIGHT_MS = 10000;
constexpr uint32_t LANDED_TIMEOUT_MS   = 600000;   // 起飛 10 分鐘後一律視為著陸（停止一切輸出）

// ---------- 感測器健康檢查（兩顆氣壓計各自判斷，用同一組門檻） ----------
constexpr float    BARO_P_MIN_PA       = 30000.0f; // 約 9 km，超出視為讀值錯誤
constexpr float    BARO_P_MAX_PA       = 110000.0f;
constexpr uint32_t BARO_FAIL_N         = 25;       // 連續 0.5 s 讀不到/不合理 → 判定失效
constexpr uint32_t BARO_STUCK_N        = 100;      // 連續 2 s 完全相同讀值 → 判定卡死
constexpr uint32_t BARO_RECOVER_N      = 50;       // 連續 1 s 正常才解除失效（飛行中也可解除：沒有計時備援，不能因短暫斷線永久放棄主傘）
constexpr uint32_t BARO_RETRY_MS       = 500;      // 讀不到時每隔多久重新初始化一次
constexpr float    SPIKE_GATE_M        = 40.0f;    // 單筆高度跳動超過此值先丟棄
constexpr uint32_t SPIKE_RESET_N       = 25;       // 連續丟棄 0.5 s 才接受新高度（避免拋傘火藥氣壓尖峰）。另一顆也要看到同樣的變化才接受
constexpr float    JUMP_VEL_SIGMA_MPS  = 50.0f;    // 接受新高度後，速度約 0.1 s 內照新讀值重新估計（沿用舊速度會以為還在下降）
// 兩顆互相比對：高度差超過「40 m ＋ 速度 × 0.15 s」（兩顆的反應快慢不同）並持續 0.5 s，就判定其中一顆失效。
// 錯的是讀值離開自己軌跡比較多的那顆；都沒離開時，是飛行中停著不動的那顆
constexpr float    BARO_SPLIT_M        = 40.0f;
constexpr float    BARO_SPLIT_S        = 0.15f;
constexpr uint32_t BARO_SPLIT_N        = 25;
constexpr float    BARO_STILL_MPS      = 2.0f;     // 一顆慢於此值…
constexpr uint32_t BARO_STILL_N        = 50;       // …連續 1 s（正常的在最高點附近也會有約 0.4 s 幾乎不動），而另一顆…
constexpr float    BARO_MOVING_MPS     = 10.0f;    // …快於此值 → 慢的那顆停住了
constexpr float    IMU_ACCEL_MAX_G     = 30.0f;    // ICM42688P 每軸 ±16 g，三軸合成最多 27.7 g；超出代表讀值錯誤
constexpr uint32_t IMU_FAIL_N          = 25;

// ---------- 卡爾曼濾波（高度/速度） ----------
constexpr float    KF_ACCEL_SIGMA      = 4.0f;     // 過程雜訊（m/s^2）
constexpr float    KF_BARO_SIGMA_M     = 1.0f;     // 量測雜訊（m）

// ---------- 地面 ----------
constexpr uint32_t GROUND_CAL_MS       = 2000;     // 開機地面校正時間
constexpr float    GROUND_TAU_S        = 30.0f;    // 待發時地面氣壓緩慢追蹤時間常數
constexpr uint32_t ARM_DEBOUNCE_N      = 10;       // 解保開關去彈跳（0.2 s）。插銷開關受衝擊瞬間跳開，短於這個時間會忽略

// ---------- A、B 兩板連線（團隊提案 2026-12-25 第 5.1 節） ----------
// 只有自己的兩顆氣壓計都失效時才用對方的高度。有任一顆能用就完全不看對方，所以對方傳錯資料也影響不到。
// 對方不能改本機的起飛判定、起飛後時間、35 s 限制，也不能讓本機判定著陸或回待發。
constexpr uint32_t LINK_BAUD           = 9600;
constexpr uint32_t LINK_PERIOD_MS      = 100;      // 每隔多久送一包
constexpr uint32_t LINK_LATENCY_MS     = 30;       // 送一包要 24 ms，加上等待迴圈，推算現在高度時補回來
constexpr uint32_t LINK_TIMEOUT_MS     = 600;      // 這麼久沒收到新資料，就當作沒有對方
constexpr uint32_t LINK_TRUST_MS       = 1000;     // 對方資料連續合理這麼久才採用
constexpr uint32_t LINK_TIME_DIFF_MS   = 6000;     // 兩板的起飛後時間最多差多少（斷電重開會少算 5 s）
constexpr uint32_t LINK_CLOCK_TOL_MS   = 300;      // 對方的時鐘和本機走的速度，累計最多差多少（擋住一直重複的舊資料）
constexpr float    LINK_STEP_KEEP      = 0.97f;    // 對方的高度變化要和它自己的速度相符。誤差累計約記 3 s…
constexpr float    LINK_STEP_TOL_M     = 15.0f;    // …最多差這麼多…
constexpr float    LINK_GRANT_TOL       = 0.5f;     // 剛要開始採用時，容許差只給上面的一半
constexpr float    LINK_STEP_TOL_S     = 0.10f;    // …再加速度 × 0.1 s
constexpr float    LINK_AGREE_M        = 100.0f;   // 自己的還能用時，順便比對對方：差超過 100 m ＋ 速度 × 0.5 s…
constexpr float    LINK_AGREE_S        = 0.5f;
constexpr uint32_t LINK_DISAGREE_MS    = 4000;     // …連續 4 s，之後就不採用（比「讀值卡死」的 2.5 s 長，免得自己壞了卻怪對方）
// 採用過之後中斷（斷線、讀值不合理）再恢復：新的高度要接得上中斷前的高度與速度，接不上就不再採用
constexpr float    LINK_JUMP_M         = 40.0f;    // 容許差：40 m ＋ 10 m/s × 中斷時間 ＋ ½ × 加速度 × 中斷時間²
constexpr float    LINK_JUMP_MPS       = 10.0f;
constexpr float    LINK_JUMP_MPS2      = 15.0f;    // 惰性上升、下降時
constexpr float    LINK_JUMP_BOOST_MPS2 = 90.0f;   // 中斷前還在上升時（可能在推力段）
// 斷電再開機後，紀錄可能是以前留下的（人在地面）：要先看到對方在 LAUNCH_ALT_AGL_M 以上累計 FLOWN_HOLD_MS，才准用對方的高度熔斷
constexpr uint32_t LINK_PAD_LOST_MS    = 2000;     // 待發時這麼久沒收到對方，蜂鳴器報連線異常

// ---------- 待發時的無線狀態廣播（ESP-NOW，只送不收；隊長 2027-01-01 不裝蜂鳴器） ----------
// 只在待發時開。一判定起飛就關，飛行中重開機也不開。無線壞掉不影響燒斷
constexpr uint8_t  STATUS_CHANNEL      = 1;        // 【待航電確認：狀態對照表寫 Ch 1，航電程式註解寫 Ch 11】
constexpr int8_t   STATUS_TX_POWER     = 8;        // 單位 0.25 dBm，8 = 2 dBm（最低檔）。隔著碳纖箭身收不收得到【待測】
constexpr uint32_t STATUS_PERIOD_MS    = 1000;
constexpr uint8_t  STATUS_MAX_CRASH    = 2;        // 連續當機重開這麼多次，這次開機就不開無線

// ---------- 飛行紀錄（存在主控晶片內部；飛行中只放記憶體，燒斷程序結束後才寫入） ----------
constexpr uint32_t LOG_CAP             = 2800;     // 最多幾筆（44 bytes 一筆，每秒約 10 筆，約 4 分鐘；飛行約 190 s）。記憶體不夠時自動減半

// ---------- 電源 / 迴路 ----------
constexpr float    VBAT_LOW_V          = 7.0f;     // 18350×2 串聯（2S）低電壓警告（3.5 V/顆）
constexpr float    CONT_OK_RATIO       = 0.5f;     // 熔斷迴路電壓 > 0.5×電池電壓 → 鎳鉻絲導通
constexpr float    TILT_WARN_DEG       = 30.0f;    // 上升段姿態偏離垂直超過此角度 → 記錄異常

// ---------- 掉電/重開機續航 ----------
constexpr uint32_t PERSIST_EVERY_MS    = 5000;     // 熔斷前每隔多久存一次起飛後時間（斷電重開時 35 s 才不會從頭算；之後也要存，兩板的時間才對得上）
constexpr uint32_t RESUME_STALE_MS     = 45000;    // 斷電重開後，這麼久都沒看到下降 25 m → 舊紀錄，人在地面：清掉紀錄，重新校正回待發（上升段最長約 26 s，要大於它）

} // namespace cfg

// ---------- 腳位：Rev 0.7 候選板，ESP32-S3-WROOM-1-N8（8 MB Flash，沒有 PSRAM） ----------
// IO6、IO10–13 在 Rev 0.7 沒有接（舊板的蜂鳴器和 SD 卡）
namespace pins {
constexpr uint8_t VBAT_SENSE  = 1;   // ADC1_CH0：電池分壓 100k/33k
constexpr uint8_t CONT_SENSE  = 2;   // ADC1_CH1：熔斷迴路（MOSFET 汲極）分壓 100k/33k
constexpr uint8_t ARM_SENSE   = 4;   // ADC1_CH3：解保開關後的電源分壓 100k/33k。插銷插著＝0 V，拔掉＝電池電壓
constexpr uint8_t FIRE_GATE   = 5;   // → 100Ω → Q1、Q3 AO3400A 兩顆並聯的閘極（10k 下拉）
constexpr uint8_t LED_STATUS  = 7;   // → 330Ω → 綠 LED
constexpr uint8_t SDA0        = 8;   // Wire  → 主氣壓計 BMP388（沿用去年腳位）
constexpr uint8_t SCL0        = 9;
constexpr uint8_t SDA1        = 43;  // Wire1 → ICM42688P 姿態儀＋副氣壓計 BME280
constexpr uint8_t SCL1        = 44;
constexpr uint8_t LINK_TXD    = 17;  // UART1 → 板上 1k → 對方 IO18。不反相
constexpr uint8_t LINK_RXD    = 18;  // UART1 ← 對方 IO17。用內部上拉。兩邊的地也只經 1k 相連
// GPIO3 不使用（開機 strapping 腳）；GPIO19/20 是 USB；GPIO48 是板上 RGB 燈（不使用）
constexpr float   DIVIDER_RATIO = (100.0f + 33.0f) / 33.0f;  // 4.03
}
