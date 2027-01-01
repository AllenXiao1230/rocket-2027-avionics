# Main Flight Computer (`main_flight_computer` — `main_Rev2` U1)

> **安全聲明**：編譯通過或單元測試通過**不等於飛行資格、HIL 通過或發射許可**。預設建置目標鎖定為 **`rev2_observe_only`**（`BUILD_SAFETY_OBSERVE_ONLY`），在編譯期移除所有致動輸出程式碼；`rev2_flight_live` 僅得於硬體修復、台架連續測試與雙通道 HIL 雙簽後使用。

## 硬體目標與關鍵設定

- **MCU**：`U1` (`ESP32-S3-WROOM-1-N16R2` / `C2913205`)，`flash_mode = qio`、`16 MB`。
- **PSRAM 禁令**：**嚴禁啟用 `opi` / `qio_opi` / Octal PSRAM**（會佔用 `GPIO35/36/37` 的 LoRa SPI）。
- **USB-UART0**：`U25 CP2102N`（`115200` baud，純二進位 Telemetry v3 / Command v3，嚴禁輸出除錯文字）。
- **Peer UART2**：`TX=GPIO5`, `RX=GPIO6`, `230400` baud（COBS + CRC-16；對端 Backup `U15` 為交叉 `RX=13, TX=14`，Rev2 已加入 `U29`/`U30` `SN74LVC1G125DBVR` `Ioff` 跨電源域隔離）。
- **GNSS UART1**：`U4 MAX-M10S` `RX=GPIO48`, `TX=GPIO47`, `PPS=GPIO21`, `115200` baud（`UBX-NAV-PVT` 10 Hz + Airborne `<4g`；寫入僅限 `SAFE` 有線維修；`GPS_TX` 經 `U31 SN74LVC1G125DBVR` + `R75` 隔離送至 Backup `U15`）。
- **I2C_A (`Wire`)**：`SCL=11, SDA=12` — `U5 ICM-42688-P`（**`0x69`**，需確認已補拉 `U5.1 → SEN_3V3` 飛線）、`U7 BMP580` (`0x46`)、`U8 DS3231MZ` (`0x68`)、`U9 LIS3MDLTR` (`0x1C`)。
- **I2C_EXT (`Wire1`)**：`SCL=14, SDA=13` — `U23 MCP23017` (`0x20`)、選配 `BQ25887` (`0x6A`；注意 TI `SLUSD89B` p.27 `0x6A` vs p.29/31 `0x6B` 衝突，待實板 I²C Scan 確認)。
- **LoRa (`E22-900M22S`)**：`NSS=35, SCK=36, MOSI=37, MISO=38, NRST=39, BUSY=40, DIO1=41, TXEN=42, RXEN=45`（`921.5 MHz / 500 kHz / SF8 / CR 4/5 / 22 dBm / TCXO 1.8 V`、`setDio2AsRfSwitch(false)`）。
- **電池分壓 (`ADC_IN`)**：`GPIO1`，`main_Rev2` 實裝 `R13=33 kΩ / R18=15 kΩ`，`kBatteryDividerScale = 3.2667f`（`power:J_VBAT_SENSE` 串 `R26=1 kΩ` ⇒ `(1+33+15)/15 = 3.2667×`，須再以萬用表實測校正；Rev2 不做跨板 `BQ25887` I²C）。
- **microSD (`CARD1`)**：`SCK=8, MISO=18, MOSI=19, CS=20`（50 Hz 寫入 `/v3_main_XXXX.bin`）。
- **安全與致動**：`MAIN_SAFE=GPIO2`（Active-LOW = SAFE）、`Release_main=GPIO7`、`PWM_M=GPIO3`（1000 ms 堵轉逾時斷電）。

## 建置與燒錄

於 `code/` 目錄執行：

```bash
# 預設 ObserveOnly
/Users/xuan/.platformio/penv/bin/pio run -d firmware/main_flight_computer -e rev2_observe_only
# 受控地面測試 / 飛行實彈（須經雙簽）
/Users/xuan/.platformio/penv/bin/pio run -d firmware/main_flight_computer -e rev2_ground_test
/Users/xuan/.platformio/penv/bin/pio run -d firmware/main_flight_computer -e rev2_flight_live

# 燒錄前請先以 pio device list 確認實體連接埠
/Users/xuan/.platformio/penv/bin/pio run -d firmware/main_flight_computer \
  -e rev2_observe_only -t upload --upload-port /dev/cu.usbserial-XXXX
```

## 協定與安全注意事項

- `src/board/main_rev2_pins.h` 內的 `kBenchCommandPsk` **僅供台架開發測試**，飛行前必須透過 NVS 或 `FLIGHT_PSK_HEX` 重新配置受控金鑰。
- 硬體交接與待測清單見 [`../../docs/hardware/REV2_HARDWARE_HANDOFF.md`](../../../docs/hardware/REV2_HARDWARE_HANDOFF.md)。
- `U5` 若未完成 `AP_AD0 → SEN_3V3` 飛線，開機將回報 `FAULT_I2C_CONFLICT` 並自動停用 `DS3231` (`0x68`) 避免匯流排碰撞。
- ESP-NOW 維護鏈路鎖定 Wi-Fi **Ch 1**（避開回收 Ch 11），於 `PAD`/`ARMED` 期間提供唯讀診斷並接受已驗簽 `DISARM_REQUEST`，確認升空後請求關閉，待背景任務確認 Wi-Fi / ESP-NOW 已停止。
- 依 [ADR-0078](../../../docs/adr/0078-independent-local-drogue-requests.md)，ARM 審核和提交要求 Main 電壓有效且至少 6,600 mV。確認升空後保留低電壓告警，阻力傘依本機條件獨立判定。
- 共用驅動（`ServoRecovery` 14-bit LEDC、`Bmp580Driver` 卡死偵測、`Icm42688Driver` 50 ms settle）位於 `firmware/shared_esp32/`。
