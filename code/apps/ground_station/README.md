# Rocket Ground Station

Rocket 2027 的 production 操作者介面。支援單一串流自動解複用 **Telemetry v3（104 B，含內嵌 Backup Peer Summary）**、歷史唯讀 **Telemetry v2（64 B）** 與 **Command v3 回覆（`ChallengeRespV3` / `DualAckV3`）**，並將資料寫入 `data/runs/`。

## 快速開始

從 `code/` 目錄：

```bash
cd apps/ground_station
# macOS（避免 iCloud 同步 ~/Documents 對 .venv 加上 UF_HIDDEN）：
python3 -m venv ~/.venvs/rocket_gs
ln -s ~/.venvs/rocket_gs .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python main.py
```

插入 Ground Receiver 或 Flight Computer 後，可先以 `/Users/xuan/.platformio/penv/bin/pio device list` 確認 serial port；同一個 port 不可同時被 PlatformIO monitor 與 Ground Station 開啟。

> **macOS iCloud 同步與離線地圖備註**：若 `.venv` 位於 iCloud 同步目錄（如 `~/Documents`），FileProvider 會持續將 `.venv` 內檔案標記為 `UF_HIDDEN`，導致 Qt5 找不到 `cocoa` 外掛而閃退。啟動流程已內建 `rocket_ground_station/ui/qt_bootstrap.py`（自動鏡像 `PyQt5/Qt5/plugins` 至系統暫存目錄並建立 `lib` symlink 維持 rpath）。`MapView` 預設使用離線 Matplotlib 2D GPS 軌跡（避免 macOS `arm64` + Python 3.14 下 `PyQtWebEngine-Qt5 5.15.19` 崩潰並消除 CDN 依賴；可設 `ROCKET_FORCE_WEBENGINE=1` 切回 Leaflet）。

## 連線模式與 uplink 安全

連線模式預設為 **`LoRa receiver / unknown (downlink only)`**（fail-closed）：

| Connection Mode | 上行權限 | GNSS Config Write | 用途 |
| --- | :---: | :---: | --- |
| `LORA_GROUND_RECEIVER`（預設） | ❌ | ❌ | 純下行接收／未知裝置 |
| `LORA_PAD_HALF_DUPLEX` | ✅（僅發射架狀態） | ❌ | Challenge-Response 發射架指令（起飛後硬關閉） |
| `DIRECT_FLIGHT_COMPUTER_UART` | ✅ | ✅（僅 `SAFE` 且插銷插入） | 直連 USB-UART 授權指令、RTC Sync 與有線 Safe GNSS 維修 |
| `ESPNOW_MAINTENANCE` | 唯讀查詢 | ❌ | 僅限 `MAINT_DIAG_PEEK` / `CAL_READ` |

`CommandV3Panel` 內建二段式 Challenge-Response 簽章流程、遮罩式 **Hex / 檔案 PSK 金鑰載入介面**（預設仍標示 `BENCH DEFAULT PSK (NON-FLIGHT)` 警示，絕不將金鑰輸出至 log）、**`0xE0` ESP-NOW 唯讀維護回包狀態區**，以及離線 **v3 `.bin → CSV`** 轉檔工具按鈕。

## 模擬串流驗收（免硬體）

在已安裝 `requirements.txt` 的 `.venv` 中，可直接啟動內建模擬任務（`SAFE → READY → ARMED → ASCENT → APOGEE 3020 m → DESCENT → LANDED`）與紅綠燈色塊、Main/Backup 雙高度疊加曲線驗收：

```bash
cd apps/ground_station
.venv/bin/python tools/simulate_v3_stream.py --gui
.venv/bin/python tools/simulate_v3_stream.py --gui --inject-peer-stale
```

另支援 `--to-file <path.bin>` 與 `--pty`（輸出虛擬串口供 `main.py` 實連）。

## Telemetry contract

- Canonical parser 位於 `protocol/python/rocket_protocol`；本應用不維護第二份 wire decoder。
- `TelemetryPipeline` 自動解複用 v3（104 B）、v2（64 B）與 Command v3 回覆（`drain_command_replies()`）。
- v3 四元數透過 Smallest-Three 無損解碼並轉換為歐拉角；`valid_flags` 與 sentinel 共同保護量測，無效值維持 `None`（UI 顯示 `---`、CSV 留空），絕不偽造假零值。
- Duplicate / out-of-order frame 只更新診斷，不覆寫 UI、CSV 或 `MissionClock`。

## 程式結構

```text
rocket_ground_station/
├── transport/       serial discovery、thread/callback byte transport
├── application/     typed models (含 DualFcV3Metadata / PeerEmbeddedSummary)、
│                    auto-demux pipeline、mission clock、command policy、CommandV3Client、CSV
└── ui/              PyQt5 adapters、MainWindow（雙分頁：Flight Telemetry & Map /
                     Dual-FC v3 & Command Console）、DualFcPanel、CommandV3Panel
```

`application` 與 `transport` 不 import PyQt。

## 驗證

```bash
PYTHONDONTWRITEBYTECODE=1 .venv/bin/python -m pip install -r requirements-dev.txt
```

從 `code/` 目錄執行：

```bash
PYTHONDONTWRITEBYTECODE=1 \
.venv/bin/python -m pytest -q -o cache_dir=/tmp/rocket_pytest_cache apps/ground_station/tests
```

或使用根目錄統一驗證入口 `python3 tools/run_all_checks.py --fast --gui-smoke --coverage`（亦可加 `--lint` 檢查 `ruff`、`--full` 含 12 個韌體目標建置）。

- `TelemetryCsvLogger` 預設保持 v2 相容欄位；`MainWindow` 啟用 `include_v3_columns=True` 與 `raw_bin_sidecar=True`，同步記錄 Dual-FC v3 延伸欄位與無損原始 `.bin` 旁路檔（每 1 s 或狀態轉換時 `flush()`，降低主執行緒 I/O 尖峰）。
- `MapView`（上限 `5000` 點環形緩衝，4 Hz 節流）與 `PlotPanel` 皆採 `_dirty` 旗標跳過閒置重繪。

目前共 **63 項單元測試**（涵蓋 v2/v3 pipeline、四元數轉歐拉角、內嵌 Peer Summary、Command v3 與 `0xE0` ESP-NOW 回覆解複用、紅綠燈嚴重度判定、`CommandV3Client` HMAC-SHA256 `MAC64` / PSK 載入與輪替保護、Wired-Only `SAFE` GNSS 閘門、離線 `.bin → CSV`、v3 任務模擬器、macOS Qt5 plugin bootstrap、v3 CSV + `.bin` sidecar、GUI widget 回歸測試、serial lifecycle 與 headless UI presentation）。
