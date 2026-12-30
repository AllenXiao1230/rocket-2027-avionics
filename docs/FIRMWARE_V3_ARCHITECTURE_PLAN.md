# Rocket 2027 新韌體系統架構與分期實作規劃書（Rev2 / Telemetry v3）

- **版本**：v1.0（`/grill-me` 決策定案版）
- **日期**：2026-12-29
- **硬體目標**：[rocket_main_smd_Rev2.eprj2](file:///Users/xuan/Documents/Projects/rocket/rocket-2027-avionics/PCB/rocket_main_smd_Rev2.eprj2)（`main_Rev2`、`power_Rev2`、`Cam&Mos_Rev2`、`Ground_Terminal_Rev2`）與獨立隔離之 `rocket_payload`
- **術語與規範基準**：[CONTEXT.md](file:///Users/xuan/Documents/Projects/rocket/rocket-2027-avionics/CONTEXT.md)、[code/AGENTS.md](file:///Users/xuan/Documents/Projects/rocket/rocket-2027-avionics/code/AGENTS.md)、[ATTITUDE_ESTIMATION_PLAN.md](file:///Users/xuan/Documents/Projects/rocket/rocket-2027-avionics/docs/ATTITUDE_ESTIMATION_PLAN.md)
- **狀態**：**Phase 1–4 軟體／韌體全數實作完成並通過編譯與自動化測試**（待實體 `main_Rev2` 手動飛線、硬體上板驗證與 HIL 雙簽；本文不宣告飛行資格）

> **重要安全聲明**：編譯通過、單元測試通過或本文定案，**皆不等於飛行資格、HIL 通過或發射許可**。現行 `main_Rev2` 單板雙 MCU 構型仍與最終飛行規範（ADR-0010／0025／0072）存在明確差異，詳見第 10 節追蹤清單。

---

## 1. 決策總覽與設計邊界（Decision Summary & Scope）

| 項目 | 定案內容 | 對應 ADR / 依據 |
| --- | --- | --- |
| **涵蓋範圍** | 全系統一體規劃：`main_flight_computer`、`backup_flight_computer`、`flight_core`、`protocol`（Telemetry v3 + Command v3）、`ground_receiver`、`apps/ground_station`（PyQt5）、`camera`（ESP32-CAM）、`payload`（POF 尾翼振動酬載） | ADR-0003 / 0005 / 0030 |
| **開發框架與排程** | PlatformIO + Arduino-ESP32 + **FreeRTOS 雙核心分流**（Core 1 固定頻率飛控／感測／安全；Core 0 通訊／LoRa／GNSS／SD），沿用 `RadioLib` 與既有 Unity `native` 測試基礎 | ADR-0003 |
| **目錄重構** | 拆分 `code/firmware/flight_core/`、`code/firmware/main_flight_computer/`、`code/firmware/backup_flight_computer/`；遷移完成後將舊單機 `code/firmware/flight_computer/` 封存至 `code/archive/` | ADR-0003 |
| **硬體目標範圍** | **僅鎖定現行 `main_Rev2` 單板雙 `ESP32-S3-WROOM-1-N16R2`（`C2913205`）** 及配套三板，簡化實作；**不預留**未來 ADR-0025 分板、硬體 Authority Latch 或異頻 Backup RF 抽象層 | 本次 `/grill-me` 決議（與 ADR-0010/0025/0072 差異見 §10） |
| **致動安全模式** | 完整實作 `RecoveryManager` 與 Servo PWM + MOSFET 閘控（含 **1 s 堵轉逾時斷電**），並以**編譯期安全旗標三級隔離**：預設 `BUILD_SAFETY_OBSERVE_ONLY`（`kInhibitObserveOnlyBuild` 永不解除）、受控 `BUILD_SAFETY_GROUND_TEST`、經 HIL 雙簽後方可啟用之 `BUILD_SAFETY_FLIGHT_LIVE` | ADR-0026 / 0073 |
| **雙機開傘與接管** | **雙 CO₂ 獨立冗餘＋主備故障接管**：Main (`U1`) 確認最高點即觸發 CO₂ #1（`PWM_M` / `Release_main`）；Backup (`U15`) 獨立估測高度，若 Main 正常則於自身確認最高點後延遲 `800 ms`（可調）觸發 CO₂ #2（`PWM_B` / `Release_backup`）；若透過雙機 UART 判定 Main 失能則 Backup 立刻接管不等待。主傘由獨立燒線系統執行，飛控僅於 `300 m AGL` / `125 s`（雙氣壓無效時）記錄觀測 | ADR-0015 / 0026 / 0077 |
| **上行與維護鏈路** | **三路並存、嚴格分權**：① 有線 USB-UART（Challenge-Response + 嚴格限定 `SAFE` 之 Wired-Only Safe GNSS Service）；② 半雙工 LoRa 上行（僅發射架 `SAFE`/`READY`/`GROUND_TEST` 短接收窗 + Challenge-Response + Dual Acceptance，起飛即硬關閉）；③ 地面專用 ESP-NOW 維護鏈路（僅診斷／校準／起飛前檢查，絕不承載 ARM／回收／GNSS 設定，**進入 `ARMED` 前強制關閉**） | ADR-0012 / 0013 / 0014 / 0016 / 0023 / 0041 |
| **遙測協定與配比** | **Telemetry v3 固定長度 104 bytes**（本機完整快照 86 B + 內嵌 `Peer Embedded Summary` 16 B + `CRC-16` 2 B，保留與 v2 相容之 5-byte 幀頭；SF8 airtime `79.49 ms`，5 Hz 佔空比 `39.7%`，保留切換 SF9 之長距退路）；Main 透過 LoRa `921.5 MHz / 500 kHz / SF8 / CR 4/5 / 22 dBm` 以**全速 5 Hz** 下傳，**每一幀同時攜帶 Main 完整感測／狀態與 Backup 最新狀態摘要**（不再切分時槽）；Backup 經雙機 Peer UART 以 10 Hz 更新狀態給 Main；若 Peer UART 逾時（>500 ms），Main 將該區塊標記 `peer_fresh = 0` 與遞增 `peer_age_20ms` 並拉高 `PEER_STALE`，Main 自身 5 Hz 下傳零影響；Backup 本機 50 Hz SD 仍記錄完整 104-byte `fc_id = BACKUP` 快照（其 `Peer Summary` 對稱記錄 Backup 看到的 Main 狀態） | ADR-0004 / 0005 / 0006 / 0007 / 0008 / 0076 |
| **機載 microSD** | 雙機各自以 **50 Hz 寫入固定長度二進位 v3** 紀錄（環形緩衝批次寫盤，隔離 SD 阻塞），附離線轉 CSV 工具 `v3_log_to_csv.py` | ADR-0006 |
| **GNSS 與導航姿態** | `MAX-M10S` 採 `UBX-NAV-PVT` 二進位（**10 Hz + Airborne `<4g` `DYNMODEL=8`**，Backup 經 `GPS_TX_B` 唯讀解析同串流）；姿態依 `ATTITUDE_ESTIMATION_PLAN.md` 導入 MIT 授權 xioTechnologies `Fusion`（修復自由落體凍結 bug；Main 9 軸／Backup 6 軸，靜止期 ZARU/Bias，飛升至下降純 gyro propagation）；高度沿用成熟 `AltitudeEstimator` Baro 濾波＋防音障尖峰門檻，預留 1D Kalman 介面 | ADR-0029 / 0032 / 0034 / 0038 / 0045 |
| **相機與電源選配** | 雙 ESP32-CAM 維持**上電即自動分段錄影（MJPEG-AVI + `index.csv`）**保底；`GPIO13`（來自 Main `MCP23017` `CAM_1/CAM_2`）改作**飛行事件同步脈衝**（ARM / Liftoff / Apogee-Drogue 立即切段並寫入事件標記）；`power_Rev2` `BQ25887` 採 `I2C_EXT` **選配探測**（有接則回報 2S 電量／狀態，未接不報錯） | 本次 `/grill-me` 決議 |
| **POF 酬載韌體** | 完全獨立自供電、零 RF、零航電連線；`ADS7253`（SPI 12-bit 雙通道同步，附內部 ADC 台架備援 HAL）+ 獨立 `ICM-42688-P`；**雙速率＋2 s 預觸發環形緩衝**（待命 50 Hz + RAM 保留最近 2 s 高速資料；起飛 `>3 g` 自動切入 **4 kHz 雙通道同步寫盤**，著陸靜止後降回 50 Hz）；ARM 後 append-only、自驗證 CRC-32 紀錄、環形重啟紀錄（含單調累計次數與 overflow flag） | ADR-0030 / 0033 / 0042 / 0043 / 0048 / 0056 / 0059 / 0062 |

---

## 2. 系統拓撲與目標目錄結構（System Topology & Canonical Layout）

### 2.1 系統架構拓撲

```mermaid
flowchart LR
    subgraph MainPCB["main_Rev2 (4L 單板雙 MCU)"]
        MAIN["Main FC (U1)\nESP32-S3-N16R2"]
        BKP["Backup FC (U15)\nESP32-S3-N16R2"]
        GPS["MAX-M10S (U4)\nUBX-NAV-PVT 10 Hz"]
        MCP["MCP23017 (U23)\nI2C_EXT 0x20"]
        LORA["E22-900M22S (U2)\n921.5 MHz SX1262"]
        MAIN <-->|"Peer UART2 230400\nHeartbeat + 狀態摘要 + Dual-ACK"| BKP
        GPS -->|"RX: GPIO48\nTX: GPIO47"| MAIN
        GPS -->|"RX-Only: GPIO48"| BKP
        MAIN -->|"I2C_EXT"| MCP
        MAIN -->|"SPI (GPIO35-42,45)"| LORA
    end

    PWR["power_Rev2\nBQ25887（Rev2 不跨板 I2C）"] -.->|"J_VBAT_SENSE → CN4 → ADC_IN"| MAIN
    CAM["Cam&Mos_Rev2\nDual ESP32-CAM + Servos"]
    MCP -->|"CAM_1 / CAM_2 脈衝\n(GPIO13)"| CAM
    MAIN -->|"Release_main / PWM_M"| CAM
    BKP -->|"Release_backup / PWM_B"| CAM

    GND_RX["Ground_Terminal_Rev2\nSX1262 半雙工收發器"]
    GS["Ground Station (PyQt5)\n雙機儀表板 + 授權控制台"]
    LORA <-->|"LoRa 5 Hz 下傳\n(每幀 Main 完整 + Bkp 摘要) / Pad 上行"| GND_RX
    GND_RX <-->|"USB Binary Frame"| GS
    MAIN <-->|"USB-UART0 (U25)\nSafe GNSS + 授權指令"| GS
    BKP <-->|"USB-UART0 (U14)\n診斷 / 紀錄下載"| GS
    MAIN <-.->|"ESP-NOW 地面維護\n(ARM 前強制關閉)"| GS

    subgraph Isolated["完全隔離 (ADR-0030: 無電源線/資料線/RF)"]
        PAY["POF Payload (rocket_payload)\nADS7253 4 kHz + ICM42688 + SD"]
    end
```

### 2.2 目標目錄結構（`code/`，依 ADR-0003 與 `code/AGENTS.md`）

```text
code/
├── protocol/
│   ├── schema/
│   │   ├── telemetry_v3.json          # Telemetry v3 唯一真源 (104 bytes，含對稱內嵌 Peer Summary 與 v2 相容 5B 幀頭)
│   │   ├── command_v3.json            # Command v3 + Challenge-Response 唯一真源
│   │   └── telemetry_v2.json          # 保留歷史／唯讀相容
│   ├── tools/
│   │   ├── generate_protocol.py       # 產生 C++ / Python 編解碼常數 (含 --check drift gate)
│   │   ├── check_schema.py
│   │   └── v3_log_to_csv.py           # 雙機 50 Hz 二進位 SD 紀錄離線轉 CSV
│   ├── cpp/TelemetryProtocol/         # 共用 C++ 協定庫 (v2 唯讀 + v3 編解碼 + HMAC/CRC)
│   ├── python/rocket_protocol/        # 共用 Python 協定庫
│   ├── golden_frames/                 # v2 / v3 / command_v3 黃金測試向量
│   └── tests/
├── firmware/
│   ├── flight_core/                   # 硬體無關 C++17 純邏輯靜態庫 + Unity native 測試
│   │   ├── library.json
│   │   ├── include/ & src/
│   │   │   ├── model/                 # TelemetryV3Snapshot, SensorSamples, FaultFlags
│   │   │   ├── navigation/            # AltitudeEstimator, AttitudeEstimator (Fusion), 1D KF 介面
│   │   │   ├── flight/                # FlightStateMachine, PeerEvaluator (Main Failure Model)
│   │   │   ├── recovery/              # RecoveryManager, RecoveryChannel, HardwareInterlock
│   │   │   ├── security/              # ChallengeResponseAuth, SessionWindow, CommandRouter
│   │   │   ├── attestation/           # MissionConfigAttestation, GnssAttestation, MismatchLatch
│   │   │   ├── peer/                  # COBS 雙機 UART 幀編解碼, DualAcceptanceCoordinator
│   │   │   ├── telemetry/             # TelemetryV3Builder (含對稱 PeerSummary 嵌入), LoRaScheduler (5 Hz 整合封包 + Pad RX 窗)
│   │   │   └── storage/               # BinaryV3RecordCodec (含 CRC-16/32 自驗證)
│   │   └── test/                      # Unity native 迴歸測試 (>= 80 test cases)
│   ├── main_flight_computer/          # Main (U1) 可部署專案
│   │   ├── platformio.ini             # env: rev2_observe_only / rev2_ground_test / rev2_flight_live
│   │   └── src/
│   │       ├── board/main_rev2_pins.h
│   │       ├── drivers/               # bmp580, icm42688_fifo, lis3mdl, max_m10s_ubx, mcp23017,
│   │       │                          # bq25887_opt, ds3231, lora_sx1262, servo_recovery, buzzer, water
│   │       ├── tasks/                 # FreeRTOS Core 1 / Core 0 任務
│   │       ├── comms/                 # peer_uart, usb_service, espnow_maint
│   │       ├── storage/               # sd_bin_logger (50 Hz ring buffer)
│   │       └── main.cpp
│   ├── backup_flight_computer/        # Backup (U15) 可部署專案
│   │   ├── platformio.ini             # env: rev2_observe_only / rev2_ground_test / rev2_flight_live
│   │   └── src/
│   │       ├── board/backup_rev2_pins.h
│   │       ├── drivers/               # bmp580, icm42688_fifo, max_m10s_ubx_rx_only, servo_recovery
│   │       ├── tasks/                 # FreeRTOS Core 1 / Core 0 任務
│   │       ├── comms/                 # peer_uart, usb_service, espnow_maint
│   │       ├── storage/               # sd_bin_logger (50 Hz ring buffer)
│   │       └── main.cpp
│   ├── ground_receiver/               # Ground_Terminal_Rev2 半雙工 SX1262 閘控收發器
│   ├── camera/                        # Cam&Mos_Rev2 MJPEG-AVI + GPIO13 事件同步脈衝
│   └── payload/                       # 獨立 POF 尾翼振動酬載韌體
│       ├── platformio.ini             # 禁用 Wi-Fi / BT
│       ├── src/                       # ads7253_spi / internal_adc_fallback, icm42688,
│       │                              # dual_rate_recorder, circular_restart_log, main.cpp
│       └── tools/decode_payload_log.py
├── apps/ground_station/               # PyQt5 雙機 v3 儀表板、授權指令台、有線 GNSS 維修、v2 唯讀回放
└── archive/                           # 封存舊單機 flight_computer/ 與不安全原型（禁止建置/部署）
```

### 2.3 依賴方向契約（承襲 `code/AGENTS.md`）

```mermaid
flowchart TD
    MAIN_APP["main / backup main.cpp & FreeRTOS tasks"] --> DRIVERS["board / drivers / comms / storage"]
    MAIN_APP --> CORE["firmware/flight_core (零 Arduino/RTOS 依賴)"]
    CORE --> PROTO["protocol/cpp/TelemetryProtocol (由 JSON Schema 產生)"]
    GS_UI["apps/ground_station UI (PyQt5)"] --> GS_APP["application / state"]
    GS_APP --> GS_PROTO["protocol/python/rocket_protocol"]
    GS_APP --> GS_TRANS["transport (Serial / ESP-NOW bridge)"]
```

- `flight_core` 禁止 `#include <Arduino.h>`、FreeRTOS 標頭、SPI/I2C/LoRa/SD 或 GUI。
- Ground Station UI 禁止直接解析 raw wire bytes；所有欄位長度、旗標與 CRC 必須來自 `generate_protocol.py` 產生檔。
- Production 專案禁止依賴 `diagnostics/` 或 `archive/`。

---

## 3. `Rev2` 實體硬體腳位與匯流排定址表（Verified Pinout & Gotchas）

以下資料直接擷取並核對自 `main_Rev2` 與 `Ground_Terminal_Rev2` 網表快取：

### 3.1 `main_Rev2` — Main Flight Computer（`U1`，`ESP32-S3-WROOM-1-N16R2` / `C2913205`）

| 子系統 | 訊號 / 網名 | `U1` 實體腳 | ESP32-S3 GPIO | 備註 / 極性 / 驅動要點 |
| --- | --- | :---: | :---: | --- |
| **USB-UART0** (`U25 CP2102N`) | `U0RXD` / `U0TXD` | 37 / 36 | `GPIO43` / `GPIO44` | Rev2 已修正 TX↔RX 交叉；`ARDUINO_USB_CDC_ON_BOOT=0` |
| **I2C_A** (`Wire`) | `SCL_A` / `SDA_A` | 19 / 20 | `GPIO11` / `GPIO12` | 400 kHz（錯誤時自動降頻至 100 kHz 復原） |
| **I2C_EXT** (`Wire1`) | `EXT_SCK` / `EXT_SDA` | 22 / 21 | `GPIO14` / `GPIO13` | `MCP23017` + 選配外接 `power_Rev2` `BQ25887` |
| **LoRa SPI** (`U2 E22-900M22S`) | `NSS / SCK / MOSI / MISO` | 28 / 29 / 30 / 31 | `35 / 36 / 37 / 38` | **嚴禁開啟 Octal PSRAM**（會佔用 GPIO35–37） |
| **LoRa 控制** (`U2`) | `NRST / BUSY / DIO1` | 32 / 33 / 34 | `39 / 40 / 41` | `TCXO=1.8 V`, `setCRC(true)`, `invertIQ(false)` |
| **LoRa RF 開關** (`U2`) | `TXEN / RXEN` | 35 / 26 | `42 / 45` | `R76` 10 kΩ 下拉；`setDio2AsRfSwitch(false)` + `setRfSwitchPins(45, 42)` |
| **SD SPI** (`CARD1`) | `SCK / MISO / MOSI / CS` | 12 / 11 / 13 / 14 | `8 / 18 / 19 / 20` | 獨立 SPI 匯流排，與 LoRa 實體分離 |
| **GNSS UART1** (`U4 MAX-M10S`) | `GPS_TX` (`U4.2 TXD` 經 `R4`) | 25 | **`GPIO48` (ESP RX)** | **極性實證**：網名以 `U4` 視角命名，Main 設 `RX=48` |
| **GNSS UART1** (`U4 MAX-M10S`) | `GPS_RX` (`U4.3 RXD` 經 `R5`) | 24 | **`GPIO47` (ESP TX)** | Main 設 `TX=47`；僅在 `SAFE` 有線維修時寫入設定 |
| **GNSS PPS** | `GPS_PPS` (`U4.4` 經 `R6`) | 23 | `GPIO21` | 時間對齊與 1 PPS 脈衝健康檢查 |
| **Peer UART2** (`U1 ↔ U15`) | `TX` / `RX` | 5 / 6 | `GPIO5` (TX) / `GPIO6` (RX) | 230400 baud；與 `U15` 交叉連接 |
| **安全插銷** | `MAIN_SAFE` | 38 | `GPIO2` | Active-LOW = `SAFE`（插銷插入）；HIGH = `READY/ARM` 物理允許 |
| **回收驅動** | `Release_main` / `PWM_M` | 7 / 15 | `GPIO7` / `GPIO3` | `Release_main` 控制 MOSFET 供電，`PWM_M` 輸出 50 Hz 伺服 PWM |
| **雜項 / 感測** | `ADC_IN` / `BUZZER` | 39 / 10 | `GPIO1` / `GPIO17` | 電池分壓 ADC / 電磁蜂鳴器（2.7 kHz） |
| **雜項 / 感測** | `Water_sense` / `Water_power` | 8 / 9 | `GPIO15` / `GPIO16` | 週期性脈衝供電偵測落水，避免電極電解腐蝕 |
| **雜項 / 感測** | `mag_sen` / `DS3231_SQW` / `RST` | 4 / 17 / 18 | `GPIO4` / `GPIO9` / `GPIO10` | 磁簧開關 / RTC 1 Hz 中斷與重置 |

**`U23 (MCP23017-E/SS, I2C_EXT 0x20)` 擴充腳位**：
- `GPA0 (p21)` → `CAM_2`（備援相機事件同步脈衝）
- `GPA1 (p22)` → `CAM_1`（主相機事件同步脈衝）
- `GPA2 (p23)` → `ICM_INT1`（主 IMU DRDY 中斷輸入）
- `GPA3 (p24)` → `GPS_INT`（`U4.5 EXTINT` 經 `R7`）
- `GPA4 (p25)` → `GPS_RST`（`U4.9 RESET_N` 經 `R10`，僅 `SAFE` 允許重置）

### 3.2 `main_Rev2` — Backup Flight Computer（`U15`，`ESP32-S3-WROOM-1-N16R2` / `C2913205`）

| 子系統 | 訊號 / 網名 | `U15` 實體腳 | ESP32-S3 GPIO | 備註 / 極性 / 驅動要點 |
| --- | --- | :---: | :---: | --- |
| **USB-UART0** (`U14 CP2102N`) | `U0RXD_B` / `U0TXD_B` | 37 / 36 | `GPIO43` / `GPIO44` | Rev2 已修正 TX↔RX 交叉；診斷與 SD 下載 |
| **I2C_B** (`Wire`) | `SCL_B` / `SDA_B` | 19 / 20 | `GPIO11` / `GPIO12` | 獨立感測匯流排（`ICM-42688-P` + `BMP580`） |
| **IMU 中斷** | `ICM_INT1_B` | 24 | `GPIO47` | 直接進 MCU 供 200 Hz DRDY 計時 |
| **SD SPI** (`CARD2`) | `SCK / MISO / MOSI / CS` | 12 / 11 / 13 / 14 | `8 / 18 / 19 / 20` | 獨立 microSD 紀錄 |
| **GNSS UART1** (唯讀) | `GPS_TX_B` (`U4.2` 經 `R4+R75`) | 25 | **`GPIO48` (ESP RX)** | **強制 `TX = -1`**，嚴禁驅動或寫入 GNSS |
| **Peer UART2** (`U15 ↔ U1`) | `TX` (網名) / `RX` (網名) | 21 / 22 | **`GPIO13` (RX) / `GPIO14` (TX)** | **關鍵交叉**：`U15` 以 `GPIO13` 接 `U1` 送出之 `TX`，以 `GPIO14` 回送至 `U1` 之 `RX` |
| **安全插銷** | `BACKUP_SAFE` | 10 | `GPIO17` | Active-LOW = `SAFE` |
| **回收驅動** | `Release_backup` / `PWM_B` | 23 / 35 | `GPIO21` / `GPIO42` | 獨立控制 CO₂ #2 供電與伺服 PWM |

### 3.3 `main_Rev2` I2C 位址對照表與 **P0 位址衝突警示**

| 匯流排 | 元件 | 硬體腳位 Strapping（實測網表） | 目前位址 | 目標位址 | 狀態 |
| --- | --- | --- | :---: | :---: | --- |
| `I2C_A` (Main) | `U5` (`ICM-42688-P`) | `p1 (AP_AD0) = SEN_3V3` | **`0x69`** | **`0x69`** | ✅ 原理圖已修正並同步 PCB 網路（舊 `GND` 短線已清，待手動補拉 `SEN_3V3` 走線） |
| `I2C_A` (Main) | `U8` (`DS3231MZ`) | 固定硬體位址 | **`0x68`** | `0x68` | 與目前 `U5` 直接撞位址 |
| `I2C_A` (Main) | `U7` (`BMP580`) | `p5 (SDO) = GND` | `0x46` | `0x46` | ✅ 正常 |
| `I2C_A` (Main) | `U9` (`LIS3MDLTR`) | `p9 (SA1) = GND` | `0x1C` | `0x1C` | ✅ 正常（`WHO_AM_I = 0x3D`） |
| `I2C_EXT` (Main) | `U23` (`MCP23017-E/SS`) | `A0 = A1 = A2 = GND` | `0x20` | `0x20` | ✅ 正常 |
| `I2C_EXT` (Main) | `BQ25887` (`power_Rev2`) | 固定硬體位址（Rev2 決議不跨板；`J_BQI2C` 僅台架除錯） | `0x6A`（待測） | `0x6A` / `0x6B` | ⚠ TI `SLUSD89B` p.27 `0x6A` vs p.29/31 `0x6B` 衝突，待實板 I²C Scan 確認（見 [REV2_HARDWARE_HANDOFF.md](hardware/REV2_HARDWARE_HANDOFF.md)） |
| `I2C_B` (Backup) | `U18` (`ICM-42688-P`) | `p1 (AP_AD0) = GND` | `0x68` | `0x68` | ✅ 無衝突（`I2C_B` 無 DS3231） |
| `I2C_B` (Backup) | `U22` (`BMP580`) | `p5 (SDO) = GND` | `0x46` | `0x46` | ✅ 正常 |

> **軟體防護**：`main_flight_computer` 預設探測 `ICM-42688-P` 於 `0x69`；若啟動時於 `0x69` 找不到但 `0x68` 回應非 DS3231 裝置（或讀寫異常），立即寫入 `FAULT_I2C_ADDR_CONFLICT` 並在 USB 診斷提示硬體飛線／Rev2.1 修正 `U5.p1 → SEN_3V3`。

### 3.4 `Ground_Terminal_Rev2` 與 `Cam&Mos_Rev2`

- **`Ground_Terminal_Rev2`**：`U1`（`ESP32-S3 SuperMini`）封裝腳號 `p1..p9` 依序對應 `U2 (E22-900M22S)` 之 `DIO1, BUSY, NRST, MISO, MOSI, SCK, NSS, TXEN, RXEN`。首次燒錄前須以實體板卡 silkscreen 核對 `p1..p9` 對應之真實 GPIO 編號填入 `ground_receiver_pins.h`，並強制設定 `setDio2AsRfSwitch(false)`。
- **`Cam&Mos_Rev2`**：`U1/U2`（ESP32-CAM）以 `GPIO13` 接收來自 `MCP23017` 的 `CAM_1/CAM_2` 同步脈衝；1-bit `SD_MMC` 僅佔用 `GPIO2 / 14 / 15`，與 `GPIO13` 無衝突。

### 3.5 `platformio.ini` Flash / PSRAM 重要禁令

- **必須設定**：`ESP32-S3-WROOM-1-N16R2`、`board_build.flash_mode = qio`、`board_upload.flash_size = 16MB`；PSRAM 使用 `qspi`（或直接停用 `PSRAM`，因飛控內部 SRAM 綽綽有餘）。
- **嚴禁設定**：任何 `opi` / `qio_opi` / `n16r8` 旗標（會佔用 `GPIO35/36/37` 導致 LoRa SPI 癱瘓）。

---

## 4. FreeRTOS 雙核心即時任務架構（Dual-Core RTOS Architecture）

### 4.1 任務配置表（Main 與 Backup 共用模型）

| 任務名稱 | 執行核心 | 優先權 | 週期 / 觸發 | Stack (Bytes) | WDT 納管 | 適用目標 | 核心職責 |
| --- | :---: | :---: | :---: | :---: | :---: | :---: | --- |
| `ImuAhrsTask` | **Core 1** | 5（最高） | `200 Hz`（5 ms / DRDY） | 6144 | ✅ | Main / Backup | 讀取 `ICM-42688-P`（Main 含 80 Hz `LIS3MDLTR`）→ 校正與座標轉換 → 執行 Fusion AHRS + 靜止 ZARU/Bias → 更新雙緩衝 `AttitudeState` |
| `FlightControlTask` | **Core 1** | 4（高） | `50 Hz`（20 ms `vTaskDelayUntil`） | 8192 | ✅ | Main / Backup | 讀取 `BMP580` → `AltitudeEstimator` → `FlightStateMachine` → `PeerEvaluator` → `RecoveryManager` + `HardwareInterlock` + 1 s 伺服堵轉斷電計時 → 產生不可變 `TelemetryV3Snapshot` 並送入雙緩衝與 SD 佇列 |
| `AuxSensorTask` | **Core 1** | 2（中低） | `10 Hz`（100 ms） | 4096 | — | 僅 Main | 讀 `ADC_IN`、脈衝讀取 `WAT_SEN`、`mag_sen`、`DS3231`、選配 `BQ25887`；管理 `MCP23017`（`CAM_1/2` 脈衝輸出）與 `BUZZER1` 狀態音 |
| `GnssTask` | **Core 0** | 3（中） | Event / UART RX | 4096 | ✅ | Main / Backup | `UBX-NAV-PVT` 狀態機解析；Main 支援 `SAFE` 有線寫入與驗證，Backup 嚴格唯讀並產出本地 `gnss_qual_flags` |
| `PeerUartTask` | **Core 0** | 4（中高） | Event / 20 Hz tx | 4096 | ✅ | Main / Backup | COBS + CRC-16 雙機 UART 訊框（230400 baud）：互傳心跳（20 Hz）、健康／Attestation、Backup 狀態摘要（供 Main 嵌入 LoRa）與 Dual Acceptance 指令轉發 |
| `LoRaTask` | **Core 0** | 3（中） | 200 ms slot（5 Hz） | 6144 | ✅ | 僅 Main | SX1262 非阻塞 **5 Hz 單一排程**（每幀 104 B 同時含 Main 完整狀態與最新 Backup 狀態摘要；`SAFE`/`READY`/`GROUND_TEST` 每 200 ms slot 剩餘 ~120.5 ms 開啟短 RX 窗，**起飛後硬關閉 RX**） |
| `UsbServiceTask` | **Core 0** | 2（中低） | Event / 10 Hz mirror | 6144 | — | Main / Backup | USB-UART0 二進位 v3 鏡像、Command v3 Challenge-Response 驗證、有線 `SAFE` GNSS 維修交易 |
| `EspNowMaintTask` | **Core 0** | 1（低） | Event / 按需啟動 | 4096 | — | Main / Backup | 地面維護診斷／校準查詢；**收到 `ARM_REQUEST` 時為強制前置關閉項目**（`esp_now_deinit()` + `WiFi.mode(WIFI_OFF)`） |
| `SdLoggerTask` | **Core 0** | 2（中低） | Ring buffer ≥ 4 KB / 250 ms | 8192 | — | Main / Backup | 批次寫入 50 Hz 二進位 v3 紀錄至 microSD；每 250 ms `flush()`，寫入失敗僅立旗標並重試，絕不阻塞 Core 1 |

### 4.2 同步機制與記憶體安全原則

- **零動態配置**：進入飛行主迴圈後嚴禁使用 `malloc` / `new` / Arduino `String`；所有 UART、LoRa、SD、COBS 緩衝區均為靜態定長陣列。
- **跨核心資料傳遞**：
  - 高頻狀態快照（`ImuAhrs → FlightControl`、`Gnss → FlightControl`、`FlightControl → LoRa/USB/Peer`）：使用 `xQueueOverwrite`（深度 1）或 `portMUX_TYPE` 保護之雙緩衝結構，保證無鎖撕裂（tear-free）與零阻塞。
  - `FlightControl → SdLogger`：使用深度 `64` 的 `xQueueSend(..., 0)` 環形佇列（約 1.28 s 緩衝），若 SD 滿載或拔卡僅遞增 `sd_drop_count`，絕不等待。
- **飛行中斷電重啟復原**：沿用並擴充 `RTC_NOINIT_ATTR` + NVS `1 Hz` checkpoint（含魔數 `RK27`、CRC-32、`flight_state`、`liftoff_confirmed`、`altitude_zero_m`、`flight_elapsed_ms`、`drogue_ch_state`、`config_mismatch_latch`），避免異常重置後重複觸發或遺失時間基準。

---

## 5. 通訊協定規範（Telemetry v3 & Command v3）

### 5.1 Telemetry v3 — 固定長度 **104 Bytes** 完整狀態快照（含對稱內嵌 Peer 摘要與 v2 相容 5B 幀頭，`protocol/schema/telemetry_v3.json`）

編碼契約：**Little-Endian**、Sync `A5 5A`、`version = 3`、`total_length = 104`、`CRC-16/CCITT-FALSE`（多項式 `0x1021`、初值 `0xFFFF`，涵蓋 offset `0..101`）。保留與 v2 完全相同的前 5-byte 幀頭（`sync[2] + version[1] + total_length[1] + msg_type[1]`），方便地面端單一串流解析器自動區分 v2（64 B）與 v3（104 B）。

| 區塊 | Offset | Size | 型別 | 欄位名稱 | 說明 |
| --- | :---: | :---: | :---: | --- | --- |
| **Header** (14 B) | 0 | 2 | `bytes` | `sync` | 固定 `0xA5 0x5A` |
| | 2 | 1 | `u8` | `version` | 固定 `3`（與 v2 通用 5-byte 幀頭相容） |
| | 3 | 1 | `u8` | `total_length` | 固定 `104` |
| | 4 | 1 | `u8` | `msg_type` | `0x01` = Complete Status Snapshot |
| | 5 | 1 | `u8` | `fc_and_boot` | 高 2 bits=`fc_id`（`1=MAIN, 2=BACKUP`）、低 6 bits=`boot_session_id`（`0..63`） |
| | 6 | 4 | `u32` | `sequence` | 單調封包序號 |
| | 10 | 4 | `u32` | `uptime_ms` | 本地開機毫秒數 |
| **Time & Attestation** (12 B) | 14 | 4 | `u32` | `utc_unix_s` | RTC / GNSS UTC 時間戳 |
| | 18 | 2 | `u16` | `mission_cfg_rev` | Mission Configuration Revision ID |
| | 20 | 2 | `u16` | `manifest_hash16` | Manifest 雜湊低 16 bits（兩機 Peer UART 仍比對完整 32-bit） |
| | 22 | 1 | `u8` | `gnss_expected_cfg_id` | 不可變 GNSS 預期設定 ID（`0..255`） |
| | 23 | 1 | `u8` | `gnss_qual_flags` | bitmask：Main 驗過／Bkp 唯讀驗過／Mismatch／Lock |
| | 24 | 1 | `u8` | `authority_and_state` | 高 4 bits=`authority_state`、低 4 bits=`flight_state`（`0..7`, `15=ABORT`） |
| | 25 | 1 | `u8` | `ch_states` | 高 4 bits=`main_ch_state`、低 4 bits=`drogue_ch_state` |
| **Recovery, Fault & Validity** (10 B) | 26 | 2 | `u16` | `local_inhibit_bits` | 完整 16-bit 本地硬體／軟體互鎖位元 |
| | 28 | 2 | `u16` | `fault_flags` | 16 項核心故障旗標（IMU/BARO/MAG/GNSS/SD/LoRa/I2C/PEER/CFG/INHIBIT/BROWNOUT/STALL 等） |
| | 30 | 1 | `u8` | `last_event_code` | 最新回收／故障事件代碼 |
| | 31 | 1 | `u8` | `last_event_seq` | 最新事件循環序號（`0..255`） |
| | 32 | 2 | `u16` | `valid_flags` | 16 項感測群組有效性 bitmask |
| | 34 | 2 | `u16` | `src_heading_quat_flags` | 高度來源、`heading_source`、安全建置模式、Smallest-Three 省略分量索引（2 bits）、`peer_health` 摘要 |
| **Raw Sensor Snapshot** (38 B) | 36 | 6 | `3×i16` | `accel_raw_mg[3]` | 機體座標加速度（mg，`±32.767 g`） |
| | 42 | 6 | `3×i16` | `gyro_raw_ddeg_s[3]` | 機體座標角速度（0.1 °/s） |
| | 48 | 6 | `3×i16` | `mag_raw_0p1uT[3]` | 磁力計（0.1 µT，Backup 填 invalid sentinel） |
| | 54 | 2 | `u16` | `baro_press_2pa` | 氣壓（`2 Pa` 步階，`0..131,070 Pa`，`0xFFFF`=invalid） |
| | 56 | 2 | `i16` | `baro_temp_cdeg` | 溫度（`0.01 °C`） |
| | 58 | 4 | `i32` | `gps_lat_e7` | 緯度（`1e-7 deg`） |
| | 62 | 4 | `i32` | `gps_lon_e7` | 經度（`1e-7 deg`） |
| | 66 | 2 | `u16` | `gps_alt_dm_off` | GNSS 高度（偏移 `-500 m`、`0.1 m` 步階，涵蓋 `-500.0..+6,053.4 m`，`0xFFFF`=invalid） |
| | 68 | 2 | `i16` | `gps_vel_d_cms` | 垂直向下速度（cm/s） |
| | 70 | 2 | `u16` | `gps_speed_cms` | 水平地速（cm/s） |
| | 72 | 1 | `u8` | `gps_sats_fix` | 高 2 bits=`fix_type`、低 6 bits=`sat_count` |
| | 73 | 1 | `u8` | `bq_and_aux_sense` | `bq_present` + 充電狀態 + 落水／磁簧狀態 |
| **Derived Nav & Power** (12 B) | 74 | 2 | `u16` | `alt_agl_dm_off` | 相對高度（偏移 `-500 m`、`0.1 m` 步階，`-500.0..+6,053.4 m`，`0xFFFF`=invalid） |
| | 76 | 2 | `i16` | `vel_z_cms` | 估測垂直速度（cm/s） |
| | 78 | 6 | `3×i16` | `q_nb_s3[3]` | Smallest-Three 單位四元數（無損壓縮，精度約 `0.002°`，索引見 offset `34`） |
| | 84 | 2 | `u16` | `battery_mv` | 電池電壓（mV；`bq_present=1` 時回報 `BQ25887 VBAT`，否則回報 `ADC_IN`） |
| **Peer Embedded Summary** (16 B) | 86 | 1 | `u8` | `peer_flags` | bit 0=`peer_present`、bit 1=`peer_fresh`（`<500 ms`）、bit 2=`peer_cfg_match`、bit 3=`peer_gnss_match`、bit 4=`peer_dual_accept`、bits 5..7=`peer_fc_id`（`2=BACKUP`, `1=MAIN`） |
| | 87 | 1 | `u8` | `peer_authority_and_state` | 高 4 bits=`peer_authority_state`、低 4 bits=`peer_flight_state` |
| | 88 | 1 | `u8` | `peer_ch_and_gnss` | 高 4 bits=`peer_drogue_ch_state`、低 4 bits=`peer_gnss_qual_flags` |
| | 89 | 1 | `u8` | `peer_age_20ms` | 距上次合法 Peer UART 幀之時間（`20 ms` 步階，`0..5,080 ms`，`255`=逾時／未收到） |
| | 90 | 2 | `u16` | `peer_boot_and_seq` | 高 4 bits=`peer_boot`（`0..15`）、低 12 bits=`peer_seq`（`0..4095`） |
| | 92 | 2 | `u16` | `peer_inhibit_bits` | Peer 完整 16-bit 本地互鎖位元（含 `BACKUP_SAFE` readback） |
| | 94 | 2 | `u16` | `peer_cfg_rev` | Peer Mission Configuration Revision ID（空中直讀版本號） |
| | 96 | 2 | `u16` | `peer_fault_flags` | Peer 16 項核心故障旗標 |
| | 98 | 2 | `u16` | `peer_alt_agl_dm_off` | Peer 獨立相對高度（偏移 `-500 m`、`0.1 m` 步階，`-500.0..+6,053.4 m`，`0xFFFF`=invalid） |
| | 100 | 2 | `i16` | `peer_vel_z_cms` | Peer 獨立垂直速度（cm/s） |
| **Checksum** (2 B) | 102 | 2 | `u16` | `crc16` | `CRC-16/CCITT-FALSE`（覆蓋 offset `0..101`） |

**LoRa Airtime 預算驗算**（Semtech SX1262 實算，`921.5 MHz / BW 500 kHz / SF8 / CR 4/5 / Preamble 8 / CRC on`）：
- `104 B` 封包精確空中時間為 **`79.49 ms`**。
- 總率 **5 Hz**（每 200 ms 一包）：TX 佔空比 **`39.7%`**，發射架階段（`SAFE`/`READY`/`GROUND_TEST`）每個 slot 保留 **`120.5 ms`** 供半雙工 `Command v3` 短接收窗使用；若外場需退守 **SF9 / 500 kHz** 換取 `+2.5 dB` 距離裕度，airtime 僅 **`143.62 ms`**（5 Hz 佔空比 `71.8%`），仍具完整運作空間。
- **對稱 Schema 設計優勢**：Main 下傳與 SD（`fc_id = 1`）的 `Peer Embedded Summary` 內嵌 Backup 狀態；Backup 本機 50 Hz SD（`fc_id = 2`）的 `Peer Embedded Summary` 則對稱內嵌 Main 狀態，維持單一固定 Schema 並便於事後雙機接管時序分析。

### 5.2 Command v3 — Challenge-Response 與 Dual Acceptance（`protocol/schema/command_v3.json`）

```mermaid
sequenceDiagram
    participant GS as Ground Station
    participant MAIN as Main (U1)
    participant BKP as Backup (U15)

    GS->>MAIN: CHALLENGE_REQ (source_id, cmd_type)
    MAIN->>BKP: Forward CHALLENGE_REQ (Peer UART)
    BKP-->>MAIN: Backup Nonce + Counter
    MAIN-->>GS: CHALLENGE_RESP (session_id, nonce_m, nonce_b, ttl_ms)
    Note over GS: 使用預共享金鑰計算 HMAC-SHA256 截斷 64-bit MAC<br/>綁定 cmd_type + params + nonces + counter
    GS->>MAIN: SIGNED_CMD (ARM / GROUND_TEST / DISARM / ...)
    MAIN->>MAIN: 驗 MAC / Nonce / 時效 / Pre-Arm Gate / 關閉 ESP-NOW
    MAIN->>BKP: Forward SIGNED_CMD (Peer UART)
    BKP->>BKP: 獨立驗 MAC / Nonce / 時效 / Pre-Arm Gate
    BKP-->>MAIN: BKP_ACK (ACCEPT or REJECT + reason_bits)
    Note over MAIN,BKP: Dual Acceptance：僅當雙方於 500 ms 內同時 ACCEPT 才生效
    MAIN-->>GS: DUAL_ACK (main_result, bkp_result, reject_reason)
```

**指令權限矩陣（Fail-Closed 原則）**：

| 指令類別 | `USB-UART` | `LoRa`（半雙工 Pad 窗） | `ESP-NOW`（地面維護） | 允許飛行階段 | 額外強制條件 |
| --- | :---: | :---: | :---: | --- | --- |
| `ARM_REQUEST` | ✅ | ✅ | ❌ | `READY` | Challenge-Response + Dual Acceptance + `MAIN/BACKUP_SAFE=HIGH` + Config/GNSS Match + ESP-NOW 已關閉 |
| `DISARM_REQUEST` | ✅ | ✅ | ❌ | `ARMED` / `READY` | Challenge-Response + Dual Acceptance |
| `GROUND_TEST_ENTER` / `ACTUATE` | ✅ | ✅ | ❌ | `SAFE` / `GROUND_TEST` | 僅限 `BUILD_SAFETY_GROUND_TEST` 編譯目標 + Challenge-Response |
| `GNSS_CONFIG_WRITE` | ✅ | ❌ | ❌ | **僅 `SAFE`** | Wired-Only + Service Inhibit Consistency（ADR-0041）；寫完由 Main 驗證並重跑 qualification |
| `RTC_SYNC` | ✅ | ✅ | ❌ | `SAFE` / `READY` | 合法時間範圍檢查 |
| `MAINT_DIAG_PEEK` / `CAL_READ` | ✅ | ❌ | ✅ | `SAFE` / `READY` / `GROUND_TEST` | 絕無寫入控制權限；`ARMED` 前 ESP-NOW 硬關閉 |
| **任何上行指令** | ❌ | ❌ | ❌ | **`ASCENT` 以後** | **起飛確認即硬關閉上行指令窗（ADR-0016）** |

---

## 6. 飛行狀態機、雙 CO₂ 冗餘與安全互鎖

### 6.1 飛行狀態轉換圖

```mermaid
stateDiagram-v2
    [*] --> SAFE
    SAFE --> READY: "MAIN_SAFE & BACKUP_SAFE = HIGH"
    READY --> SAFE: "插銷插回 (LOW)"
    SAFE --> GROUND_TEST: "授權測試 (僅 GROUND_TEST build)"
    GROUND_TEST --> SAFE: "測試逾時或手動退出"
    READY --> ARMED: "Dual Acceptance + Pre-Arm Gate 全數通過"
    ARMED --> SAFE: "Disarm 或插銷插回"
    ARMED --> ASCENT: ">3 g 持續 100 ms 或 Vz > 10 m/s"
    ASCENT --> READY: "12 s 內未達 40 m (防碰撞誤觸發)"
    ASCENT --> APOGEE: "Vz < -0.5 m/s 持續 500 ms (或 25 s fallback)"
    APOGEE --> DESCENT: "AGL >= 2500 m 持續 500 ms (或逾時觸發 CO2)"
    DESCENT --> LANDED: "AGL < 30 m 且 |Vz| < 5 m/s 持續 500 ms"
    SAFE --> ABORT: "致命硬體故障"
    READY --> ABORT: "致命硬體故障"
```

### 6.2 關鍵飛行門檻參數表（承襲 2026-12-29 決議）

| 參數 | 數值 | 說明 |
| --- | :---: | --- |
| `liftoff_accel_g` / `hold_ms` | `3.0 g` / `100 ms` | 起飛初步判定 |
| `liftoff_confirm_altitude_m` / `hold_ms` | `40 m AGL` / `5000 ms` | 防發射架碰撞鎖存（`liftoff_confirmed`） |
| `false_liftoff_revert_ms` | `12000 ms` | 誤觸發自動退回 `READY` |
| `apogee_vertical_speed_mps` / `hold_ms` | `-0.5 m/s` / `500 ms` | 最高點偵測 |
| `drogue_min_relative_altitude_m` / `hold_ms` | `2500 m AGL` / `500 ms` | 阻力傘最低高度保護（V12 最低彈道 2843 m） |
| `second_drogue_delay_ms` | **`800 ms`**（可調） | Main 正常時，Backup 延遲觸發 CO₂ #2 之時間 |
| `apogee_fallback_ms` / `drogue_fallback_ms` | `25000 ms` | 雙氣壓失效時自起飛起算保底展開 |
| `main_max_relative_altitude_m` / `fallback` | `300 m AGL` / `125 s` | 獨立主傘燒線遙測觀測門檻 |
| `landing_max_alt_m` / `vz` / `hold_ms` | `30 m` / `5 m/s` / `500 ms` | 著陸判定（恢復靜止 ZARU 並停止高速事件） |
| `servo_stall_cutoff_ms` | **`1000 ms`** | 伺服致動後硬切斷 MOSFET 供電防燒毀 |

### 6.3 雙 CO₂ 冗餘與 Backup 故障接管邏輯（`PeerEvaluator`）

- **Main 正常（`PEER_OK`）**：
  1. Main 確認最高點並達條件 → 立即執行 CO₂ #1（`Release_main` ON → `PWM_M` 目標角 → 1000 ms 後切斷 `Release_main` → `LOCKED_OUT`）。
  2. Backup 獨立確認最高點並達條件 → 啟動 **`800 ms` 延遲計時** → 執行 CO₂ #2（`Release_backup` ON → `PWM_B` 目標角 → 1000 ms 後切斷 `Release_backup` → `LOCKED_OUT`）作雙重保險。
- **Main 異常（`Main Failure Model` 成立）**：
  - 嚴格區分 `PEER_STALE`（UART 心跳逾時 > 500 ms）與 `CONFIG_MISMATCH_LATCH`（ADR-0069/0070：首次不符即鎖存至任務結束，單獨 mismatch 不構成 takeover，但與 `PEER_STALE`/故障證據合併時成立）。
  - Backup 確認自身 `Recovery-Capable` 且判定 Main 失能時 → 狀態轉入 `BACKUP_TAKEOVER`，一旦自身確認最高點，**跳過 800 ms 延遲立即觸發 CO₂ #2**。

### 6.4 編譯期安全旗標三級隔離（`RecoveryManager`）

`RecoveryChannel` 狀態機完整實作：`INHIBITED → AVAILABLE → REQUESTED → COMMAND_EXECUTED → LOCKED_OUT`。
1. **`BUILD_SAFETY_OBSERVE_ONLY`（預設 build target）**：`kInhibitObserveOnlyBuild` 永遠置位，編譯期移除 PWM/MOSFET 實際拉高程式碼，僅記錄邏輯事件。
2. **`BUILD_SAFETY_GROUND_TEST`**：僅允許在授權之 `GROUND_TEST` 狀態下對指定單通道執行受限測試脈衝，離開測試立即強制回到 `INHIBITED`。
3. **`BUILD_SAFETY_FLIGHT_LIVE`**：須待硬體修復、台架連續測試與雙通道 HIL 雙簽完成後，方可使用該 target 編譯部署。

---

## 7. 感測器、九軸姿態與導航估測

### 7.1 感測器驅動契約

| 感測器 | 匯流排 / 位址 | 配置重點 | 健康 / 異常旗標 |
| --- | --- | --- | --- |
| `BMP580` (`U7/U22`) | `I2C_A/B 0x46` | OSR 設定達 ≥50 Hz、內建 IIR 濾波；發射場自動歸零；防音障壓力尖峰（`\|Δh/Δt\|` 合理範圍 gate） | `FAULT_BARO_STALE` / `SPIKE_REJECT` |
| `ICM-42688-P` (`U5/U18`) | `I2C_A 0x69` / `I2C_B 0x68` | `±16 g`、`±2000 dps`、**200 Hz ODR + FIFO/DRDY 時間戳重建**（禁止用主迴圈間隔當 `dt`） | `FIFO_OVERRUN` / `ACCEL_SAT` / `GYRO_SAT` |
| `LIS3MDLTR` (`U9`, Main) | `I2C_A 0x1C` | `WHO_AM_I=0x3D`、`±4 gauss`、80 Hz UHP、`ZYXDA` 讀取新值、BDU；裝機後 3D ellipsoid 硬/軟鐵校準 | `MAG_OVERRUN` / `INVALID_CAL` |
| `MAX-M10S` (`U4`) | `UART1`（115200/230400） | **`UBX-NAV-PVT` 二進位 10 Hz** + `CFG-NAVSPG-DYNMODEL = 8`（Airborne `<4g`）；Main `SAFE` 寫入驗證，Backup 唯讀解析 | `GNSS_NO_FIX` / `CFG_MISMATCH` |
| `MCP23017` (`U23`, Main) | `I2C_EXT 0x20` | `CAM_1/2` 同步脈衝、`GPS_RST`（僅 `SAFE`）、`ICM_INT1`/`GPS_INT` | `FAULT_IOEXP` |
| `BQ25887` (`power_Rev2`) | `I2C_EXT 0x6A`（選配，待 Scan `0x6B`） | 開機探測 ACK；存在則每 100 ms 讀 VBAT/充電狀態/NTC，**不存在僅清 `bq_present` 位元，不報錯** | `bq_status` bit 0 |

> `U5` 原理圖已於 2026-12-29 修正 `AP_AD0 → SEN_3V3`（`0x69`）並同步 PCB 網路，待手動補拉 `U5.1` 的 `SEN_3V3` 走線（見 §3.3 與 §10）。

### 7.2 姿態估測器（xioTechnologies `Fusion` 整合，依 `ATTITUDE_ESTIMATION_PLAN.md`）

- **座標契約**：`S_imu / S_mag → 校準 → 單次安裝旋轉 → B-frame (+X 鼻端, +Y 右側, +Z 向下) → q_NB (Earth NED)`。
- **修復既有自由落體凍結 bug**：每一筆有效 gyro 樣本**必須無條件推進 quaternion**，加速度或磁場無效時僅跳過回授校正，絕不停滯陀螺積分。
- **飛行階段策略**：
  - `SAFE` / `READY` / 靜止確認後之 `LANDED`：啟用 stillness gate（2–3 s 視窗）執行 `FusionBias`（ZARU 靜止偏壓收斂），並允許重力與磁場（僅 Main）回授校正。
  - `ARMED`：鎖定校準與 gyro bias，停止寫入與偏壓學習。
  - `ASCENT` → `DESCENT`：V1 保守策略為**純 gyro propagation**（禁用 accel/mag/bias 回授，避免高過載與電磁干擾拉歪姿態），明確標示 `heading_source = RELATIVE_YAW`（未融合磁力計時絕不偽稱磁北）。
- **高度估測**：沿用既有成熟 `AltitudeEstimator`（中位數 + 低通 + 防音障尖峰），並保留 `IAltitudeFilter` 抽象介面供後續評估 Baro + IMU 1D Kalman Filter。

---

## 8. 地面接收器、地面站、相機與 POF 酬載子系統

### 8.1 `ground_receiver`（`Ground_Terminal_Rev2`）

- 半雙工 `SX1262` 收發器（`921.5 MHz / 500 kHz / SF8 / CR 4/5 / 22 dBm`，`setDio2AsRfSwitch(false)` + 獨立 `TXEN/RXEN`）。
- 預設 **fail-closed 為純下行接收模式**；僅當主機端送入 CRC 正確的 `Command v3` 訊框，才於偵測到合法下行 slot 間隙切換 TX 發送一次並立即切回 RX。
- USB Serial 採 COBS/定界二進位透傳，**禁止輸出任何除錯文字**以免破壞地面站解析器。

### 8.2 `apps/ground_station`（PyQt5）

- 嚴格維持 `transport → protocol → application → UI` 分層；直接引入共用 `rocket_protocol` 解析 v3（並保留 v2 歷史紀錄唯讀回放）。
- 核心畫面與功能：
  1. **雙飛控並列儀表板**：Main / Backup 卡片（狀態、高度/速度、四元數 3D 姿態、電池/BQ25887、`PEER_OK/STALE`、`local_inhibit_bits`、`CFG_MISMATCH_LATCH`、`gnss_qual_flags` 紅綠燈）。
  2. **授權指令控制台**：二段式確認 + 顯示伺服器核發之 Nonce / TTL + `DUAL_ACK` 逐機結果紀錄。
  3. **Wired-Only Safe GNSS Service 工具**：僅偵測到實體 USB 直連且確認 `SAFE` + 硬體 inhibit 時開放按鈕。
  4. **ESP-NOW 地面維護分頁**：即時監看感測原始值與校準資訊。
  5. **離線工具**：整合 `v3_log_to_csv.py` 批次將雙機 50 Hz `.bin` 轉為帶標頭 CSV。

### 8.3 `camera`（`Cam&Mos_Rev2`）

- 保留現行上電即自動分段錄影（`10 fps VGA MJPEG-AVI` + 60 s 切段 + `index.csv`）作為保底機制。
- 新增 `GPIO13` 去彈跳事件脈衝偵測（透過脈寬編碼區分事件）：
  - `100 ms` 脈衝 → `EVENT_ARM`
  - `250 ms` 脈衝 → `EVENT_LIFTOFF`
  - `500 ms` 脈衝 → `EVENT_APOGEE_DROGUE`
- 觸發時安全結束當前 AVI 段落並立即開啟新段，同時於 `index.csv` 附加 `[event_name, uptime_ms, segment]` 標記，確保不漏錄且便於事後精準對齊飛行時間軸。

### 8.4 `payload`（`code/firmware/payload/`，POF 尾翼振動酬載）

- **完全隔離**：編譯期與開機強制關閉 Wi-Fi / BLE；無任何對外資料線或電源線。
- **感測硬體抽象**：`IPofAdc` 介面 — 正式支援 `TI ADS7253`（SPI 12-bit 雙通道同步取樣：量測光纖 + 參考光纖）；並提供內部 SAR ADC 台架備援實作以供 PCB 定案前開發驗證。
- **雙速率＋2 秒預觸發狀態機**：
  - `PAD_STANDBY`：以 **50 Hz** 連續寫入 SD 節省電力與空間，同時於內部 SRAM 維護 **4 kHz × 2 s 環形預觸發緩衝**（`8,000 × 2 ch × 2 B = 32 KB`，零 PSRAM 依賴）。
  - `ICM-42688-P` 獨立偵測起飛（`>3 g` 持續 `100 ms`）→ 先將 2 秒預觸發緩衝完整刷盤，接著切換至 **4 kHz 雙通道同步連續寫入**（`16 KB/s`，雙緩衝 DMA 批次寫卡）。
  - 確認著陸靜止（低加速度變化持續 30 s）後切回 `50 Hz`。
- **儲存容錯與自驗證紀錄**（ADR-0042 / 0043 / 0048 / 0056 / 0059 / 0062）：
  - 資料區塊固定格式：`magic (4 B) + seq (4 B) + timestamp_us (8 B) + sample_count (2 B) + mode (1 B) + flags (1 B) + samples[] + crc32 (4 B)`。
  - **Append-Only**：進入飛行階段後嚴禁 format / erase，重啟永遠開啟新檔續寫。
  - **環形重啟紀錄 `restart_log.bin`**：固定保留最新 `N = 64` 筆重啟／異常紀錄 + 單調遞增 `total_restart_count` + `overflow_flag` + `crc32`。
  - **獨立解碼工具**：`code/firmware/payload/tools/decode_payload_log.py`（自動忽略寫一半損毀的區塊並輸出 CSV/NumPy 供振動頻譜分析）。

---

## 9. 分期實作路線圖與驗收門檻（Phased Roadmap）

| 階段 | 核心交付項目 | 關鍵驗證指令 / 驗收門檻 |
| --- | --- | --- |
| **Phase 1：協定與核心** | 1. 建立 `telemetry_v3.json` (104 B，含內嵌 Peer Summary 與 v2 相容 5B 幀頭) 與 `command_v3.json` Schema<br>2. 擴充 `generate_protocol.py` 與 golden vectors<br>3. 建立 `firmware/flight_core/`（整合 `Fusion`、雙 CO₂ + `PeerEvaluator`、`RecoveryManager`、Challenge-Response、Attestation、Binary Codec）<br>4. 擴充 Unity `native` 測試覆蓋 ≥80 cases | `python3 protocol/tools/generate_protocol.py --check`<br>`python3 protocol/tools/check_schema.py`<br>`python3 -m unittest discover -s protocol/tests`<br>`pio test -d firmware/flight_core -e native`（**全部 PASS**，含自由落體姿態不凍結、800 ms 延遲、Main 失能立刻接管、Replay Attack 拒絕、v3 CRC 驗證） |
| **Phase 2：雙飛控上板** | 1. 建立 `main_flight_computer` 與 `backup_flight_computer`（三級安全 build env）<br>2. 實作 FreeRTOS 雙核心任務與所有 `main_Rev2` 驅動（`BMP580`/`ICM42688`/`LIS3MDL`/`UBX`/`MCP23017`/`BQ25887` 選配/`SX1262`/50 Hz SD/ESP-NOW 維護）<br>3. 封存舊 `code/firmware/flight_computer/` 至 `code/archive/` | `pio run` 全數 6 個 env 編譯通過（零警告）<br>上板確認：`U5` 修正 `0x69` 後 I2C 全掃描正常、`U4` UBX 10 Hz 雙機同步接收、`U1↔U15` UART 交叉無衝突、LoRa 5 Hz 整合封包（每幀同時含 Main 完整 + Backup 狀態摘要）與 Backup 拔除後 `peer_fresh=0`／`peer_age_ms` 遞增驗證、`ARMED` 前確認 ESP-NOW 已徹底關閉 |
| **Phase 3：地面端整合** | 1. 升級 `ground_receiver`（對齊 `Ground_Terminal_Rev2` + 閘控半雙工）<br>2. 升級 `apps/ground_station`（PyQt5 雙機 v3、授權指令台、有線 GNSS 維修、v2 唯讀回放）<br>3. 完成 `v3_log_to_csv.py` 轉檔工具 | `pio run -d firmware/ground_receiver`<br>`python3 -m unittest discover -s apps/ground_station/tests`<br>端對端台架測試：雙機遙測穩定顯示 ≥ 1 h、Challenge-Response `ARM`/`DISARM` 雙確認成功、起飛後確認 LoRa 上行指令硬拒絕 |
| **Phase 4：相機、酬載與整合測試** | 1. `firmware/camera` 新增 `GPIO13` 同步脈衝切段與 `index.csv` 標記<br>2. 建立 `firmware/payload`（雙速率 50 Hz/4 kHz + 2 s 預觸發 + 自驗證與環形重啟紀錄 + `decode_payload_log.py`）<br>3. 全系統 5 小時續航與故障注入驗證 | `pio run -d firmware/camera`<br>`pio run -d firmware/payload`<br>實測驗證：相機拔電不毀損前段 AVI 且同步標記準確；酬載模擬 >3 g 觸發完整保存前 2 s + 連續 4 kHz 波形無掉包；模擬重啟風暴驗證 `restart_log.bin` 單調計數與 CRC 完整性 |

---

## 10. 已知硬體／ADR 差異追蹤清單（Known Gaps & Bring-Up Checklist）

在進入 Phase 2 上板與投板前，必須逐項關閉以下項目：

1. **✅ [原理圖已修正／待手動拉線] `main_Rev2` `I2C_A` 位址衝突**：已將 `U5 (ICM-42688-P)` `p1 (AP_AD0)` 由 `GND` 改接 `SEN_3V3`（位址改為 `0x69`，避開 `U8 DS3231MZ` 的固定位址 `0x68`），並已同步至 `main_Rev2` PCB、移除舊 `GND` 短線 `e1277`；目前僅剩 `U5.1` 的 `SEN_3V3` 飛線待手動拉線。
2. **[上板必驗] `main_Rev2` 雙機 Peer UART 交叉線序**：`U1` 設 `TX=GPIO5, RX=GPIO6`；`U15` 必須設 `RX=GPIO13, TX=GPIO14`。首次上電須以示波器確認無雙輸出端對撞。
3. **[上板必驗] `U4 MAX-M10S` UART 極性**：已從網表確認 `U4.2 TXD` 連至 `U1.GPIO48` 與 `U15.GPIO48`（`R4/R75`），`U4.3 RXD` 連至 `U1.GPIO47`（`R5`）；軟體初始化務必使用 Main `RX=48, TX=47`、Backup `RX=48, TX=-1`。
4. **[上板必驗] `Ground_Terminal_Rev2` SuperMini 腳號映射**：核對實購 `ESP32-S3 SuperMini` 的 `p1..p9` 絲印與真實 GPIO 對應後，才可填入 `ground_receiver` 腳位檔並燒錄。
5. **[架構差異備忘] Rev2 與 ADR-0010 / 0025 / 0072 之差異**：本規劃依決議純針對現有 `main_Rev2` 單板雙 MCU 簡化實作，不含硬體獨立 Authority Latch、雙飛控分板與異頻 Backup RF；關於「雙向互監 vs. 單向硬體 Authority Latch」與 Rev2/Rev3 分板規劃，已開立 [Issue #29](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/29) 待 `@Jack6Zheng` 回覆。在正式進入 2027 FRR／`Flight Configuration Release Gate` 前，若決定改版至最終分板硬體，屆時須另案補齊上述硬體與對應韌體抽象層。

### 10.1 Stage 2 待辦清單（實板 Bring-Up 與 HIL 前升級）

Stage 1（安全衛生、CI、`cppcheck`、地面站效能與 v3/raw `.bin` 錄製、`shared_esp32` 去重複、`DualCmdCoordinator`、`PskStore` flight-live fail-closed）已於 2026-12-30 完成離線驗證；以下硬體相依項目待 Rev2 實板到位後逐項執行與驗證：

- [ ] `ICM-42688-P` 硬體 FIFO burst + `INT1` DRDY 時間戳重建（Main `U5` / Backup `U18`）
- [ ] `AttitudeEstimator` 接入 vendored xioTechnologies `Fusion` AHRS（搭配轉台／實機姿態驗證）
- [ ] `LIS3MDLTR` 升級 3×3 soft-iron 矩陣並自 NVS 載入實板磁場校準（`setCalibration()`）
- [ ] `BQ25887` 補齊 NTC 電池溫度暫存器讀取與保護門檻
- [ ] `Ground_Terminal_Rev2` `p1..p9` 實板絲印與 GPIO 映射確認
- [ ] 正式飛行 NVS PSK 佈建流程（`rk27_sec`/`cmd_psk`）與 `rev2_flight_live` fail-closed 實板驗證
- [ ] 舊版 `code/firmware/flight_computer/` 封存時機確認（封存前維持 48/48 v2 回歸通過）
- [ ] Rev2 實板 Bring-Up 與雙通道 HIL 簽核（`U5.1 SEN_3V3` 手動補線、Peer UART 交叉示波器確認、5 h 續航與故障注入）
