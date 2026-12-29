# Rocket Ground Station

Rocket 2027 的 production 操作者介面。支援單一串流自動解複用 **Telemetry v3（104 B，含內嵌 Backup Peer Summary）**、歷史唯讀 **Telemetry v2（64 B）** 與 **Command v3 回覆（`ChallengeRespV3` / `DualAckV3`）**，並將資料寫入 `data/runs/`。

## 快速開始

從 `code/` 目錄：

```bash
cd apps/ground_station
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python main.py
```

插入 Ground Receiver 或 Flight Computer 後，可先以 `/Users/xuan/.platformio/penv/bin/pio device list` 確認 serial port；同一個 port 不可同時被 PlatformIO monitor 與 Ground Station 開啟。

## 連線模式與 uplink 安全

連線模式預設為 **`LoRa receiver / unknown (downlink only)`**（fail-closed）：

| Connection Mode | 上行權限 | GNSS Config Write | 用途 |
| --- | :---: | :---: | --- |
| `LORA_GROUND_RECEIVER`（預設） | ❌ | ❌ | 純下行接收／未知裝置 |
| `LORA_PAD_HALF_DUPLEX` | ✅（僅發射架狀態） | ❌ | Challenge-Response 發射架指令（起飛後硬關閉） |
| `DIRECT_FLIGHT_COMPUTER_UART` | ✅ | ✅（僅 `SAFE` 且插銷插入） | 直連 USB-UART 授權指令、RTC Sync 與有線 Safe GNSS 維修 |
| `ESPNOW_MAINTENANCE` | 唯讀查詢 | ❌ | 僅限 `MAINT_DIAG_PEEK` / `CAL_READ` |

`CommandV3Panel` 內建二段式 Challenge-Response 簽章流程（`kBenchCommandPsk` 僅供台架開發測試，飛行前須替換受控金鑰），並提供離線 **v3 `.bin → CSV`** 轉檔工具按鈕。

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

從 `code/` 目錄執行：

```bash
PYTHONDONTWRITEBYTECODE=1 \
PYTHONPATH=apps/ground_station:protocol/python \
python3 -m unittest discover -s apps/ground_station/tests -q
```

目前共 **51 項單元測試**（涵蓋 v2/v3 pipeline、四元數轉歐拉角、內嵌 Peer Summary、Command v3 回覆解複用、`CommandV3Client` HMAC-SHA256 `MAC64` / TTL / replay 保護、Wired-Only `SAFE` GNSS 閘門、離線 `.bin → CSV`、serial lifecycle、CSV 與 headless UI presentation）。
