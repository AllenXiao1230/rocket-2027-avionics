# Rocket 2027 — Agent Working Agreement

本檔案適用於整個 repository。任何人或自動化 agent 修改本專案前，都必須先閱讀本檔案。

## 不可破壞的邊界

- 所有開發、搬移、清理與測試只可發生在 `rocket-2027-avionics/code` 副本。
- 不得修改 `/Users/xuan/Documents/rocket2026/code` 原始專案。
- 不得將 `.pio/`、`.venv/`、`__pycache__/`、`.DS_Store`、執行期 CSV／log 提交進版本控制。
- 不得使用會清除使用者未提交內容的 destructive Git 指令。
- 若功能行為、wire protocol、硬體 pin、狀態機、安全規則、建置方式或目錄責任有變更，必須在同一批變更中更新本檔案的「功能變更紀錄」。

## 安全邊界

- Rocket 2027 雙飛控（`main_flight_computer` / `backup_flight_computer` / `flight_core`）預設建置目標鎖定為 **`rev2_observe_only`**（`BUILD_SAFETY_OBSERVE_ONLY`）；`kInhibitObserveOnlyBuild` 在 ObserveOnly 建置中永不解除，編譯期移除所有致動/LEDC 輸出程式碼。`rev2_ground_test` / `rev2_flight_live` 僅得於硬體修復、台架連續測試與雙通道 HIL 簽核後使用。
- 舊版 `firmware/flight_computer/` 維持 ObserveOnly（GPIO21 非 arm 訊號、GPIO16/5/6 維持 inactive、`ActuatorController` 不新增硬體輸出 API）。
- **ADR-0078（#29、#31）** 採兩路本機獨立判定。Backup 不等待接管。保留雙端解保、實體 SAFE、致命故障和單次鎖定保護。
- **ESP-NOW 維護鏈路（`avionics#25` / `rocafarocket#58`）**：鎖定 Wi-Fi **Ch 1**（避開回收 Ch 11），於 `ARMED` 期間維持啟用並接受已驗簽 `DISARM_REQUEST`，直到 **`LAUNCH_CONFIRMED`** 才請求關閉，等待背景任務確認。

## Canonical architecture

```text
apps/ground_station/               PyQt5 雙機 v3 地面站與授權指令台（UI 不解析 wire bytes）
firmware/flight_core/              硬體無關 C++17 雙飛控核心庫
firmware/shared_esp32/             共用 ESP32-S3 驅動/儲存/ESP-NOW 基礎庫
firmware/main_flight_computer/     Rev2 Main (U1) 飛控韌體
firmware/backup_flight_computer/   Rev2 Backup (U15) 飛控韌體
firmware/ground_receiver/          LoRa 921.5 MHz 半雙工閘控收發器（v3/v2）
firmware/camera/                   OV5640 自動分段錄影 + GPIO13 事件同步
firmware/payload/                  隔離 POF 尾翼振動酬載韌體（12-22 腳位 / ADS8353）
firmware/flight_computer/          舊版 v2 單飛控基線（唯讀保留供回歸門檻）
protocol/                          Telemetry v2/v3 與 Command v3 schema、產生器、雙端庫
diagnostics/                       感測器、鏈路與工具型診斷
data/                              受控測試資料與 sample；runtime output 不提交
docs/                              架構、接線、安全與操作文件
archive/                           不再維護的 prototype／legacy 實作
```

## Dependency rules

- `protocol/schema/telemetry_v2.json`、`telemetry_v3.json` 與 `command_v3.json` 是各自 wire format 的唯一真源。
- Python 與 C++ generated constants 必須由 `protocol/tools/generate_protocol.py` 產生；不可手工複製 offset、flag 或 CRC 參數。
- Ground Station 必須使用共用 `protocol/python/rocket_protocol`，不可維護第二份 parser。
- Flight firmware 的依賴方向為：

```text
application/main
  -> drivers
  -> navigation
  -> flight
  -> telemetry
  -> storage
```

- `flight` 與 navigation 純核心不得依賴 Arduino、LoRa、SD、PyQt 或 GUI。
- telemetry 只建立 immutable frame；LoRa／UART 屬於 transport/driver。
- Ground Station 的依賴方向為 `transport -> protocol -> application -> UI`；application 不得 import PyQt。
- Production code 不得依賴 `diagnostics/` 或 `archive/`；`archive/unsafe_actuation/` 不得加入 workspace、include path 或 build script。

## Documentation contract

- 根目錄 `README.md` 必須提供目前 canonical layout、production data flow、驗證入口與三個 production firmware 的燒錄入口。
- 每個 deployable firmware README 必須列出 board/environment、build、upload、serial baud、pin/configuration prerequisite 與安全限制。
- `protocol/README.md` 必須指出 schema 真源、generated files、相容性與 drift gate；consumer README 不可另寫一份相互矛盾的 wire contract。
- `diagnostics/README.md` 與 `diagnostics/host_tools/README.md` 必須明確標示 diagnostic evidence 不等於 flight qualification。
- `archive/` 下每一份 README 都必須標示 non-production；unsafe actuation 與含 credentials 的 prototype 必須額外標示禁止部署。
- 文件內的命令預設從 repository root 執行；若必須切換目錄，要在同一段明示。
- 功能、pin、environment、baud、路徑、資料格式或安全規則變更時，相關 README 與本檔案必須在同一批變更更新。

## Protocol contract

- **Telemetry v3（現行主協定）**：104 bytes，sync `A5 5A`，version `3`，little-endian，CRC-16/CCITT-FALSE，Smallest-Three 四元數與 16-byte 對稱 `Peer Embedded Summary`；搭配 **Command v3**（Challenge-Response + Dual Acceptance HMAC-SHA256 `MAC64`）。
- **Telemetry v2（舊版相容）**：64 bytes，sync `A5 5A`，version `2`，僅保留於 `firmware/flight_computer/` 與地面站/接收器回放相容。
- `valid_flags` 未設時，對應欄位必須使用 deterministic sentinel；UI、地圖、state 與 CSV 不得把 sentinel 當成量測值，v3 16-bit `fault_flags` 亦不得截斷為 v2 8-bit `error_code`。
- Ground Station 對 duplicate/out-of-order frame 只更新 diagnostics，並依 `fc_id` 分流追蹤 `(boot_id, last_sequence)`，不得因雙機交錯觸發假 `boot_changes` 或覆寫 MissionClock。
- Ground Station 未明確辨識的 serial link 必須 fail closed 為 `LORA_GROUND_RECEIVER`（downlink-only）；舊版 ASCII `RTC_SYNC:` 僅限 v2 直接 UART，v3 一律使用已驗簽 Command v3 `RTC_SYNC`。

## Build and verification

在 repository root 執行（一鍵驗證入口）：

```bash
apps/ground_station/.venv/bin/python tools/run_all_checks.py --fast
apps/ground_station/.venv/bin/python tools/run_all_checks.py --fast --gui-smoke --coverage --lint
apps/ground_station/.venv/bin/python tools/run_all_checks.py --full
```

或分項手動執行：

```bash
python3 protocol/tools/generate_protocol.py --check
python3 protocol/tools/check_schema.py
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=protocol/python \
  python3 -m unittest discover -s protocol/tests -q
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=apps/ground_station:protocol/python \
  python3 -m unittest discover -s apps/ground_station/tests -q
/Users/xuan/.platformio/penv/bin/pio test -d firmware/flight_core -e native -e native_ground_test -e native_flight_live
/Users/xuan/.platformio/penv/bin/pio test -d firmware/camera -e native
/Users/xuan/.platformio/penv/bin/pio run -d firmware/main_flight_computer \
  -e rev2_observe_only -e rev2_ground_test -e rev2_flight_live
/Users/xuan/.platformio/penv/bin/pio run -d firmware/backup_flight_computer \
  -e rev2_observe_only -e rev2_ground_test -e rev2_flight_live
/Users/xuan/.platformio/penv/bin/pio test -d firmware/flight_computer -e native
/Users/xuan/.platformio/penv/bin/pio run -d firmware/flight_computer \
  -e esp32-s3-devkitc-1-n16r8
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver \
  -e esp32-s3-ground-receiver-uart0
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver \
  -e esp32-s3-ground-receiver-usb-cdc
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver \
  -e ground_terminal_rev2
/Users/xuan/.platformio/penv/bin/pio run -d firmware/camera
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s firmware/payload/tests -q
/Users/xuan/.platformio/penv/bin/pio test -d firmware/payload -e native
/Users/xuan/.platformio/penv/bin/pio run -d firmware/payload \
  -e payload_ads7253 -e payload_bench_internal_adc
git diff --check
```

燒錄必須使用對應 environment，並以 `pio device list` 確認 port；不得依檔名或上次使用結果猜測硬體：

```bash
/Users/xuan/.platformio/penv/bin/pio run -d firmware/flight_computer \
  -e esp32-s3-devkitc-1-n16r8 -t upload --upload-port /dev/cu.usbmodemXXXX
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver \
  -e esp32-s3-ground-receiver-uart0 -t upload --upload-port /dev/cu.wchusbserialXXXX
/Users/xuan/.platformio/penv/bin/pio run -d firmware/camera \
  -e esp32cam_ov5640 -t upload --upload-port /dev/cu.usbserialXXXX
```

## 變更本檔案的規則

每一項功能更動都要：

1. 更新受影響的架構、contract 或驗證命令。
2. 在下方新增一筆 `YYYY-MM-DD` 紀錄，說明「做了什麼、為什麼、如何驗證」。
3. 若只是 formatting、註解拼字或無行為的純搬移，可合併成同一筆紀錄。

## 功能變更紀錄

### 2026-07-30

- 建立 Rocket 2027 獨立副本；所有重整工作限制在副本內。
- 新增 production `firmware/ground_receiver`：使用與飛控一致的 LoRa PHY，驗證 v1/v2 application frame 後，以 binary-only UART/USB serial passthrough。
- 將 flight state machine、deployment criteria 與 actuator safety boundary 分離；加入 apogee hold、fallback 與 native regression tests。Actuator 維持 ObserveOnly。
- 建立 telemetry v2 canonical JSON schema、Python/C++ shared libraries、CRC-16、valid/source flags、boot ID、sequence、mixed-stream parser、golden vector與跨語言測試；flight 預設送 v2，receiver 同時接收 v1/v2。
- 新增 schema generator 與 `--check` drift gate；generated constants 現在包含完整 wire offsets，Python/C++ 預設不再把 sentinel 宣告為有效欄位。
- GPS position、altitude、speed、satellite count 與 course 改成獨立 validity/timeout；encode 失敗時不送出 frame 且不增加 sequence。已以 ESP32-S3 production build 驗證。
- Ground receiver 提供 UART0 預設與 native USB CDC 選用環境；兩個 environment 均已成功建置，實機須依 PCB connector 選擇。
- 修正 ObserveOnly interlock，使 `kInhibitObserveOnlyBuild` 無法被 caller-controlled runtime input 清除。
- 初始化本 `AGENTS.md`；後續所有功能更動必須同步記錄。
- 將飛控拆成 board pin map、battery/LoRa drivers、navigation、flight、telemetry 與 storage 邊界；`main.cpp` 只保留應用層協調與硬體 adapter。
- 抽出 altitude 與 attitude estimator：保留 barometer/GPS fallback、vertical-speed filter、Madgwick、yaw zero/hold 與 wrap-safe 時間差，並以 native tests 固定既有行為。
- 建立單一 `TelemetrySample -> TelemetryBuilder` validity/scaling 路徑；未配置實體回授的 servo 欄位保持 invalid，不再輸出假零值。
- 建立固定 26 欄、拒絕截斷的 CSV formatter 與 SD adapter；invalid/non-finite 欄位留空，write/flush failure 會使 storage health fail closed。第 4 點以 43 個 native tests 與 ESP32-S3 production build 驗證。
- 將 Ground Station 拆成 UI-independent `transport`、canonical protocol adapter、pure `application` 與 PyQt `ui`；保留 top-level compatibility wrappers，新增 architecture/operation 文件。
- Ground Station 現支援 mixed v1/v2、typed optional snapshot、boot/sequence diagnostics、stale-frame suppression、MissionClock 與固定 CSV；invalid/no-data 顯示 `UNKNOWN` 或 `---`，不再製造假零。`error_code=0xFF` 會保留完整 fault mask。
- Ground link 預設 downlink-only，diagnostic tools 不顯示無效的 link-policy selector；state upload 停用。Serial write failure 依序 `ERROR -> stop -> close -> DISCONNECTED`，UI 先停止 worker 再清 reference。第 5 點以 44 個 ground tests、protocol schema/tests 與 GUI import smoke 驗證。
- 新增 repository root `.gitignore`，清除副本中已追蹤或未追蹤的 `.pio`、`.venv`、`__pycache__`、bytecode、`.DS_Store`、runtime telemetry/diagnostic logs 與 patch leftovers；後續 build、test 與 operator run 只能產生 ignored artifacts。

### 2026-08-05

- 完成 canonical directory migration：production 移至 `firmware/`／`apps/`，硬體與 host 測試移至 `diagnostics/`，受控記錄移至 `data/`，歷史與不安全 prototype 移至 `archive/`，跨專案文件集中到 `docs/`。
- 將具有 energized `ARM/FIRE` 的 fuse-cutter prototype 隔離到 `archive/unsafe_actuation/` 並自 workspace/build 移除；Rocket 2027 production safety 仍維持 ObserveOnly。
- 修正 flight `lib_extra_dirs`、protocol schema checker、Ground Station shared-protocol root discovery、tests、diagnostic host imports、VS Code workspaces 與所有 current build/test 文件，使其不依賴 working directory 或舊路徑。
- Diagnostic telemetry terminal 改用 Ground Station typed pipeline，invalid/sentinel 欄位不再以工程數值輸出；這是與 production UI 相同的 validity boundary。
- Camera firmware 改用目前 ESP32 camera framework 的 `pin_sccb_sda`／`pin_sccb_scl` 欄位，移除 deprecated SCCB pin API warning；UART command/frame contract 不變。
- 完成最終驗證：schema/generated/golden-vector drift gate 通過；protocol 6/6、Ground Station 44/44、flight native 43/43 tests 通過；flight、ground receiver UART0／USB CDC、camera 與五個 diagnostic firmware 均成功建置。另通過 67 個 Python source AST、3 個 JSON、`git diff --check`、production dependency boundary 與 generated-artifact cleanliness 檢查；所有建置產物均在驗證後自副本移除。

### 2026-08-05 — 文件同步

- 依目前 canonical layout、PlatformIO environments 與安全 contract 全面更新 README；新增 root-level build/upload 入口、各 production target 的 port/BOOT/baud 說明、diagnostic 燒錄規則與 protocol README。
- 修正本檔案的原始專案唯讀路徑為 `/Users/xuan/Documents/rocket2026/code`，並新增 documentation contract，要求未來功能、pin、environment、baud、protocol、路徑與安全規則變更時同步更新 README 與 AGENTS。
- Archive 內的 PlatformIO boilerplate README 改為 non-production 警告，避免歷史 stub 被誤認為可部署目標；本次只變更文件，不改程式行為。

### 2026-08-05 — telemetry v2-only

- 移除 production protocol library、Ground Receiver、Ground Station parser、CSV diagnostics 與測試中的 v1 encode/decode／mixed-stream 相容路徑；LoRa 與 Flight UART 均維持傳送同一個 64-byte v2 frame，Ground Receiver 與 Ground Station 只接受該 frame。
- 更新 generated constants、wire contract、operator／firmware 文件與本規範，避免 v1 仍被誤認為可部署通訊格式。驗證須通過 schema drift gate、protocol／Ground Station regression、flight native tests、Ground Receiver production builds 與 `git diff --check`。

### 2026-12-23 — 對齊 2027 Student 3K 開傘邏輯與門檻

- 依 2027 Student 3K 定案基線更新 `firmware/flight_computer/include/flight/flight_state_machine.h`：`main_max_relative_altitude_m` 由 `500.0f` 改為 `300.0f`（符合 150–450 m AGL）；`liftoff_hold_ms` 由 `500` 改為 `100`；`main_fallback_ms` 由 `190000` 改為 `125000`（對應 1.10 m 阻力傘）且加上 `!inputs.altitude_valid` 閘門，不再與正常高度條件做 `OR`；維持 ObserveOnly 安全邊界不變。
- 補齊 `test_flight_safety` 回歸測試（新增 100 ms 起飛防抖、300 m 主傘高度與有效高度屏蔽 125 s 計時備援測試），並同步更新 `firmware/flight_computer/ARCHITECTURE.md`（45 項 native 案例）。
- 已通過 `generate_protocol.py --check`、`check_schema.py`、protocol 7/7、Ground Station 43/43、flight native 45/45、全部 4 個 firmware target 編譯與 `git diff --check`。

### 2026-12-29 — Phase 1：Protocol v3（104 B）/ Command v3 與 `firmware/flight_core`

- 依 `docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md` 定案新增 `protocol/schema/telemetry_v3.json`（固定 104 bytes、保留 v2 相容 5-byte 幀頭、Smallest-Three 四元數、16-byte 對稱 `Peer Embedded Summary` 含 `peer_cfg_rev`）與 `protocol/schema/command_v3.json`（Challenge-Response + Dual Acceptance 四類訊框），並擴充 `generate_protocol.py`、`check_schema.py`、黃金向量 `vectors_v3.json` 與離線轉檔工具 `v3_log_to_csv.py`；既有 v2 檔案與語意零變更。
- 新增零依賴 C++17 / Python 雙端編解碼庫（含純 C++17 `CryptoSha256` / `HMAC-SHA256`、`MixedTelemetryStreamParser` 與 34-byte canonical MAC64），以及硬體無關核心庫 `firmware/flight_core/`（`BaroAltitudeEstimator` 防音障尖峰、修復自由落體凍結之 `AttitudeEstimator`、角色感知雙 CO₂ `FlightStateMachine`、`PeerEvaluator`、編譯期三級隔離 `HardwareInterlock` + 1000 ms 堵轉斷電 `RecoveryManager`、`AttestationManager`、`ChallengeManager` / `CommandRouter`、COBS Peer UART 訊框、`TelemetryV3Builder`、`LoRaScheduler` 與 `BinaryV3Log`）。
- 維持既有 `firmware/flight_computer/` ObserveOnly 安全邊界不變；`flight_core` 預設建置環境鎖定為 `BUILD_SAFETY_OBSERVE_ONLY`，並另設 `native_ground_test` 與 `native_flight_live` 僅供編譯期隔離回歸驗證。

### 2026-12-29 — Phase 2：Rev2 雙飛控韌體（`main_flight_computer` 與 `backup_flight_computer`）

- 新增 `firmware/main_flight_computer/`（Main `U1`）與 `firmware/backup_flight_computer/`（Backup `U15`）兩個獨立 ESP32-S3-WROOM-1-N16R2 (`qio` 16 MB、**停用 OPI PSRAM**) PlatformIO 專案，透過 `symlink://` 明確連結 `FlightCore` 與 `TelemetryProtocol`；各具三個互斥編譯期安全環境（預設 `rev2_observe_only`、`rev2_ground_test`、`rev2_flight_live`），`ObserveOnly` 建置在編譯期移除所有致動/LEDC 輸出程式碼。
- `main_flight_computer` 依已驗證 `main_Rev2` 腳位表實作直接暫存器驅動（`BMP580` `0x46`、`ICM-42688-P` `0x69` 含 `0x68` 衝突探測、`LIS3MDLTR` `0x1C` 預設未校準禁止誤融合、`DS3231MZ` `0x68` 衝突自動停用、`MCP23017` `0x20` 含 `CAM_1/2` 脈寬同步、`BQ25887` `0x6A` 選配探測）、`MAX-M10S` `UBX-NAV-PVT`（`SAFE` 有線限定寫入驗證）、`E22-900M22S` 半雙工 `SX1262`（`setDio2AsRfSwitch(false)`、起飛硬關閉 RX）、COBS Peer UART2（`TX=5, RX=6`）、USB-UART0 純二進位鏡像、地面唯讀 ESP-NOW（`ARM` 前 `hardDisable()`）、50 Hz `/v3_main_XXXX.bin` SD 批次寫入與 `RTC_NOINIT`+NVS 1 Hz checkpoint。
- `backup_flight_computer` 零外部 registry 依賴，實作獨立 `I2C_B`（`ICM-42688-P` `0x68`、`BMP580` `0x46`）、嚴格唯讀 GNSS（`RX=48, TX=-1`）、**關鍵交叉 Peer UART2（`RX=13, TX=14`）**、6 軸姿態估測、Main 正常延遲 `800 ms` / `kBackupTakeover` 時 `0 ms` 立即接管之雙 CO₂ 邏輯、50 Hz 對稱 `/v3_bkp_XXXX.bin` SD 紀錄與斷電復原 checkpoint。註：目前 Peer UART `kChallengeRelay` 尚未轉發 `main_nonce[8]`，Backup 獨立完整 `MAC64` 驗簽列為 Phase 3/HIL 前待補強項目。
- 舊版 `firmware/flight_computer/` 依計畫保留至 Phase 3 地面站升級完成後再封存；已完成驗證：`main_flight_computer` 3 envs SUCCESS、`backup_flight_computer` 3 envs SUCCESS、`generate_protocol.py --check` / `check_schema.py` OK、`protocol/tests` 16/16、`apps/ground_station/tests` 43/43、`flight_core` 104/104、`flight_computer` 48/48。

### 2026-12-29 — Phase 3 & Phase 4：雙機 `MAC64` 閉環、地面端 v3、相機事件同步與 POF 酬載韌體

- **雙機獨立 `MAC64` 驗簽閉環**：`main_flight_computer` 的 Peer UART `kChallengeRelay` 擴充為 32 bytes 轉發 `main_nonce[8]`；`backup_flight_computer` 改以自身 `ChallengeManager::verifyAndConsume()` 獨立完成 HMAC-SHA256 `MAC64`、TTL、Session ID 與一次性 Counter 驗證。
- **Phase 3A（`firmware/ground_receiver/`）**：升級支援 `921.5 MHz / 500 kHz / SF8 / 22 dBm`、Telemetry v3 (104 B) + v2 (64 B) + Command v3 回覆轉發、新增 `ground_terminal_rev2` 環境（強制 `setDio2AsRfSwitch(false)`）；預設純下行 RX，僅在最近 `2000 ms` 內收到合法發射架 v3 幀（`TEST`/`SAFE`/`READY`）時才放行 Command v3 上行（fail-closed）。
- **Phase 3B（`apps/ground_station/`）**：`models.py` / `telemetry_pipeline.py` 支援單串流自動解複用 v2、v3（含 16-byte 內嵌 Peer Summary 與四元數轉歐拉角）及 `ChallengeRespV3`/`DualAckV3`；新增純 Python `command_v3_client.py`（Challenge-Response、Wired-Only `SAFE` GNSS 閘門、離線 v3 `.bin → CSV` 工具）；新增 PyQt5 `DualFcPanel` 與 `CommandV3Panel` 分頁，保留 `LORA_GROUND_RECEIVER` 為預設 fail-closed 模式。
- **Phase 4A（`firmware/camera/`）**：新增去彈跳 `GPIO13` 脈寬事件同步（`100/250/500 ms` → `EVENT_ARM`/`EVENT_LIFTOFF`/`EVENT_APOGEE_DROGUE`），觸發立即切段並於 `index.csv` 寫入事件標記與 `CAM_STATUS` 計數。
- **Phase 4B（`firmware/payload/`）**：新增完全隔離、零 RF（`btStop()`、無 Wi-Fi/BLE 標頭）之 POF 尾翼振動酬載韌體（`ADS7253` SPI 12-bit 雙通道同步 + 內部 ADC 台架備援、`ICM-42688-P` >3 g 觸發、靜態 `32,000 B` 2 s 預觸發 + `50 Hz / 4 kHz` 雙速率、Append-Only IEEE CRC-32 區塊、環形 `restart_log.bin` `N=64`），附離線解碼工具 `decode_payload_log.py` 與 Unity / Python 測試。
- 舊版 `firmware/flight_computer/` 仍維持原樣保留以通過所有 v2 回歸門檻，待使用者確認後再行封存。

### 2026-12-29 — Ground Station UI 強化、`0xE0` 維護回包與 v3 任務模擬器

- 新增 `EspNowMaintReply`（`A5 5A 03 E0`, 18 B）於 `telemetry_pipeline.py` 解複用並串接 `CommandV3Panel` 唯讀維護顯示區；於 `command_v3_client.py` 新增 `load_psk_bytes()` 與 `set_psk()`（至少 16 B，換鑰自動清舊 challenge，絕不 log 金鑰）及遮罩輸入／讀檔 UI。
- 於無頭 `ui/presentation.py` 新增紅綠燈樣式與 `evaluate_dual_fc_badges()` / `decode_v3_fault_flags()` / `decode_v3_inhibit_bits()` 並套用至 `DualFcPanel`；`PlotPanel` 擴充支援 Main/Backup 雙高度疊加曲線與 `reset()`。
- 新增 `apps/ground_station/tools/simulate_v3_stream.py`（支援 `--gui`、`--pty`、`--to-file`、`--inject-peer-stale`）與 `tests/test_v3_ui_and_sim.py`（總計 55 項地面站單元測試）。

### 2026-12-30 — 雙軸程式碼審查安全強化、Two-Phase Commit 與離線 `MapView`

- **`firmware/flight_core`**：
  - `HardwareInterlock` 新增 `allow_autonomous_inflight_recovery`：僅在飛行階段（`kAscent`/`kApogee`/`kDescent`）且開啟該旗標時略過 `peer_inhibit_mismatch`、`config_mismatch` 與 `gnss_unqualified`，避免 Main 失聯或 GNSS 失鎖時封鎖 Backup CO₂ #2 自主救援（地面與 `ObserveOnly` 邊界不變）。
  - `AttitudeEstimator` 修正 `heading_source`：僅在 `allow_corrections && mag_ever_fused_` 時回報 `kMagnetic`，飛行純陀螺積分階段改報 `kRelativeYaw`。
  - `TelemetryV3Builder` 修正 `peer_age_20ms` 改傳 `s.peer.present`（非 `s.peer.fresh`），`LoRaScheduler` 開放 `kArmed` 接收窗以便發射架 `DISARM`。
  - `ChallengeManager` 對 `psk == nullptr || psk_len < 16` fail-closed；`CommandRouter` 檢核 `kRtcSync` epoch 範圍 `[1704067200, 4102444800]`；`BaroAltitudeEstimator` 連續尖峰拒收逾 `stale_timeout_ms` 時清除 `altitude_valid` 並回落 GPS。
- **雙飛控、相機、接收端與酬載**：
  - Main／Backup `peer_uart` 新增 `kSubCmdCommit`（`0x03`, 9 B）；Backup 改為 Two-Phase Commit（驗證通過僅暫存 `PendingApprovedCmd`，收到 Main `kCommandCommit` 且在 `500 ms` 內才套用 `ARM`/`DISARM`/`TEST`）。
  - 雙飛控 `main.cpp` 修正 `g_state_mutex` 逾時 fail-closed、於 `kArmRequest` 強制呼叫 `g_attest.evaluatePreArm()`、**改於 HMAC 驗簽成功後才執行 `g_espnow.hardDisable()`**（消除未授權 DoS）、鎖存 `g_servo_stall_latched`、以精確布林值更新雙端 GNSS 合格狀態，並於 `espNowMaintTask` 填入 `gnss_qual_flags`。Main 另改以 `esp_random()` 初始化 `session_id`、以 `g_cam_pulse_queue` 與 `50 Hz` `auxSensorTask` 準確輸出 `100/250/500 ms` 相機同步脈寬、將 `RTC_SYNC` 寫入延後至 `auxSensorTask`，`g_gnss_config_req` 改為 `std::atomic<bool>`；Backup `UsbService` 堆疊升至 `6144 B`。
  - 雙飛控 `EspNowMaint` 改以 `SemaphoreHandle_t` 與 `std::atomic<bool>` 保護跨核心存取、限制 peer 上限為 4，並將 `0xE0` 維護回包升級為 **21 B 含 CRC-16/CCITT-FALSE**（`A5 5A 03 15 E0`）。`flight_checkpoint.cpp` 載入時驗證 `flight_state` enum 與 `isfinite(altitude_zero_m)`。
  - `firmware/camera` 改用 `IRAM_ATTR` `CHANGE` ISR 捕獲 `GPIO13` 脈寬；`firmware/ground_receiver` 允許 `kArmed` 發射架閘門、防止舊/重放 `sequence` 刷新閘門與覆寫待送槽位。
  - `firmware/payload` 將 `kBlockQueueDepth` 由 `16` 增至 `48`（容納全部 40 個 2 s pre-trigger 區塊）、依 `g_pretrigger.count()` 回推歷史 `timestamp_us`，並記錄 `g_sd_write_errors` / `g_queue_drop_count`。
- **協定工具與 Ground Station**：
  - `protocol/tools/v3_log_to_csv.py` 與 `command_v3_client.py::convert_v3_bin_to_csv()` 遮蔽所有無效欄位為空字串（零 sentinel 外洩）；`telemetry_pipeline.py` 與模擬器同步升級 `0xE0` 為 21 B CRC-16 驗證。
  - `CommandV3Client` 強制 `len(psk) >= 16` 並將 `ARM_REQUEST` 鎖定僅限 `READY`；`ui/presentation.py` 改自 `rocket_protocol` 匯入常數並新增 `format_heading_source()`；`DualFcPanel` 新增 `Heading Source` 徽章；`CommandV3Panel` 補上 `reset_session()`、nonce 前綴／TTL 顯示，並將 `_on_maint()` 納入連線政策檢核；`MainWindow` 於斷線/失敗時重置連線模式與 session，並動態顯示 `v3/v2` 封包數。
  - `map_view.py` 預設改用離線 Matplotlib 2D GPS 軌跡（避免 macOS `arm64` + Python 3.14 下 `PyQtWebEngine-Qt5 5.15.19` 建構崩潰，亦消除離線環境 CDN 依賴；可設 `ROCKET_FORCE_WEBENGINE=1` 切換）；`main.py` 將 `PyQtWebEngine` 設為選配。另新增 `rocket_ground_station/ui/qt_bootstrap.py`（並接入 `main.py`、`simulate_v3_stream.py`、`ui/__init__.py` 與本機 `.venv` site-packages startup hook）自動處理 macOS iCloud Drive FileProvider 對 `.venv` 反覆標記 `UF_HIDDEN` 導致 Qt5 `cocoa` 外掛載入閃退（`SIGABRT` / exit `134`）的問題，取代單次 `chflags`。
- **測試環境圓整**：
  - 將 Ground Station Python 3.14 虛擬環境遷至非 iCloud 目錄 `~/.venvs/rocket_gs`（`apps/ground_station/.venv` 改為 symlink），新增 `apps/ground_station/requirements-dev.txt`（`pytest`、`pytest-cov`、`ruff`、`mypy`）並於 `~/.venvs/rocket_gs` 配置 `rocket_workspace.pth`。
  - `firmware/camera/platformio.ini` 新增 `[env:native]` 與 `test/test_avi_writer/test_main.cpp`（4 項 Unity 測試驗證 RIFF/AVI header、0 fps fallback、chunk 與 `idx1`）。
  - 新增統一驗證腳本 `tools/run_all_checks.py`（支援 `--fast`、`--coverage`、`--lint`、`--strict`、`--cppcheck`、`--gui-smoke`、`--full`；所有快取導向 `/tmp` 以保持工作區乾淨）。
- **Stage 1 優化與缺口收斂（無硬體風險）**：
  - `firmware/camera/src/main.cpp` 徹底移除 Arduino `String` 動態配置，改用固定 `char` 緩衝與 `snprintf()` / `strcmp()`，消除長時間錄影 heap fragmentation 風險。
  - 新增 `code/pyproject.toml`（集中管理 `pytest` / `ruff` / `mypy`）與 `.github/workflows/ci.yml`；修復全部 4 處 `mypy` 錯誤、`ruff` 全部告警（含 `serial_worker.py` `S110` 改 debug log 與 `StrEnum`）及整合 Homebrew `cppcheck` 靜態分析。
  - Ground Station：`MapView` 改 `deque(maxlen=5000)` + 4 Hz 節流重繪、`PlotPanel` 加 `_dirty` 旗標、`TelemetryCsvLogger` 新增選用 `include_v3_columns` 與 `raw_bin_sidecar`（`MainWindow` 啟用並改 1 s / 狀態切換 `flush()`）；新增 `tests/test_gui_widgets.py` 補強 GUI widget 回歸測試。
  - 抽離共用 ESP32-S3 基礎庫 `firmware/shared_esp32/`（`EspNowMaint`、`FlightCheckpointStore`、分離 `write()`/`flush()` 1 s 且 NVS $O(1)$ 記憶檔號之 `SdBinLogger`，以及 `rev2_flight_live` 未佈建 NVS/`FLIGHT_PSK_HEX` 即 fail-closed 的 `PskStore`），移除 Main/Backup 共 12 個重複檔案。
  - 抽出純 C++17 `DualCmdCoordinator`（`MainDualCmdCoordinator` + `BackupTwoPhaseCommit`）與 `ChallengeManager::setPsk()` 至 `firmware/flight_core/`，並補齊對應原生 Unity 測試。

### 2026-12-30 — 全專案深度審查修復（Wave 1–3）

- **ADR-0017 與 ESP-NOW 政策對齊（`avionics#20` / `avionics#25` / `rocafarocket#58`）**：
  - `flight_core` 移除 Backup 800 ms 無條件雙發（改為僅 `kBackupTakeover` 立即觸發）；新增 `stuck_ascent_fallback_ms = 30000` 避免氣壓計卡死或低飛 `<2500 m` 死鎖；修復跨核心 `millis()` 下溢、`lroundf` 溢位與 `int16_t` 音速截斷；補上 `takeover_latched` checkpoint 持久化；ESP-NOW 鎖定 Wi-Fi **Ch 1**、開放 `ARMED` 期間接收已驗簽 `DISARM_REQUEST`，並改於 **`LAUNCH_CONFIRMED`（`>= ASCENT`）** 才無鎖硬關閉。
  - `shared_esp32` 抽離共用 `ServoRecovery`（修正 ESP32-S3 LEDC 最大 **14-bit**）、`Bmp580Driver`（卡死偵測）與 `Icm42688Driver`（50 ms gyro settle），刪除 Main/Backup 12 個重複驅動檔；`esp_reset_reason()` 開機安全復原與 `kSubChallengeRelay` 轉發 `session_counter` 防重啟失步。
- **Receiver / Camera / POF Payload / Ground Station**：
  - `ground_receiver`：`pollHostSerial` 保留 `0xA5`、pad-gate 限 `kMain` 與 wrap-safe `sequence`、下行後非阻塞 10 ms 轉向延遲、`Serial.availableForWrite()` 保護、`ground_terminal_rev2` 改 `4MB / default.csv`。
  - `camera`：ISR 改用 `esp_timer_get_time()` + `gpio_get_level()` + 8 筆 ring buffer、`teardownSd()` / `seek(0)` 檢查、`vTaskDelay(5 ms)` 防空轉、`espressif32 @ 7.0.1` 鎖版。
  - `payload`：對齊 POF 12-22 腳位（`8MB`、`ICM=0x69`、`DS3231=0x68`、`LED_EN_A=15` HIGH / `LED_EN_B=16` LOW、`ADS8353IPW` 16-bit 48-CLK `CFR=0x8440` `SPI_MODE1` 4 MHz）、`esp_timer` 阻塞排程與 `accelTask` 移至 Core 0 消除 WDT 飢餓、雙槽 ping-pong `/rst_a.bin`+`/rst_b.bin`、著陸靜止 60 s + gyro `<= 5 dps` 關檔。
  - `ground_station`：停止截斷 v3 `fault_flags`、依 `fc_id` 分流序列追蹤、`DISARM_REQUEST` 開放 `ESPNOW_MAINTENANCE`、`ARM_REQUEST` 對未知狀態 fail-closed、`update_quaternion()` 無萬向鎖姿態、補齊 `GROUND_TEST_ACTUATE` / TTL 計時器 / 僅可見時確認對話框 / 斷線全重置 / 移除 6 個死 handler。
- **檢核強化**：`check_schema.py` 新增 C++ v3 黃金陣列比對；`run_all_checks.py --cppcheck` 納入 `protocol/cpp/TelemetryProtocol/src`。
- **同步文件**：更新本檔安全/架構/協定章節與 `code/README.md`、`main_flight_computer`、`backup_flight_computer`、`ground_receiver`、`camera`、`payload` README。
- **安全聲明**：上述所有修復之編譯與測試結果不等於 HIL Pass 或飛行資格。
- **macOS 直接啟動 `main.py` 閃退修復**：`apps/ground_station/rocket_ground_station/ui/qt_bootstrap.py` 新增 `disable_macos_open_file_args()`（於 `ensure_qt_plugin_path()` 開頭、任何 early return 前執行），透過 `ctypes` 呼叫 `NSUserDefaults.registerDefaults:` 在記憶體內設定 `NSTreatUnknownArgumentsAsOpen = NO`，消除 macOS AppKit 將 `argv[1]`（`main.py`）當作開檔事件而於 `libqcocoa.dylib` 觸發 `std::bad_alloc`（exit `134`）的問題；並於 `tests/test_gui_widgets.py` 新增子程序 `.py` 檔案啟動回歸測試。

### 2026-12-30 — Rev2 原理圖 P0–P2 全系統修正、`ADC_IN` 分壓對齊與硬體交接文件

- **硬體原理圖修正（`PCB/rocket_main_smd_Rev2.eprj2`，不動 PCB 走線）**：依 33 份原廠官方 PDF（已歸檔至 `PCB/datasheet/`，含 `E22-900M22S.pdf` v1.3 與 6 份新導入料號）完成 4 塊板 4 項 P0 缺陷與所有可落地 P1/P2 修正（`power_Rev2`: `R7=33 Ω 1 W`、`TS→BQ_REGN`、`PSEL→GND`、`R3=750 Ω`、`VINA` 獨立 `100 nF`、10× `0805 25 V 22 µF`、`R10/R24=4.7 kΩ`、`F1=1812L260/16MR`、`L1/L2=FXL0420-1R5-M`；`Cam&Mos_Rev2`: 改 High-Side `AOD4185` + `L8050`、`J3.2/J1.2→GND`、`B340A-13-F` 續流、`330 Ω` PWM 串阻、`1 kΩ` `CAM_1/2`、`SMBJ5.0A` TVS；`main_Rev2`: `C5→VCC_5V`、降容使 `VCC_3V3=8.41 µF` / `VCC_3V3_B=7.90 µF`、3× `SN74LVC1G125DBVR` 跨電源域隔離、`R8` 升 `1206 0.25 W` + `GPS_VDD_FILT` 去耦、`AO3400A` 緩衝 `LED2`、2× `USBLC6-2SC6`、`DS3231_SQW` `10 kΩ` 上拉、`WAT_SEN` `330 Ω`、`U5.9/U18.9→GND`；`Ground_Terminal_Rev2`: `R2=10 kΩ`）。4 份最終 `.enet` 網表與 EasyEDA DRC 皆為 0 error / 0 fatalError / 0 short / 0 dangling / 0 single-pin named net，並已目視檢查 4 張 PNG 渲染圖。
- **韌體對齊**：`firmware/main_flight_computer/src/board/main_rev2_pins.h` 將 `kBatteryDividerScale` 由 `3.0f` 修正為 `3.2f`（對齊實板 `R13=33 kΩ / R18=15 kΩ`；同日第二輪再改 `3.2667f`，含 `power:R26=1 kΩ`），並補註 `BQ25887` `0x6A` vs `0x6B` TI 手冊衝突（待實板 I²C Scan）。
- **同步文件與驗證**：新增 `docs/hardware/REV2_HARDWARE_HANDOFF.md`、`docs/hardware/REV2_SCHEMATIC_REVIEW.md`、`docs/hardware/IC_DESIGN_REFERENCE.md`，同步更新根目錄 `README.md`、`main_flight_computer/README.md`、`docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md`。驗證：`main_flight_computer` 3 envs（`rev2_observe_only`, `rev2_ground_test`, `rev2_flight_live`）編譯 SUCCESS、Markdown 連結檢查與 `git diff --check` 通過。
- **安全聲明**：上述原理圖修正、DRC 與編譯結果不等於 PCB Layout 完成、台架量測通過、HIL Pass 或飛行資格。

### 2026-12-30（第二輪）— Rev2 Category A 架構項目決議與原理圖補強

- **原理圖（僅原理圖，不動 PCB 走線）**：`Cam&Mos_Rev2` 新增 `J_ARM_M`/`J_ARM_B`（`XT30PW-M` `C431092`）串入 `CN1→VIN+_M`、`CN3→VIN+_B` 作實體 Arming Key 斷開（ADR-0019/0018），並刪除舊 `D4184` 參考圖；`main_Rev2` 新增 `R84=100 kΩ` 下拉 `PWM_M`(`IO3` strapping)；`power_Rev2` 新增 `J_VBAT_SENSE`＋`R26=1 kΩ`（供 `main:CN4`）、`R27/R28=10 kΩ` 上拉與 `TP_PG/TP_INT`（清除 `U5.1/U5.6` No-Connect）。決議：Rev2 不做跨板 I²C（`J_BQI2C` 僅台架除錯）、不加硬體 Authority Latch（`ADR-0010/0025` 列 Rev3 追蹤）。
- **韌體**：`main_rev2_pins.h` `kBatteryDividerScale = 3.2667f`（`(1+33+15)/15`）；`BQ25887` 探測維持選配且缺席時靜默。
- **追蹤**：已開立 [Issue #29](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/29)（指派 `@Jack6Zheng`）確認 ADR-0010（雙向互監 vs. 單向硬體 Authority Latch）與 ADR-0025 Rev2/Rev3 分板規劃。
- **驗證**：4 張原理圖 EasyEDA DRC 0 error / 0 fatalError，`.enet` 斷言通過；不等於 PCB Layout 完成、台架量測、HIL Pass 或飛行資格。

### 2027-01-02

- ADR-0078 取代 ADR-0017 對兩路阻力傘的接管前提。Main 在 ARM 前檢查電壓，確認升空後保留告警。回收控制器只保留短暫互鎖的請求，首次接受即記錄，重啟不補發。
- 新增 `test_dual_recovery`，以三個 native 環境驗證主備各自判定、單側故障及互鎖。預設韌體維持 ObserveOnly。
