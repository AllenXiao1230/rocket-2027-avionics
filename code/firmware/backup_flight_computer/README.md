# Backup Flight Computer (`backup_flight_computer` — `main_Rev2` U15)

> **安全聲明**：編譯通過或單元測試通過**不等於飛行資格、HIL 通過或發射許可**。預設建置目標鎖定為 **`rev2_observe_only`**（`BUILD_SAFETY_OBSERVE_ONLY`），在編譯期移除所有致動輸出程式碼；`rev2_flight_live` 僅得於硬體修復、台架連續測試與雙通道 HIL 雙簽後使用。

## 硬體目標與關鍵設定

- **MCU**：`U15` (`ESP32-S3-WROOM-1-N16R2` / `C2913205`)，`flash_mode = qio`、`16 MB`（零外部 registry 函式庫依賴）。
- **PSRAM 禁令**：**嚴禁啟用 `opi` / `qio_opi` / Octal PSRAM**。
- **USB-UART0**：`U14 CP2102N`（`115200` baud，純二進位 Telemetry v3 鏡像，`fc_id = 2`）。
- **Peer UART2（關鍵交叉線序）**：**`RX=GPIO13`**（對接 Main `TX=GPIO5` 網名 `TX`）、**`TX=GPIO14`**（對接 Main `RX=GPIO6` 網名 `RX`），`230400` baud（COBS + CRC-16）。
- **GNSS UART1（嚴格唯讀）**：`RX=GPIO48`, **`TX=-1`**（嚴禁驅動 shared GNSS 線路，且不得碰觸 `GPIO47 ICM_INT1_B`）。
- **I2C_B (`Wire`)**：`SCL=11, SDA=12` — `U18 ICM-42688-P` (`0x68`)、`U22 BMP580` (`0x46`)，獨立感測匯流排（無 DS3231 衝突）。
- **microSD (`CARD2`)**：`SCK=8, MISO=18, MOSI=19, CS=20`（50 Hz 寫入 `/v3_bkp_XXXX.bin`，`Peer Summary` 對稱記錄 Main 狀態）。
- **安全與致動**：`BACKUP_SAFE=GPIO17`（Active-LOW = SAFE）、`Release_backup=GPIO21`、`PWM_B=GPIO42`（1000 ms 堵轉逾時斷電，依 [ADR-0078](../../../docs/adr/0078-independent-local-drogue-requests.md) 獨立判定 CO₂ #2，無固定延遲，接管狀態只供診斷）。

## 建置與燒錄

於 `code/` 目錄執行：

```bash
# 預設 ObserveOnly
/Users/xuan/.platformio/penv/bin/pio run -d firmware/backup_flight_computer -e rev2_observe_only
# 受控地面測試 / 飛行實彈（須經雙簽）
/Users/xuan/.platformio/penv/bin/pio run -d firmware/backup_flight_computer -e rev2_ground_test
/Users/xuan/.platformio/penv/bin/pio run -d firmware/backup_flight_computer -e rev2_flight_live

# 燒錄前請先以 pio device list 確認實體連接埠
/Users/xuan/.platformio/penv/bin/pio run -d firmware/backup_flight_computer \
  -e rev2_observe_only -t upload --upload-port /dev/cu.usbserial-XXXX
```

## 雙端獨立密碼驗證

- Main 透過 Peer UART `kChallengeRelay`（32 bytes）完整轉發 `main_nonce[8]`；Backup 獨立產生硬體亂數 `backup_nonce[8]`，並以自身 `ChallengeManager::verifyAndConsume()` 獨立執行 HMAC-SHA256 `MAC64`、TTL、Session ID 與一次性 Counter 驗證，達成真正的 Dual Acceptance。
- `kBenchCommandPsk` 僅供開發台架測試，飛行前須重新配置受控金鑰。
