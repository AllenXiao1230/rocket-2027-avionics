# Rocket 2027 (`code/`)

Rocket 2027 航電、雙飛控韌體、地面接收器、相機、獨立 POF 酬載、地面站與共用通訊協定程式碼根目錄。所有後續變更皆遵守 [`AGENTS.md`](AGENTS.md)。

## 專案架構

```text
apps/ground_station/               PyQt5 雙機 v3 地面站、授權指令台與 v2 相容回放
firmware/flight_core/              硬體無關 C++17 雙機核心庫 + Unity native 測試
firmware/main_flight_computer/     Main (U1) ESP32-S3-N16R2 韌體（三級編譯期安全隔離）
firmware/backup_flight_computer/   Backup (U15) ESP32-S3-N16R2 韌體（交叉 Peer UART / 唯讀 GNSS）
firmware/ground_receiver/          LoRa 921.5 MHz 半雙工閘控收發器（v3/v2 + Ground_Terminal_Rev2）
firmware/camera/                   OV5640 自動分段 MJPEG-AVI 錄影 + GPIO13 事件同步脈衝
firmware/payload/                  完全隔離零 RF 之 POF 尾翼振動酬載韌體與解碼工具
firmware/flight_computer/          舊版單飛控基線（保留供 v2 回歸門檻，待確認後封存）
protocol/                          Telemetry v2/v3 與 Command v3 JSON schema、產生器與雙端庫
diagnostics/                       診斷韌體與主機工具（不可被 production 依賴）
data/                              受控樣本與執行期紀錄（data/runs/ 不提交）
docs/                              架構、安全與遷移文件
archive/                           非 production 歷史原型與隔離區（禁止部署）
```

## 正式資料流

```text
Main (U1) <-- Peer UART2 (COBS + CRC-16, 230400) --> Backup (U15)
  |-- 50 Hz binary v3 SD (/v3_main_XXXX.bin)         |-- 50 Hz binary v3 SD (/v3_bkp_XXXX.bin)
  |-- Telemetry v3 (104 B, 含 16 B Peer Summary)
  |-- LoRa 921.5 MHz / 500 kHz / SF8 @ 5 Hz --> ground_receiver --> USB --> Ground Station
  |-- USB-UART0 (純二進位鏡像 + Command v3 + Wired-Only SAFE GNSS)
  |-- MCP23017 CAM_1/CAM_2 (脈寬同步) --> camera (GPIO13)

Isolated POF payload (零 RF 飛行 / 零航電連線, 12-22 腳位)
  |-- ADS8353IPW (16-bit, 48-CLK) / ICM-42688-P (0x69) --> 50 Hz / 4 kHz + 32 KB 預觸發 --> Append-Only CRC-32 SD
```

## 安全狀態

- [ADR-0078](../docs/adr/0078-independent-local-drogue-requests.md) 規範兩路獨立的阻力傘判定、解保電壓檢查和暫時互鎖。
- `main_flight_computer` 與 `backup_flight_computer` 採**編譯期三級互斥安全旗標**，預設建置目標鎖定為 **`rev2_observe_only`**（`BUILD_SAFETY_OBSERVE_ONLY`，編譯期移除致動與 LEDC 輸出程式碼）；`rev2_flight_live` 僅得於硬體修復、台架連續測試與雙通道 HIL 雙簽後使用。
- 舊版 `firmware/flight_computer/` 維持 ObserveOnly（`kInhibitObserveOnlyBuild` 永不解除）。
- `firmware/ground_receiver/` 預設純下行 RX，僅在最近 `2000 ms` 收到合法 Main `Telemetry v3` 發射架幀（`TEST`/`SAFE`/`READY`/`ARMED`）時於下行後 10 ms 放行 Command v3 上行（fail-closed）。
- `firmware/payload/` 零 RF（無 Wi-Fi/BLE 標頭，開機 `btStop()`）。
- 完整安全規則見 [`docs/SAFETY.md`](docs/SAFETY.md) 與 [`AGENTS.md`](AGENTS.md)。

## Build、test 與驗證

從 `code/` 目錄執行（PlatformIO：`/Users/xuan/.platformio/penv/bin/pio`）：

```bash
# Schema drift gate 與 Python 測試
python3 protocol/tools/generate_protocol.py --check
python3 protocol/tools/check_schema.py
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=protocol/python \
  python3 -m unittest discover -s protocol/tests -q
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=apps/ground_station:protocol/python \
  python3 -m unittest discover -s apps/ground_station/tests -q
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s firmware/payload/tests -q

# Native 單元測試
/Users/xuan/.platformio/penv/bin/pio test -d firmware/flight_core -e native -e native_ground_test -e native_flight_live
/Users/xuan/.platformio/penv/bin/pio test -d firmware/payload -e native
/Users/xuan/.platformio/penv/bin/pio test -d firmware/flight_computer -e native

# 全部 12 個韌體目標編譯
/Users/xuan/.platformio/penv/bin/pio run -d firmware/main_flight_computer \
  -e rev2_observe_only -e rev2_ground_test -e rev2_flight_live
/Users/xuan/.platformio/penv/bin/pio run -d firmware/backup_flight_computer \
  -e rev2_observe_only -e rev2_ground_test -e rev2_flight_live
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver \
  -e esp32-s3-ground-receiver-uart0 -e esp32-s3-ground-receiver-usb-cdc -e ground_terminal_rev2
/Users/xuan/.platformio/penv/bin/pio run -d firmware/camera -e esp32cam_ov5640
/Users/xuan/.platformio/penv/bin/pio run -d firmware/payload \
  -e payload_ads7253 -e payload_bench_internal_adc
git diff --check
```

燒錄前請先以 `pio device list` 確認實際 serial port，並依各子專案 README 核對接腳與安全模式。

## 文件索引

- [`../docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md`](../docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md)：Rev2 / Telemetry v3 全系統架構與差異清單。
- [`firmware/main_flight_computer/README.md`](firmware/main_flight_computer/README.md)：Main (`U1`) 腳位、建置與安全限制。
- [`firmware/backup_flight_computer/README.md`](firmware/backup_flight_computer/README.md)：Backup (`U15`) 交叉線序、唯讀 GNSS 與雙端獨立 `MAC64`。
- [`firmware/ground_receiver/README.md`](firmware/ground_receiver/README.md)：`Ground_Terminal_Rev2` 與 fail-closed 半雙工閘控。
- [`firmware/camera/README.md`](firmware/camera/README.md)：OV5640 自動分段錄影與 `GPIO13` 事件同步。
- [`firmware/payload/README.md`](firmware/payload/README.md)：獨立 POF 酬載韌體與解碼工具。
- [`apps/ground_station/README.md`](apps/ground_station/README.md)：Ground Station 雙機 v3 操作與測試。
- [`protocol/README.md`](protocol/README.md)：Telemetry v2/v3 與 Command v3 真源與 drift gate。
- [`diagnostics/README.md`](diagnostics/README.md)：診斷工具索引。
