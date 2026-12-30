# OV5640 Standalone microSD Recorder & UART Camera

Production camera endpoint for an OV5640/ESP32-CAM target (independent 1S2P → 5 V power domain, isolated from flight computers).

## 本地 microSD 自動錄影（#10）

- **開機自動錄影**：上電後自動以 **1-bit `SD_MMC`** 掛載 microSD（避開 GPIO4 補光燈衝突），建立不覆寫舊檔的流水目錄 `/flight_0001/`，以約 **10 fps VGA（640×480）MJPEG-AVI** 格式錄影。
- **分段關檔保護**：每 **60 秒**（或 600 幀）自動寫入標準 `idx1` 索引、回填 RIFF/AVI 檔頭並切檔至 `seg_0002.avi`，且每 10 幀 `flush()` 一次並同步寫入 `index.csv` 時間戳，確保飛行中斷電或落水不會毀損已完成片段。
- **`GPIO13` 飛行事件同步脈衝**：以 `IRAM_ATTR` 中斷（`esp_timer_get_time()` + `gpio_get_level()` + 8 筆 ring buffer、`INPUT_PULLDOWN`、20 ms 去彈跳濾波）接收來自 Main `MCP23017`（`CAM_1`/`CAM_2`）之脈寬編碼觸發：`60–175 ms` → `EVENT_ARM`（標稱 100 ms）、`176–375 ms` → `EVENT_LIFTOFF`（標稱 250 ms）、`376–700 ms` → `EVENT_APOGEE_DROGUE`（標稱 500 ms）。觸發時立即安全結束當前 AVI 段落並開啟新段，同時於 `index.csv`（5 欄：`segment,frame,uptime_ms,jpeg_bytes,event`）寫入上升緣時間戳與事件列並立即 `flush()`。
- **異常復原與看門狗**：啟動 10 秒 Task Watchdog；若 SD 卡缺席或連續寫入失敗，會自動卸載並每 3 秒重試掛載，不卡死主迴圈。

## UART 指令介面（921600 baud）

向下相容原有 UART 監控協定，並新增錄影控制指令：

- `STATUS`（回報含 `sd_ready`, `recording`, `session`, `segment`, `rec_frames`, `segments_done`, `sd_errors`, `sync_events`, `last_event`）
- `CAPTURE`
- `BURST START <interval_ms>` / `BURST STOP`
- `REC START` / `REC STOP` / `REC ROTATE`

Frames are returned as `CAM_FRAME` metadata, raw JPEG bytes and `CAM_FRAME_END`; status/errors remain text-framed. Matching host tool 是 [`../../diagnostics/host_tools/camera_uart_main.py`](../../diagnostics/host_tools/camera_uart_main.py)。

## Board 與設定

| Item | Value |
| --- | --- |
| PlatformIO board | `esp32cam` |
| Environment | `esp32cam_ov5640` |
| Partition | `huge_app.csv` |
| Upload speed | 115200 |
| Runtime UART | 921600 |

燒錄前必須檢查 [`src/camera_pins.h`](src/camera_pins.h) 是否符合實際 OV5640 module；錯誤 pin map 可能造成初始化失敗，不能以編譯成功代替接線確認。

## Build 與燒錄

從 `code/` 目錄：

```bash
/Users/xuan/.platformio/penv/bin/pio run \
  -d firmware/camera -e esp32cam_ov5640
/Users/xuan/.platformio/penv/bin/pio run \
  -d firmware/camera -e esp32cam_ov5640 \
  -t upload --upload-port /dev/cu.usbserialXXXX
```
