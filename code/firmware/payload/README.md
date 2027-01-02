# POF Fin-Vibration Payload Firmware (`firmware/payload/`)

Rocket 2027 獨立隔離之 **POF 消逝波強度調變**尾翼振動酬載韌體（ADR-0030／0033／0042／0043／0048／0056／0059／0062）。

## 隔離與安全設計

- **零 RF、零航電連線**：編譯期不引入任何 Wi-Fi / BLE 標頭，開機強制呼叫 `btStop()`。
- **雙速率＋2 s 預觸發**：
  - `PAD_STANDBY`：以 **50 Hz** 寫入 SD，同時於靜態 **32,000 B** SRAM 環形緩衝保留最近 **2.0 s @ 4 kHz**（零 PSRAM、零動態配置）。
  - 獨立 `ICM-42688-P`（`0x69`、6 軸 LN `0x0F`）偵測 `>3 g` 持續 `100 ms` → 先按時間順序刷出 2 s 預觸發緩衝，再連續寫入 **4 kHz 雙通道同步**（量測 + 參考）資料；著陸靜止 `60 s`（`|a-1g| <= 0.15 g` 且 `|ω| <= 5 dps`）後 flush/close 檔案並切回 50 Hz。
- **儲存容錯**：
  - 資料檔 `/pof_XXXX.bin` 為 **Append-Only**（永不 format / erase），每區塊格式：`POF1(4) + seq(4) + timestamp_us(8) + sample_count(2) + mode(1) + flags(1) + samples[N×4] + crc32(4)`（IEEE 802.3 CRC-32）。
  - 環形重啟紀錄採雙槽 ping-pong（`/rst_a.bin` + `/rst_b.bin`），固定保留最新 `N=64` 筆、單調遞增 `total_restart_count`、`overflow_flag` 與完整 `CRC-32`。
- **硬體腳位（對齊 POF 12-22 板 `U301` `ESP32-S3-WROOM-1-N8R8` 8 MB Flash）**：
  - ADC SPI（`4 MHz / SPI_MODE1`，預設 `-D PAYLOAD_USE_ADS8353=1` `ADS8353IPW` 16-bit 48-CLK `CFR=0x8440`）：`CS=10, MOSI=11, SCK=12, MISO=13`。
  - microSD SPI：`CS=4, MOSI=5, SCK=6, MISO=7, CD=21`；I2C：`SDA=8, SCL=9`（`ICM-42688-P=0x69`, `DS3231SN=0x68`, `INT1=18`）；單光源：`LED_EN_A=15` HIGH / `LED_EN_B=16` LOW；量測：`BAT_SENSE=1, USB_VBUS_OK=17`。

## Environments 與驗證

於 `code/` 目錄執行：

```bash
# 雙通道同步 SPI ADC 正式目標（預設啟用 ADS8353IPW 16-bit；停用可切 ADS7253 12-bit）
/Users/xuan/.platformio/penv/bin/pio run -d firmware/payload -e payload_ads7253
# 內部 SAR ADC 台架開發備援
/Users/xuan/.platformio/penv/bin/pio run -d firmware/payload -e payload_bench_internal_adc
# 純 C++17 核心單元測試與 Python 解碼器測試
/Users/xuan/.platformio/penv/bin/pio test -d firmware/payload -e native
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s firmware/payload/tests -q

# 離線轉檔 / 檢查重啟紀錄
python3 firmware/payload/tools/decode_payload_log.py /path/to/pof_0001.bin -o out.csv
python3 firmware/payload/tools/decode_payload_log.py /path/to/restart_log.bin
```

> 腳位位於 `src/payload_pins.h`；`rocket_payload` PCB 投板定案後須逐腳核對並覆寫 `-D` 旗標。編譯與測試通過**不等於飛行資格**。

## ADS8353 讀回驗證（航電 #45）

Codex（蕭瑄叡）2027-01-02 更新。沿用建置名稱 `payload_ads7253`，預設為 ADS8353。啟動時檢查 CFR 0x3440、REFDAC_A 0x1FF8、REFDAC_B 0x2FF8，
包含暫存器識別位元。失敗遮罩的位元 0、1、2 分別代表這三項。失敗時關閉光源，停止啟動採集，
從 115200 baud 序列埠回報，SD 可用時附加至 /adc_errors.txt。排除故障後重新啟動。
取樣框前 16 位非零時捨棄該框，序列埠回報累計次數，下一個成功入列的資料塊 flags 位元 0 標記曾有錯誤。
此旗標不提供逐筆缺號位置。實際參考電壓、SPI 時序及持續取樣仍需上板驗證。

執行 pio test -e native 及 python -m unittest discover -s tests 驗證驅動、記錄及解碼。
