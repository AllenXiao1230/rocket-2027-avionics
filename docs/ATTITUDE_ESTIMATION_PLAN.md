# ICM-42688-P + LIS3MDLTR 姿態解算完整規劃

> 狀態：規劃草案，尚未核准進入飛行版
>
> 範圍：兩套獨立 Flight Computer 上的 ICM-42688-P 六軸 IMU 與 LIS3MDLTR 三軸磁力計，形成低飄移、可診斷的九軸姿態估測。
>
> 本文不改變目前韌體功能、不賦予任何致動權限，也不取代飛行測試與校準證據。

## 1. 結論與決策摘要

本系統的姿態解算應由每一台 ESP32-S3 Flight Computer **本機即時執行**；地面電腦只負責接收、顯示、記錄與離線重算，不能成為飛行中姿態的依賴。

V1 演算法選擇為「九軸 quaternion complementary AHRS + 靜止陀螺儀偏壓估測」：以 [xioTechnologies Fusion](https://github.com/xioTechnologies/Fusion) 的修訂 Madgwick / complementary AHRS 與 `FusionBias` 作為可評估的 MIT 授權候選實作。它不是直接移植 Linux MEKF，也不是讓磁力計在全飛行期間強制拉正航向。

核心原則如下。

| 決策 | V1 規劃 |
|---|---|
| 執行位置 | Main 與 Backup 各自在 ESP 上解算；PC 僅離線分析／可視化。 |
| 演算法狀態 | 以四元數為唯一姿態真值，Euler 角僅為顯示與遙測衍生值。 |
| 預測 | 每一筆有效 gyro sample 都必須推進 quaternion；加速度或磁場不可用時，不得停止 gyro propagation。 |
| 校正回授 | 加速度與磁力計回授各自獨立 gate；只有通過資料、運動與飛行階段 gate 時才加入。 |
| 靜止低飄移 | 僅在 `SAFE`、`READY` 與確認靜止的 `LANDED` 做 ZARU（zero-angular-rate update）與偏壓收斂。 |
| 飛行期策略 | `ASCENT` 至 `DESCENT` 的 V1 預設為純 gyro prediction；禁用 accel、mag 與 bias 學習，優先避免高加速度／電磁干擾造成錯誤修正。 |
| 航向語意 | 磁場實際通過 gate 且已融合時才是 `MAGNETIC`；未融合時只能報 `RELATIVE_YAW`，不可稱作絕對 heading。 |
| Main / Backup | 每台各自擁有感測器、校準、bias、AHRS state 與 health；peer 資料只可比對，不可覆寫本機狀態。 |
| 安全邊界 | 姿態資料不得成為 Local Recovery Decision 或任何部署／致動的唯一或直接輸入。 |

這是保守的第一版：先做到「輸出可信度可判讀、故障不擴大、資料能回放」，再以實飛資料決定是否在低動態下降段有限恢復重力回授，以及是否值得升級 MEKF。

## 2. 範圍、非範圍與現況

### 2.1 本規劃涵蓋

- ICM-42688-P 的加速度計與陀螺儀取樣、時間基準、飽和／FIFO 健康檢查。
- LIS3MDLTR 的辨識、資料擷取、硬鐵／軟鐵／安裝誤差校準與干擾 gate。
- 九軸 quaternion AHRS、靜止陀螺儀偏壓、飛行階段策略與 heading 語意。
- Main／Backup 的獨立性、遙測／SD 記錄、回放、台架與飛行驗證。
- 導入順序、驗收門檻，以及尚未決定的硬體與參數項目。

### 2.2 明確不在範圍內

- 不將姿態直接連到 parachute deployment、pyro、servo 或其他致動輸出。
- 不以地面站、筆電或網路提供飛行中即時姿態計算。
- 不假設 GNSS course、磁偏角或姿態能在垂直飛行時提供可靠絕對航向。
- 不在本文件直接定案飛行門檻數字；所有數值均須以最終 PCB、電源、天線、SD 與 recovery-load 組裝狀態量測後鎖定。

### 2.3 已知現況與必修正點

目前 Flight Computer 只讀 ICM-42688-P，核心 `AttitudeEstimator` 為六軸自訂 Madgwick 變體，輸入型別沒有磁場資料。現有實作在加速度為零或修正梯度為零時會提早返回，連 gyro integration 一併停掉；這在 ballistic／free-fall 或量測暫時失效時會凍結姿態，不能作為目標行為。

目前 ICM 設定為 `±16 g`、`±2000 dps`，但尚未完成可證實的 FIFO 時間戳、LIS3MDLTR 資料路徑、安裝矩陣、磁校準與九軸健康契約。現有 legacy 軸重排也不可直接延用；必須以治具驗證後遷移至本文定義的單一座標契約。

## 3. 系統與安全架構

每台 Flight Computer 是獨立 fault domain。Main 的失效不可使 Backup 失去自身姿態；Backup 的資料也不可被 Main 校準參數、時鐘或 AHRS state 污染。

```text
                 ┌────────── Main Flight Computer (ESP) ──────────┐
ICM-42688-P ────►│ IMU FIFO / timestamp / integrity                │
LIS3MDLTR ──────►│ MAG DRDY / calibration / integrity              │
                 │          │                                      │
                 │          ▼                                      │
                 │  mount transform + sensor calibration           │
                 │          ▼                                      │
                 │  phase-aware AHRS + local health                │
                 │          ├──► telemetry / SD log / display      │
                 │          └──► advisory cross-check only         │
                 └─────────────────────────────────────────────────┘

                 ┌───────── Backup Flight Computer (ESP) ─────────┐
ICM-42688-P ────►│ 同一管線，但感測器、設定、bias、state 均獨立      │
LIS3MDLTR ──────►│ 只輸出自身結果；不接受 Main 的 estimator state  │
                 └─────────────────────────────────────────────────┘

Ground computer ◄── RF telemetry / recorded data
                  顯示、記錄、離線回放；不提供飛行控制輸入
```

姿態估測可供遙測、任務分析、異常診斷與未來的健康交叉比對使用，但不得變更既有的 Local Recovery Decision 權限邊界。任何未來若要讓姿態參與飛行決策，必須另有明確的安全分析、故障樹、ADR、測試證據與功能變更紀錄；不屬於本規劃的默示結果。

## 4. 座標、單位與資料語意

先定義座標，再寫濾波器。所有程式、校準檔、遙測與分析工具必須使用同一份定義。

| 名稱 | 定義 | 約束 |
|---|---|---|
| `S_imu` | ICM 晶片原始座標 | 僅在 driver 邊界出現。 |
| `S_mag` | LIS 晶片原始座標 | 僅在 driver 邊界出現。 |
| `B` | 機體右手座標：`+X` 指向火箭鼻端、`+Y` 指向機體右側、`+Z` 向下 | 最終 PCB／裝配方向須以治具確認。 |
| `N` | Earth NED：North、East、Down | 導航層唯一地球座標。 |
| `q_NB` | 將 body vector 旋轉至 NED 的單位四元數 | 這是估測器唯一姿態狀態。 |
| 加速度 | m/s²；校正與 gate 可用 g 為顯示單位 | 資料契約必須標明單位。 |
| 角速度 | rad/s（內部）；dps 只用於設定／人類顯示 | 不可混用。 |
| 磁場 | µT（記錄與校準）；AHRS 可正規化方向 | 不可把 raw LSB 當場強。 |

固定轉換順序為：`raw sensor → 單位換算 → sensor calibration → mount rotation → B-frame sample → AHRS`。ICM 與 LIS 各自只允許做一次 mount rotation；禁止在 driver、校準器與 AHRS 重複交換軸或變號。

`roll`、`pitch`、`yaw` 從 `q_NB` 以 ZYX Euler 推導，僅作顯示。接近垂直時 yaw 的可觀測性很差，UI 和遙測須標示其 source／validity，而不是顯示看似精確的航向數字。

## 5. 感測器與取樣設計

### 5.1 ICM-42688-P

| 項目 | 規劃 |
|---|---|
| 角色 | 高速 gyro propagation 與 gravity 量測候選。 |
| 現況 FS | accel `±16 g`、gyro `±2000 dps`。維持與否要以預期角速度、飽和記錄與飛行資料確認。 |
| 初始 ODR | 先以 **200 Hz** 進行 bring-up 和 timing 驗證；可改為更高 ODR，但必須先證實 CPU、匯流排、FIFO、遙測及寫入餘裕。 |
| 取樣方法 | 固定 ODR、DRDY／FIFO 驅動；每筆 sample 具 sequence、實測時間基準、freshness、overrun 與 saturation 狀態。 |
| `dt` | 以每筆 sample 的硬體／DRDY 時間推得；禁止以主迴圈間隔作 `dt`。若 FIFO driver 無逐筆 timestamp，必須擴充 driver 或明確建立並驗證時間重建模型。 |
| FIFO 異常 | gap、overrun、sequence 跳號或不合理 `dt` 均不得被默默平滑；標示 health，並以受控方式重同步。 |

ICM driver 是否能提供可用的 packet timestamp 尚未證實，是 V1 的實作前置條件。只讀到一包資料不等於時間正確；必須測得 ODR 誤差、FIFO latency、burst 排程與中斷延遲。

### 5.2 LIS3MDLTR

| 項目 | Bring-up 目標 | 必須證實 |
|---|---|---|
| 身分 | `WHO_AM_I = 0x3D` | 每一塊板、每一台 FC 的 readback。 |
| 量程與模式 | `±4 gauss`、continuous-conversion、80 Hz、XYZ ultra-high-performance、BDU | 寄存器 readback、功耗與取樣率。 |
| 新資料 | 僅在 `ZYXDA` 時取用 XYZ | 不得重複餵入舊磁場樣本。 |
| 拒絕條件 | `ZYXOR`、`MROI`、bus error、飽和、失去 freshness 時拒絕該筆 | 對應 rejection reason 必須記錄。 |
| 匯流排與中斷 | I²C/SPI、位址、INT 腳、pull-up、與 ICM 是否共 bus | 以最終 PCB 原理圖與示波器／logic trace 確認。 |

LIS3MDLTR 的實際安裝方向、遠離電池／DC-DC／LoRa／SD／recovery load 的距離及最終介面，皆為硬體 TBD。Main 與 Backup 必須各有自己的磁力計與校準，禁止共用一顆或共用未驗證的校準矩陣。

## 6. 內部介面契約

驅動層只輸出可追溯的量測；navigation core 不應依賴 Arduino、I²C、GPIO 或全域時間函式。建議的語意如下（欄位名稱可依語言慣例調整）。

```text
ImuSample
  timestamp_us, sequence
  accel_mps2_B[3], gyro_radps_B[3]
  fresh, fifo_overrun, accel_saturated, gyro_saturated, timing_valid

MagSample
  timestamp_us, sequence
  field_uT_B[3]
  fresh, overrun, saturated, timing_valid, calibration_valid

AttitudeInputs
  imu: ImuSample                         // 每一筆有效 gyro 都必到達
  mag: optional fresh MagSample           // 新樣本才出現，絕不重複舊樣本
  flight_phase
  calibration_id, phase_policy

AttitudeEstimate
  timestamp_us, q_NB[4]
  roll_rad, pitch_rad, yaw_rad
  heading_source, heading_valid
  gyro_bias_radps[3], estimator_reset_counter

AttitudeHealth
  imu_status, mag_status, timing_status
  stillness, accel_correction_used, mag_correction_used
  rejection_reason_bits, quality, age_us
```

`heading_source` 至少定義為：`NONE`、`RELATIVE_YAW`、`MAGNETIC`、`TRUE_NORTH`、`GNSS_COURSE`。`TRUE_NORTH` 只可在有位置、時間、磁偏角模型版本與有效性時使用；`GNSS_COURSE` 只可在足夠地速與幾何條件下提供，且不能偽裝成 magnetometer heading。

## 7. 校準與靜止低飄移策略

### 7.1 校準檔

每一台 Flight Computer 保存獨立、具版本的 calibration bundle：

- `device_id`、PCB revision、sensor identity、校準時間、執行人員／程序版本。
- ICM gyro 的三軸 bias 與可選溫度模型。
- ICM accel 的 bias、scale 與三軸交叉軸項（若量測證據需要）。
- LIS hard-iron offset、3×3 soft-iron matrix、LIS-to-body mount rotation、參考場強 `B0`、校準殘差與姿態 coverage。
- `calibration_id`／hash，供 telemetry、SD 與回放關聯。

校準載入失敗、sensor identity 不符、矩陣不可逆、值超出物理範圍或校準過期時，該感測器必須進入 `INVALID_CALIBRATION`，而不是安靜採用預設值。

### 7.2 Gyro 初始偏壓與 ZARU

開機時「平均前 1000 筆」不等於可靠 bias。應使用聯合 stillness gate，只有在下列條件連續滿足時才允許估測／更新 gyro bias：

- flight phase 為 `SAFE`、`READY`，或已確認靜止的 `LANDED`；
- gyro norm、gyro variance／residual 均低；
- `| |a| - 1 g |` 與 accel variance 均低；
- IMU 無 overrun、saturation、時間 gap 或資料過期；
- 視窗持續時間足以排除手持、裝配震動與剛放下的暫態。

初始量測起點可使用 2–3 秒視窗、gyro `< 1.5–3 dps`、accel norm `0.95–1.05 g`，但這些只是 bring-up 起始值，不能直接當成飛行版常數。V1 可採 FusionBias 的靜止 bias 模組作內部 estimator，並以外層 phase／stillness gate 收緊它的適用範圍。

`ARMED` 時鎖定 mission copy 的 calibration 與 bias；不得寫 NVS、不得以飛行振動重估 bias。`LANDED` 後必須先重新達成 stillness 視窗，才可恢復收斂。任何背景學習的結果先留在 volatile state，只有在安全人工流程下才可提議更新持久校準檔。

### 7.3 Accelerometer 校準與 gate

accel 的工廠／台架校準採六面治具與重複量測，產出 scale、offset 與需要時的 cross-axis 誤差。濾波器的 accel correction 不是「每次都有加速度就使用」：它僅代表重力方向的候選量測。

通過條件至少包含 fresh、未飽和、時間正確、校準有效、加速度 norm 接近 `1 g`、低變異，以及相對目前預測重力的 innovation 合理。初始 gate 可從 norm `0.95–1.05 g`、gravity innovation `≤10°` 開始，再根據真機靜止、振動與飛行資料縮緊。gate 失敗時應略過該次 correction，**不是**停止 quaternion gyro propagation，也不是把無效向量當成有效重力。

### 7.4 Magnetometer 校準與 gate

磁校準必須在最終裝機狀態做三維 ellipsoid sweep，包含正常供電、RF 發射、SD 寫入與所有代表性 recovery-load 狀態。輸出為 hard-iron offset、soft-iron 3×3 matrix 與 sensor-to-body misalignment；只在 coverage 與殘差達標時接受。

磁場回授需同時滿足：新資料、無 overrun、未飽和、校準有效、場強接近該裝機校準的 `B0`、heading innovation 合理，以及 phase policy 允許。起始研究值可採場強距 `B0` 的 `±10%`、heading innovation `≤10°`，但最終門檻必須由每台 FC 的 EMI 與飛行資料決定。校準不能消除外部瞬變干擾，因此任何一次 gate 拒絕都要可從 log 還原。

## 8. AHRS 演算法與飛行階段策略

### 8.1 每筆 IMU 的處理順序

1. 驗證 IMU freshness、sequence、時間單調性、`dt` 範圍與 saturation。
2. 對 gyro／accel 套用校準與 mount rotation，得到 B-frame SI 單位資料。
3. **無條件以有效 gyro 和 measured `dt` 推進 `q_NB`**，並歸一化 quaternion。
4. 依 phase policy 與 accel gate 決定是否加入重力 correction。
5. 若有一筆新的、通過所有 gate 的 MagSample，依 phase policy 加入 heading correction；否則保持 `RELATIVE_YAW`。
6. 輸出 estimate、實際用到的 correction flags、rejection reasons、bias 與 health。

這裡的「無條件」是指感測器資料與時間本身有效時必須 propagation；陀螺儀飽和、FIFO gap 或不可能的 `dt` 則是明確故障，應標示、重同步與依失效策略處理，而不是假裝正常。

### 8.2 Fusion 候選的使用邊界

Fusion 的 AHRS、acceleration rejection、magnetic rejection 與 bias 模組適合做 V1 候選，因其演算法為低成本 quaternion complementary filter，且支援逐筆 sample period。不過，library 的預設 recovery／rejection 行為不能取代火箭的 phase policy：外層必須先判斷是否可提供 accel 或 mag 量測，flight phase 禁止時不得讓 library 自行重新啟用該回授。

導入時先將 library 包在專案自己的 navigation adapter 後面，建立固定資料契約與 golden replay tests；不得讓第三方 API 滲入 driver、flight、telemetry 或 recovery 模組。保留現有 estimator 作為暫時比較基線，待 log 比對通過再切換。

### 8.3 飛行階段表

架構基線採用 `SAFE → READY → ARMED → ASCENT → COAST → APOGEE → DESCENT → LANDED`。目前程式的 `kIdle`／`kPreflight` 是過渡名稱，導入時需明確 mapping，不能混用不同 state 語意。

| Phase | Gyro propagation | Accel correction | Mag correction | Bias／持久校準 | 輸出語意 |
|---|---|---|---|---|---|
| `SAFE` | 開啟 | 通過 static gate 時開啟 | 通過 static／mag gate 時開啟 | 可收斂 volatile bias；人工流程才可更新校準檔 | 可建立 magnetic heading。 |
| `READY` | 開啟 | 通過 static gate 時開啟 | 通過 static／mag gate 時開啟 | 可確認 bias；禁止未記錄的持久寫入 | 發射前 health 必須可判讀。 |
| `ARMED` | 開啟 | 僅靜止仍可信時可用；發現動態即關閉 | 預設關閉 | 鎖定 mission calibration/bias，不寫 NVS | 保留最後有效 source。 |
| `ASCENT` | 開啟 | 關閉 | 關閉 | 鎖定 | `RELATIVE_YAW`；quality 降為 propagation-only。 |
| `COAST` | 開啟 | 關閉 | 關閉 | 鎖定 | 同上。 |
| `APOGEE` | 開啟 | 關閉 | 關閉 | 鎖定 | 同上。 |
| `DESCENT` | 開啟 | 關閉（V1 保守） | 關閉 | 鎖定 | 同上；不得因低速猜測恢復。 |
| `LANDED` | 開啟 | 確認 stillness 後開啟 | 確認 stillness／mag gate 後開啟 | 只收斂 volatile bias | 重新收斂後才恢復磁航向。 |

V1 不在下降段使用 accel correction，是為避免開傘震動、繩索擺動、偏心轉動與磁干擾造成方向跳變。若日後實飛證據顯示某一低動態區間可靠，須以獨立 ADR 和 replay／HIL 量化比較後才可放寬。

## 9. 健康狀態、拒絕理由與失效降級

估測輸出不能只有 `valid=true/false`。每筆估測至少回報下列 health 面向，並保留 bitmask 與可讀列舉：

| 面向 | 例示狀態 | 行為 |
|---|---|---|
| IMU identity / bus | missing、read error、unexpected ID | 不更新；標記 IMU fault。 |
| timing | stale、non-monotonic、FIFO overrun、`dt` out of range | 不中途假造時間；重同步並記錄。 |
| range | gyro／accel saturation | 停止把該量測當 correction；保留 fault evidence。 |
| accel | invalid calibration、norm fail、variance fail、innovation fail、phase denied | gyro 繼續，略過 accel correction。 |
| mag | stale、overrun、saturation、field-strength fail、innovation fail、phase denied | gyro 繼續，heading 退為 `RELATIVE_YAW`。 |
| estimator | non-finite quaternion、norm fail、bias out of range、reset | 受控 reset、增加 counter、保留原因與前後 sample。 |
| calibration | ID mismatch、CRC/hash fail、matrix invalid、configuration mismatch | 使對應 sensor correction 無效，不靜默套用。 |

降級規則必須明確：缺少 LIS 或 LIS 被拒絕時，roll／pitch／yaw propagation 可繼續，但 yaw 是相對值；IMU timing 或 gyro 不可用時，姿態 quality 應顯示 `UNAVAILABLE`，而不是沿用過期 Euler 值假稱新結果。即使兩套姿態皆失效，也不可越過既有 recovery 安全邊界。

Main／Backup 的姿態差異可產生 `ATTITUDE_DISAGREEMENT` 診斷事件，但差異本身不允許將對方 state、bias 或 calibration 覆寫到本機。診斷訊息需帶兩側的 timestamp、source、quality 與 health，避免把不同階段／不同 quality 的輸出誤判成差異。

## 10. 遙測、儲存與離線重算

目前部署的 telemetry 是 v2；在 v3 schema 尚未批准前，不能假稱現有封包已有 raw magnetometer 或九軸狀態欄位。任何 v2 相容調整都必須保留既有 payload、CRC 與接收端行為。

依 raw-sensor 可追溯性原則，未來 v3／SD 記錄應納入：

- ICM raw／校正後 accel、gyro、sample timestamp、sequence、ODR／FS、FIFO overrun 與 saturation。
- LIS raw／校正後 magnetic field、fresh／overrun、identity、設定與資料時間。
- `q_NB`、衍生 Euler、gyro bias、AHRS reset counter、quality、heading source。
- stillness 結果、accel/mag correction-used flags，以及每個 rejection reason。
- calibration ID／hash、感測器 ID、firmware／estimator config version、flight phase。

Ground station 顯示必須把 `MAGNETIC`、`RELATIVE_YAW`、`TRUE_NORTH` 與 `UNAVAILABLE` 視覺區分；禁止只用一個名為 Heading 的數字掩蓋來源。離線 replayer 必須能從原始時間序列和 config 重新產生 estimate，用於比對新舊演算法與事故調查。

## 11. 導入里程碑

| 階段 | 交付物 | 通過條件 |
|---|---|---|
| P0：契約凍結 | 本文、座標圖、資料型別、錯誤碼、config schema 草案 | Main／Backup、frame 與 heading 語意經 review 一致。 |
| P1：硬體 bring-up | LIS driver、WHO_AM_I／設定 readback、DRDY/FIFO timing trace | 兩台 FC 各自連續記錄，無未解釋 bus／overrun。 |
| P2：資料品質 | raw logger、時間模型、六面 accel、gyro stillness、3D mag sweep | 校準 bundle 具 identity、coverage、殘差與 hash。 |
| P3：核心 AHRS | pure navigation adapter、9-axis estimator、health contract、golden replay | gyro-only 時 quaternion 不凍結；無效 correction 不可影響 propagation。 |
| P4：phase integration | phase policy、ARMED lock、telemetry／SD 狀態 | 注入每個 phase 的資料均符合表 8.3。 |
| P5：環境驗證 | 熱、振動、EMI、RF／SD／recovery-load、雙 FC isolation | 有原始 log 與可重現報告，門檻由資料定案。 |
| P6：飛行候選 | schema／ADR 審查、HIL、實飛 shadow comparison | 不改安全權限前提下，與基線比較結果符合 release gate。 |

每一階段先產生可審計資料與測試，再調參。P3 不得在 P1 的時間基準和 P2 的座標／校準仍未知時先行宣稱低飄移完成。

## 12. 驗證矩陣與 release gate

| 測試 | 目的 | 必要證據 |
|---|---|---|
| identity / register readback | 確認真實裝置與設定 | 兩 FC 的測試 log 與設定快照。 |
| 固定治具軸向 | 驗證 ICM、LIS 各自到 B-frame 的 rotation | 每軸正負方向均符合定義，無 legacy 軸猜測。 |
| 六面 accel | scale／offset 與 gravity direction | 校準殘差、重複性、溫度條件。 |
| 3D mag sweep | hard/soft iron 與姿態 coverage | raw scatter、ellipsoid fit、殘差、field gate 基準。 |
| 靜置 30–60 分鐘 | 低飄移與 ZARU 收斂 | yaw/roll/pitch drift、bias 曲線、stillness flags。 |
| 溫度 sweep | 檢查 gyro bias thermal drift | 溫度、bias、姿態誤差關聯。 |
| 振動／加速度注入 | 證明 accel gate 不會把動態當重力 | correction 必須被拒絕，gyro propagation 持續。 |
| RF／SD／recovery-load EMI | 證明 mag gate 對實機干擾反應正確 | 場強、innovation、rejection log。 |
| FIFO gap／bus fault／saturation | 驗證 fail-safe 資料語意 | 不合理 `dt`、health、reset／recovery trace。 |
| replay / HIL | 可重現與 phase policy | 同一 raw log 的 determinism 與預期 flags。 |
| Main / Backup isolation | 證明獨立 fault domain | 單邊 sensor 故障不改變另一邊 state。 |
| safety regression | 證明姿態無致動權限 | recovery 介面與輸出行為不因 estimator health 改變。 |

飛行候選 release gate 至少需滿足：所有測試有原始資料可回放；最終硬體組裝的校準有效；飛行階段 gate 有單元、整合與 HIL 證據；Main／Backup 獨立性已驗證；遙測能表達 source／health；以及沒有任何姿態輸出改變 recovery／actuation authority。數值誤差、飄移與延遲門檻待量測資料和任務需求共同定案，現階段標記為 TBD，不能用未測數字放行。

## 13. 未決項目與需簽核決策

| 項目 | 需要的決策／證據 | 擁有者／時點 |
|---|---|---|
| LIS 實體介面 | I²C/SPI、位址、INT 腳、pull-up、wire routing | PCB／bring-up 前。 |
| 安裝矩陣 | ICM 與 LIS 在 Main／Backup 各自的最終 orientation | 固定治具驗證前。 |
| 取樣與時間 | 最終 ODR、FIFO watermark、timestamp 來源、max gap | P1 timing trace 後。 |
| 磁干擾 | 天線、DC-DC、SD、電池、recovery-load 的距離與工作情境 | 最終裝機 EMI sweep 後。 |
| 校準門檻 | stillness、accel／mag norm、innovation、field-strength gate | P2／P5 實測後。 |
| 地磁真北 | 磁偏角來源、位置／時間、更新頻率與失效策略 | 需要 true heading 時另案決定。 |
| 下降段回授 | 是否允許低動態 parachute 段的 accel correction | 有飛行／HIL 證據與 ADR 後。 |
| v3 payload | 欄位、頻率、RF budget、CSV／SD contract | protocol review 後。 |
| 第三方導入 | Fusion 版本、license notice、vendoring／wrapper 策略 | 實作 PR 前。 |
| MEKF | 是否有明確精度需求、噪聲模型、CPU／stack 餘裕與飛行資料 | V1 完成並評估後。 |

## 14. 實作前後的不可違反條件

- navigation core 保持純運算模組；不得耦合 Arduino、I²C、GPIO、RF 或檔案系統。
- 所有時間、校準、frame 和 health 必須可從記錄重建；不可藏在未記錄的全域狀態。
- 未通過 gate 的 accel／mag 只會少一次 correction，不得中止有效 gyro propagation。
- 舊的 `IMU heading valid` 語意不得延用為絕對航向；輸出必須區分磁航向與相對 yaw。
- Main 與 Backup 不共享 estimator state、bias、校準或感測器輸入。
- `ARMED` 後不得自行寫入持久校準；任何修改都須在受控安全流程完成。
- 姿態健康、比較或估測結果不得直接觸發或抑制 recovery／actuation。

## 15. 參考資料

- [TDK ICM-42688-P Datasheet](https://invensense.tdk.com/wp-content/uploads/2021/06/DS-000347-ICM-42688-P-v1.5.pdf)
- [ST LIS3MDL Datasheet](https://www.st.com/resource/en/datasheet/lis3mdl.pdf)
- [ST AN3192: 3-axis magnetometer calibration and compensation](https://www.st.com/resource/en/application_note/an3192-3axis-magnetometer-calibration-and-compensation-stmicroelectronics.pdf)
- [xioTechnologies Fusion](https://github.com/xioTechnologies/Fusion)
- [Fusion AHRS implementation](https://github.com/xioTechnologies/Fusion/blob/main/Fusion/FusionAhrs.c)
- [Fusion gyro-bias implementation](https://github.com/xioTechnologies/Fusion/blob/main/Fusion/FusionBias.c)
- [GitHub 9-axis reference survey](research/icm42688-lis3mdl-9axis-github-reference.md)
- [ICM-42688-P 靜止低飄移 AHRS research](research/icm42688-lis3mdl-static-low-drift-ahrs.md)
- Repository ADR-0001（雙 Flight Computer fault domain）、ADR-0007（raw sensor telemetry）、ADR-0022（飛行規則與 gate）與 `CONTEXT.md`。
