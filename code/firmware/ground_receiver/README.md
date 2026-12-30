# Ground Receiver (`ground_receiver` — `Ground_Terminal_Rev2` / Legacy DevKitC-1)

Rocket 2027 地面端 LoRa 半雙工收發器，支援 **Telemetry v3（104 B）**、歷史唯讀 **Telemetry v2（64 B）**，並對 **Command v3** 上行採 **fail-closed 閘控**。

## 射頻參數（與 `main_flight_computer` 對齊）

- 頻率：`921.5 MHz` / 頻寬：`500 kHz` / `SF8` / `CR 4/5` / Sync Word：`0x12`
- Preamble：`8` / 發射功率：`22 dBm` / TCXO：`1.8 V` / LoRa CRC：開啟 / IQ：Normal
- 104 B 封包 airtime：`79.49 ms`（5 Hz 佔空比 `39.7%`，保留 `~120.5 ms` 發射架 RX 窗）。

## 安全閘控（Fail-Closed）

- USB Serial 為純二進位通道（`115200` baud，嚴禁輸出除錯文字）。
- 預設為純下行接收模式；只有當主機送入 CRC 合法的 `ChallengeReqV3` (16 B) 或 `SignedCmdV3` (34 B)，**且最近 `2000 ms` 內收到來自 Main (`fc_id=1`) 之合法 `Telemetry v3` 確認飛控位於發射架狀態（`TEST`/`SAFE`/`READY`/`ARMED`）**時，才會於下一包下行完成 **10 ms 轉向延遲後**發射一次並立刻切回 RX。
- 起飛後（`>= ASCENT`）或無新鮮遙測時，所有上行指令一律靜默丟棄。

## Environments 與腳位

| Environment | USB 傳輸 | 用途與備註 |
| --- | --- | --- |
| `esp32-s3-ground-receiver-uart0` | UART0 | 預設；Legacy DevKitC-1 (`SCK=9, MISO=10, MOSI=11, NSS=12, BUSY=6, DIO1=5, RST=7`) |
| `esp32-s3-ground-receiver-usb-cdc` | Native USB CDC | Legacy DevKitC-1 原生 USB |
| `ground_terminal_rev2` | Native USB CDC | `Ground_Terminal_Rev2` (`ESP32-S3 SuperMini` 4 MB / `default.csv` + `E22-900M22S`, 強制 `setDio2AsRfSwitch(false)`)；首次燒錄前須核對 `p1..p9` silkscreen 並覆寫 `-D LORA_*` |

## 建置與燒錄

於 `code/` 目錄執行：

```bash
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver -e esp32-s3-ground-receiver-uart0
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver -e esp32-s3-ground-receiver-usb-cdc
/Users/xuan/.platformio/penv/bin/pio run -d firmware/ground_receiver -e ground_terminal_rev2
```
