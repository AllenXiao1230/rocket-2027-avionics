# Rocket 2027 Rev2 航電系統晶片設計參考手冊（IC Design Reference）

> **文件目的**：彙整 `rocket_main_smd_Rev2.eprj2` 全部 4 塊 Rev2 電路板（`main_Rev2`、`power_Rev2`、`Cam&Mos_Rev2`、`Ground_Terminal_Rev2`）所使用的 **18 顆核心晶片／模組**與 **10 類關鍵功率半導體／保護元件**之官方原廠規格、接線規則、參考原理圖（Typical Application）、設計計算公式與常見陷阱，作為原理圖審查、PCB Layout 與韌體整合之單一技術基準。
>
> **資料來源原則**：所有電氣額定值、腳位規則、公式與頁碼皆直接萃取自 [PCB/datasheet/](../../PCB/datasheet/) 內之官方原廠 PDF。**未取得原廠 PDF 或原廠文件未載明之項目，一律明確標註 `無法確認` / `TBD`，絕不臆測或編造。**

---

## 0. 元件與本機官方 Datasheet 總覽表

| # | MPN / 模組名稱 | LCSC | 製造商 | 封裝 | 所在板別與位號 | 本機 Datasheet（版次／頁數） |
|---:|---|---|---|---|---|---|
| 1 | `ESP32-S3-WROOM-1-N16R2` | `C2913205` | Espressif | SMD 41p (18×25.5 mm) | `main:U1, U15` | [ESP32-S3-WROOM-1-N16R2.pdf](../../PCB/datasheet/ESP32-S3-WROOM-1-N16R2.pdf) (v1.3, 2023-11-24, 37p) |
| 2 | `E22-900M22S` | `C411293` | EBYTE (SX1262) | SMD 22p (20×14×3.0 mm) | `main:U2`, `Ground_Terminal:U2` | 已審核官方 v1.3 (2022-10-26, 12p，使用者提供；待歸檔至 `PCB/datasheet/E22-900M22S.pdf`) |
| 3 | `CP2102N-A02-GQFN28R` | `C964632` | Silicon Labs | QFN-28 (5×5 mm) | `main:U14, U25` | [CP2102N-A02-GQFN28R.pdf](../../PCB/datasheet/CP2102N-A02-GQFN28R.pdf) (Rev.1.5, 2020-11, 48p) |
| 4 | `MCP23017-E/SS` | `C506653` | Microchip | SSOP-28 | `main:U23` | [MCP23017-E_SS.pdf](../../PCB/datasheet/MCP23017-E_SS.pdf) (DS20001952D, Rev D, 2022-06, 40p) |
| 5 | `MAX-M10S-00B` | `C4153167` | u-blox | LCC-18 (9.7×10.1 mm) | `main:U4` | [MAX-M10S-00B.pdf](../../PCB/datasheet/MAX-M10S-00B.pdf) (R03, 2022-06, 23p) ＋ [MAX-M10S_IntegrationManual.pdf](../../PCB/datasheet/MAX-M10S_IntegrationManual.pdf) (R05, 2026-04, 102p) |
| 6 | `ICM-42688-P` | `C1850418` | TDK InvenSense | LGA-14 (2.5×3.0 mm) | `main:U5, U18` | [ICM-42688-P.pdf](../../PCB/datasheet/ICM-42688-P.pdf) (DS-000347 Rev 1.2, 2020-04, 109p) |
| 7 | `BMP580` | `C22391138` | Bosch | LGA-10 (2.0×2.0 mm) | `main:U7, U22` | [BMP580.pdf](../../PCB/datasheet/BMP580.pdf) (Rev 1.2, 2022-02, 74p) |
| 8 | `DS3231MZ+TRL` | `C107410` | ADI / Maxim | SO-8 | `main:U8` | [DS3231MZ.pdf](../../PCB/datasheet/DS3231MZ.pdf) (19-5312 Rev 7, 2015-03, 20p) |
| 9 | `LIS3MDLTR` | `C478483` | ST | LGA-12 (2.0×2.0 mm) | `main:U9` | [LIS3MDLTR.pdf](../../PCB/datasheet/LIS3MDLTR.pdf) (DocID024204 Rev 6, 2017-05, 33p) |
| 10 | `BQ25887RGER` | `C2761614` | TI | VQFN-24 (4×4 mm) | `power:U5` | [BQ25887RGER.pdf](../../PCB/datasheet/BQ25887RGER.pdf) (SLUSD89B, 2019-11, 85p) |
| 11 | `BQ29700DSER` | `C183096` | TI | WSON-6 (1.5×1.5 mm) | `power:U13, U16` | [BQ29700DSER.pdf](../../PCB/datasheet/BQ29700DSER.pdf) (SLUSBU9I, 2024-08, 35p) |
| 12 | `MCP73831T-2ACI/OT` | `C424093` | Microchip | SOT-23-5 | `power:U9, U17` | [MCP73831T-2ACI_OT.pdf](../../PCB/datasheet/MCP73831T-2ACI_OT.pdf) (DS20001984G, 2014-03, 28p) |
| 13 | `TPS62133RGTR` | `C73973` | TI | VQFN-16 (3×3 mm) | `power:U3` | [TPS62133RGTR.pdf](../../PCB/datasheet/TPS62133RGTR.pdf) (SLVSAG7F, 2021-11, 43p) |
| 14 | `TPS63020DSJR` | `C15483` | TI | VSON-14 (3×4 mm) | `power:U11, U14` | [TPS63020DSJR.pdf](../../PCB/datasheet/TPS63020DSJR.pdf) (SLVS916I, 2019-10, 34p) |
| 15 | `SGM2212-3.3XKC3G/TR` | `C3294699` | SGMICRO | SOT-223-3 | `main:U3, U16`, `power:U8` | [SGM2212-3.3XKC3G.pdf](../../PCB/datasheet/SGM2212-3.3XKC3G.pdf) (Rev A.2, 2023-07, 17p) |
| 16 | `TPS7A2033PDBVR` | `C2862740` | TI | SOT-23-5 (`DBV`) | `main:U24` | [TPS7A2033PDBVR.pdf](../../PCB/datasheet/TPS7A2033PDBVR.pdf) (SBVS338H, 2024-07, 63p) |
| 17 | `ESP32-CAM` | — | AI-Thinker | 16p 模組 | `Cam_Mos:U1, U2` | **缺漏**（第三方開發板，詳 §1.5；公開資料） |
| 18 | `ESP32-S3 SuperMini` | — | 第三方載板 | 18p 模組 | `Ground_Terminal:U1` | **缺漏**（載板 `ME6211` 等須實物確認，詳 §1.6） |
| 19 | `CSD16406Q3` | `C2861720` | TI | SON 3.3×3.3 mm | `power:Q1–Q4` | [CSD16406Q3.pdf](../../PCB/datasheet/CSD16406Q3.pdf) (SLPS202B, 2015-12, 12p) |
| 20 | `AOD4184A` | `C5370959` | TECH PUBLIC (非 AOS) | TO-252-3L (DPAK) | `Cam_Mos:Q1–Q4` | [AOD4184A.pdf](../../PCB/datasheet/AOD4184A.pdf) (無版次, 5p) |
| 21 | `AO3400A` | `C5379092` | MSKSEMI (非 AOS) | SOT-23-3L | `main:Q3` | [AO3400A.pdf](../../PCB/datasheet/AO3400A.pdf) (無版次, 7p) |
| 22 | `L8050QLT1G` | `C49581` | LRC | SOT-23 | `main:Q1, Q2, Q4, Q5` | [L8050QLT1G.pdf](../../PCB/datasheet/L8050QLT1G.pdf) (Rev.O, 4p) |
| 23 | `SMBJ5.0A R5G` | `C484018` | TSC | DO-214AA (SMB) | `power:U2` | [SMBJ5.0A.pdf](../../PCB/datasheet/SMBJ5.0A.pdf) (P1812, 8p) |
| 24 | `1206L200PR` | `C151163` | Littelfuse | 1206 SMD | `power:F1` | [1206L200PR.pdf](../../PCB/datasheet/1206L200PR.pdf) (2017-03-22, 6p) |
| 25 | `PESD0402-140` | `C10662` | Littelfuse | 0402 SMD | `main:D1` | [PESD0402-140.pdf](../../PCB/datasheet/PESD0402-140.pdf) (SCD27440 Rev H, 2016-07, 9p) |
| 26 | `LESD5D5.0CT1G` | `C7433850` | KUU | SOD-523 | `main:U11–U13, U26–U28` | [LESD5D5.0CT1G.pdf](../../PCB/datasheet/LESD5D5.0CT1G.pdf) (Rev.-2.0, 5p) |
| 27 | `1N5819HW-7-F` | `C82544` | Diodes Inc. | SOD-123 | `main:D2, D6–D9` | [1N5819HW-7-F.pdf](../../PCB/datasheet/1N5819HW-7-F.pdf) (DS30217 Rev 21-2, 2023-04, 5p) |
| 28 | `SS14` | `C2837270` | JSMICRO | DO-214AC (SMA) | `main:D3, D4` | [SS14.pdf](../../PCB/datasheet/SS14.pdf) (無版次, 2p) |

> **另附**：全部 26 份本機 PDF 均已驗證 `%PDF-` 檔頭與對應型號；`E22-900M22S User Manual v1.3` 已由使用者提供並完成審核，僅待手動歸檔至 `PCB/datasheet/E22-900M22S.pdf`（**勿誤存 20-pin 的 `E22-900MM22S v1.0`**）。

---

## 1. MCU、射頻模組與介面擴充晶片

### 1.1 `ESP32-S3-WROOM-1-N16R2`（`main:U1, U15`）

- **基本資訊**：`C2913205` ｜ Espressif ｜ 16 MB Flash (Quad SPI)、2 MB PSRAM (Quad SPI)、板載 PCB 天線、18.0 × 25.5 × 3.1 mm ｜ `-40 ~ +85 °C` ｜ `v1.3 (2023-11-24)`，Table 1 p.3。
- **電氣參數**（Table 9–14, p.16–18）：
  - `VDD33`：Abs Max `-0.3 ~ 3.6 V`；Recommended **`3.0 ~ 3.6 V`**（typ `3.3 V`）；**外部電源最小電流需求 `0.5 A`**（Table 10 p.16）。
  - I/O 門檻：`VIL = -0.3 ~ 0.25×VDD1`（`≤ 0.825 V` @3.3 V）；`VIH = 0.75×VDD1 ~ VDD1+0.3 V`（`≥ 2.475 V` @3.3 V）。
  - 單腳驅動（`PAD_DRIVER=3`）：`IOH` typ `40 mA`（`VOH ≥ 2.64 V`）；`IOL` typ `28 mA`（`VOL = 0.495 V`）。
  - 峰值耗電（3.3 V, 25 °C）：802.11b @20.5 dBm TX **`355 mA`**；RX HT20 **`95 mA`**；雙核 Modem-sleep 240 MHz `91.7–107.9 mA`（Flash 讀取另加 ~`10 mA`）；Light-sleep `240 µA + 40 µA (PSRAM)`；Deep-sleep `7–8 µA`。
  - ESD / MSL：HBM `±2000 V`、CDM `±500 V`、**MSL 3**（拆封 168 h）；`Tj max` / `θJA`：`無法確認`（模組手冊未列，須另查晶片手冊）。
- **關鍵腳位與接線規則**（Table 3–8, p.10–15）：
  - 電源/地：Pin 1/40 `GND`、Pin 2 `3V3`、Pin 41 `EPAD` (`GND`，九宮格焊盤可選焊但建議焊接散熱)。
  - **天線禁區（Keepout Zone）**：模組頂端 **`18 mm × 6 mm`** 禁止鋪銅與走線（p.10 Fig.3, p.30 Fig.10）。
  - **`EN` (Pin 3)**：Active-High，**禁止浮空**（Table 3 p.11）。建議 RC 延遲：**`R = 10 kΩ`, `C = 1 µF`**（p.28）。
  - **Strapping Pins**（內部弱上下拉 ~`45 kΩ`，`tSU ≥ 0 ms`, `tH ≥ 3 ms`, p.13–16）：
    - `GPIO0` (Pin 27)：預設上拉 (`1`)；**`0` + `GPIO46=0`** 進入 Joint Download Boot。
    - `GPIO3` (Pin 15)：**預設浮空（無內部上下拉）**，若使用需外部固定電位（僅 `EFUSE_STRAP_JTAG_SEL=1` 時切換 JTAG 來源）。
    - `GPIO45` (Pin 26)：預設下拉 (`0`)；`N16R2` 內置 PSRAM **已由 eFuse 固定 `VDD_SPI = 3.3 V`**，不受 GPIO45 影響（p.27）。
    - `GPIO46` (Pin 16)：預設下拉 (`0`)。
  - **`N16R2` 特例**：因採用 2 MB **Quad SPI** PSRAM，`IO35/IO36/IO37`（Pin 28/29/30）**未被佔用**，`IO47/IO48` 為 **3.3 V 域**（非 1.8 V，p.4 註 8、p.12 註 b/c）。
  - **UART0**：`TXD0` (Pin 37, GPIO43) **模組內部已串聯 `499 Ω`**（p.26 Fig.5）；`RXD0` (Pin 36, GPIO44)。
- **官方參考電路（p.28 Fig.7）**：
  - `VDD33` 去耦：`22 µF` + `0.1 µF` 對 `GND`。
  - `EN`：建議 `10 kΩ` 上拉 + `1 µF` 對 `GND`（手動復位按鍵並 `0.1 µF`、串 `0 Ω`）。
  - 原生 USB：`IO19 (D-)`、`IO20 (D+)` 各串 `0 Ω`。
- **陷阱與安全注意**：
  - **禁止超音波清洗／焊接**（p.34 §8.4，可能損壞內部 40 MHz 晶振）。
  - 建議僅過 **1 次**回流焊（峰值 235–250 °C）。
  - 不可由 `CP2102N` 內部 100 mA LDO 供電給 ESP32-S3。

---

### 1.2 `E22-900M22S`（`main:U2`, `Ground_Terminal:U2`）

> **文件版本**：`E22-900M22S User Manual` **v1.3 (2022-10-26, 12p)**（Chengdu Ebyte，已歸檔至 [E22-900M22S.pdf](../../PCB/datasheet/E22-900M22S.pdf)）。**嚴禁與超小型 20-pin 的 `E22-900MM22S` (v1.0, 2022-10-21) 混用！**

- **基本資訊**（v1.3 p.3, p.5）：
  - `C411293` ｜ Chengdu Ebyte ｜ 核心晶片 Semtech **SX1262**（內部 32 MHz TCXO，由內部 `DIO3` 供電，p.7–8）。
  - 封裝：**22-pin SMD（`20.0×14.0×3.0 mm`，1.27 mm 郵票孔 ＋ 板載 IPEX 座，50 Ω 特性阻抗）**。
- **極限與工作參數**（v1.3 §2.1–2.2, p.4–5）：
  - `VCC`：Abs Max **`0 ~ 3.7 V`**（**超過 `3.7 V` 永久燒毀**）；Operating `1.8 ~ 3.7 V`（§1.2 另載 `2.5 ~ 3.7 V`，**建議 `≥ 3.3 V` 以確保最大輸出功率**）。
  - 邏輯電平：**`3.3 V`**（接 `5 V TTL` 有燒毀風險；若被迫接 5 V 須串 `1 kΩ–5.1 kΩ` 且仍不建議）。
  - 阻塞功率（Blocking Power）：max **`10 dBm`**；工作溫度：**`-40 ~ +85 °C`**；工作頻段：`850 ~ 930 MHz`（本專案須避開 Official GPS Tracker `923.75–924 MHz`，現行 `921.5 MHz`）。
  - 耗電流：TX **`119 mA`**（瞬態）、RX **`6.8 mA`**、Sleep **`2 µA`**；**§4.1 明確要求電源設計保留 `≥ 30%` 電流裕度（即至少 `≥ 155 mA`）**。
  - RF / 介面：Max TX power `21.4 / 21.5 / 22.3 dBm` (160 mW)；RX sensitivity `-144 / -146 / -147 dBm` (@0.3 kbps)；SPI `0–10 Mbps`；FIFO `256 B`。
- **完整 22 腳定義**（v1.3 §3, p.5–6）：
  - `1–5, 10–12, 20, 22`：**`GND`**（參考地，必可靠接地）。
  - `6 (RXEN)`：Input，RF 開關接收控制，**High 有效**（接 MCU IO）。
  - `7 (TXEN)`：Input，RF 開關發射控制，**High 有效**（接 MCU IO **或** `DIO2`）。
  - `8 (DIO2)`：I/O，通用 IO；可選連至 `TXEN`，**若接 MCU IO 控 `TXEN` 則不得同時連 `DIO2`，不用時可浮空**（本專案韌體 `setDio2AsRfSwitch(false)`）。
  - `9 (VCC)`：電源 `1.8–3.7 V`（建議加外部陶瓷濾波電容，緊靠 `VCC`/`GND`）。
  - `13 (DIO1)`：I/O，中斷／通用 IO；`14 (BUSY)`：Output，狀態指示；`15 (NRST)`：Input，Active-Low 重置。
  - `16 (MISO)`、`17 (MOSI)`、`18 (SCK)`、`19 (NSS)`：SPI 介面。
  - `21 (ANT)`：50 Ω 郵票孔天線介面。
- **硬體設計、Layout 與回流焊規則**（v1.3 §4.1, §6.1, p.7–9）：
  - **禁止在模組正下方走高頻數位、類比或電源線**；若模組焊於 Top Layer，底部接觸區須大面積鋪地並可靠接地。
  - 遠離變壓器、開關電源與 2.4 GHz USB 3.0 干擾源；天線避免裝入金屬殼體內。
  - **單一天線介面原則**：走 `Pin 21 (ANT)` 郵票孔至 SMA 時，確認模組內部選通且**禁止同時插接 IPEX**。
  - 無鉛回流焊（`Sn96.5/Ag3/Cu0.5`）：預熱 `150–200 °C`（60–120 s）、液相線 `TL = 217 °C`（30–90 s）、峰值 **`230–250 °C`**、25 °C 至峰值總時間 `≤ 8 min`。
- **採購與原廠手冊重大防呆警示**：
  1. **嚴禁誤購 `E22-900MM22S` (v1.0, 2022-10-21)**：`E22-900MM22S` 為 **`10.0×10.0×2.5 mm`、20-pin** 超小型封裝（`1=VCC, 3=NRST, 6=ANT, 9=TXEN, 10=RXEN, 18=DIO3`），**與本專案 `main_Rev2` 及 `Ground_Terminal_Rev2` 22-pin 腳位完全不相容**。
  2. **原廠勘誤**：`E22-900M22S v1.3` p.11 §8.1 天線推薦表誤拷貝自 `433M/490M` 型號；實際 915 MHz 天線型號（`TX915-*`）可參考 `E22-900MM22S v1.0` p.11。

---

### 1.3 `CP2102N-A02-GQFN28R`（`main:U14, U25`）

- **基本資訊**：`C964632` ｜ Silicon Labs ｜ QFN-28 (5×5×0.75 mm, EP 3.25×3.25 mm) ｜ **無獨立 `VIO` 腳（`VIO = VDD`）** ｜ `Rev. 1.5 (2020-11)`，Table 1.1 p.2。
- **電氣參數**（Table 3.1–3.10, p.10–15）：
  - `VDD`：Abs Max `-0.3 ~ 4.2 V`；Recommended **`3.0 ~ 3.6 V`**。
  - `VREGIN`：Abs Max `-0.3 ~ 5.8 V`；Recommended **`3.0 ~ 5.25 V`**。
  - 非電源／非 USB 腳（含 `VBUS`, `RSTb`, `UART`）：`VIO > 3.3 V` 時 Abs Max `5.8 V`；**`VIO < 3.3 V` 時 Abs Max `VIO + 2.5 V`**！
  - `D+` / `D-`：Abs Max `-0.3 ~ VDD + 0.3 V`；內建 `1.5 kΩ` `D+` 上拉與 `36 Ω` (28–44 Ω) 驅動阻抗（Table 3.8 p.14）。
  - 內部 LDO `IREGOUT`：max **`100 mA`**（含 IC 自身耗電）；`VREGIN < 4.1 V` 進入 dropout（max `0.8 V` @100 mA）。
  - 耗電：115200 baud typ `9.5 mA`；Suspend typ `195 µA`；Reset typ `1.3 mA`。
  - 邏輯門檻：`VIH min = VIO - 0.6 V`（@3.3 V = **`2.7 V`**）；`VIL max = 0.6 V`。
  - 熱阻（Table 3.9 p.14）：`θJA = 26 °C/W`、`θJC = 18.8 °C/W`（Center Pad 必焊 `GND`）。
- **關鍵腳位與接線規則**（p.5–9, p.17–19, Table 5.1 p.27–28）：
  - **電源模式**：
    - 啟用內部 LDO：`VREGIN` 接 5 V，`VDD` 為 3.3 V 輸出（切勿直連 5 V），兩腳各自緊靠接 **`4.7 µF + 0.1 µF`**。
    - **停用內部 LDO（Fig. 2.3, p.6）**：**`VREGIN` 與 `VDD` 短接**共接外部 `3.0–3.6 V`，並聯 **`4.7 µF + 0.1 µF`**。
  - **`VBUS` (Pin 8) 分壓器（強制必備！Fig. 2.4–2.6, p.7–9, Rev 1.5 p.46）**：
    - USB `VBUS` → **`22.1 kΩ`** → `Pin 8` → **`47.5 kΩ`** → `GND`。
    - 理由：未上電時 `VIO = 0 V`，直連 5 V 違反 `VIO + 2.5 V` 上限造成漏電/損壞；分壓後 5.0 V 得 **`3.41 V`**（滿足 `VIH ≥ 2.7 V`）。
  - **`RSTb` (Pin 9)**：建議上拉 **`1 kΩ`** 至 `VIO`（GQFN28 即 `VDD`）。
  - **`SUSPENDb` (Pin 11)**：reset 期間會暫時浮高（p.17 §4.1）；若系統敏感須加 **`10 kΩ` 強下拉**。
  - **`NC` (Pin 10)**：**必須浮空**（p.28）。
  - `GND` (Pin 3) 與 Center Pad `EP` (Pin 29)：皆須接 `GND`。
  - 未用 `CTS/DSR/DCD/RI`：手冊未明列強制終端（`無法確認`）。
- **官方參考電路清單**：
  - `VREGIN/VDD`：`4.7 µF + 0.1 µF`；`RSTb`：`1 kΩ` 上拉；`VBUS`：`22.1 kΩ / 47.5 kΩ` 分壓；`D+`/`D-` **無需外部串聯電阻**；ESD 建議 `SP0503BAHTG` 或低電容等效元件（p.7–9）。
- **陷阱**：Rev 1.4 曾誤刪 Fig. 2.6 的 `VBUS` 分壓，Rev 1.5 已特別強調補回；`VIO < VIN < VIO+2.0 V` 時單腳漏電可達 `150 µA`。

---

### 1.4 `MCP23017-E/SS`（`main:U23`）

- **基本資訊**：`C506653` ｜ Microchip ｜ SSOP-28（無 EP）｜ `-40 ~ +125 °C`（`E` 檔）｜ `DS20001952D (Rev D, 2022-06)`，p.1, p.11, p.38。
- **電氣參數**（p.1, p.3–7）：
  - `VDD`：Abs Max `-0.3 ~ +5.5 V`；Operating `1.8 ~ 5.5 V`（`-40 ~ +85 °C`）、`4.5 ~ 5.5 V`（高溫至 `+125 °C`）。
  - I/O 電壓：Abs Max `-0.6 ~ VDD + 0.6 V`（**非 5 V tolerant**）；`GPIO/SCL/SDA/RESET`（Schmitt）：**`VIH ≥ 0.8×VDD`**（@3.3 V = **`2.64 V`**）、`VIL ≤ 0.2×VDD`（`0.66 V`）；`A0–A2`（TTL）：`VIH ≥ 0.25×VDD + 0.8 V`。
  - 電流：總功耗 max `700 mW`；`IVDD` max `125 mA`；單腳 max `25 mA`；`IDD` max `1 mA` (@1 MHz)；Standby `≤ 1 µA` (85 °C)。
  - I²C 時脈：`100 kHz` (1.8–5.5 V)、**`400 kHz` (2.7–5.5 V)**、`1.7 MHz` (4.5–5.5 V)。
  - Reset：`SVDD ≥ 0.05 V/ms`、`TRSTL ≥ 1 µs`。
- **關鍵腳位與 I²C 7-bit 位址真值表**（p.11, p.15 Fig. 3-4）：
  - `VDD` (9)、`VSS` (10)、`SCK/SCL` (12)、`SDA` (13)、`NC` (11, 14)。
  - **`A0 (15), A1 (16), A2 (17)` 與 `RESET# (18)`**：**必須外部偏置，嚴禁浮空**。
  - **I²C 位址**：固定前綴 `0100` + `A2 A1 A0` → `000` = **`0x20`**、`001` = `0x21`、…、`111` = `0x27`。
  - **⚠ Rev D 重大限制：`GPA7` (Pin 28) 與 `GPB7` (Pin 8) 為 `Output Only`！** 不可作為外部輸入；但 POR 預設 `IODIRA/B = 0xFF`（輸入），開機後須寫為 `0`（output）（p.18 §3.5.1）。
- **參考電路**：本手冊**未提供**典型應用電路（去耦電容與 `RESET#` 上拉阻值未明載，`無法確認`；實務建議 `100 nF + 1 µF` 去耦與 `10 kΩ` `RESET#` 上拉）。
- **陷阱**：改寫 `IOCON.BANK` 須使用單 byte write；若用 5 V 供電，`VIH` 高達 `4.0 V`，無法被 3.3 V ESP32-S3 直控。

---

### 1.5 `ESP32-CAM`（`Cam_Mos:U1, U2`）`[公開資料／無本機原廠 PDF]`

- **基本資訊**：AI-Thinker 開發板（ESP32-S + OV2640/OV5640 + MicroSD + Flash LED + **板載 `AMS1117-3.3` LDO**）。
- **電源規則**：建議由 `5V` 腳位輸入（峰值電流需求高，單板建議預留 ≥`1.0–1.5 A` 防 brownout）；`3V3` 腳為板載 LDO 輸出（不使用外部 3.3 V 供電時**留空正常**）。
- **關鍵腳位**：`GPIO0`（下載模式 / Camera XCLK）、`GPIO1/3`（UART0）、`GPIO4`（Flash LED / SD D1）、`GPIO12`（Strapping / SD D2，開機禁 HIGH）、**`GPIO13`（SD D3，本專案用於 1-bit SD 以外的同步脈寬輸入）**、`GPIO16`（PSRAM CS）、`GPIO32`（PWDN）。
- **待補核驗項目（`TBD`）**：須確認實際採購批次之 ESP32-CAM 載板原理圖（`GPIO13` 是否已有外部上拉/下拉電阻與 SD 卡槽連線、板載 `AMS1117` 是否為正品及 12-pin `OV5640` 功耗實測）。

---

### 1.6 `ESP32-S3 SuperMini`（`Ground_Terminal:U1`）`[公開資料／無本機原廠 PDF]`

- **基本資訊**：第三方載板（通常搭載 `ESP32-S3FH4R2`，4 MB Flash / 2 MB PSRAM，板載 USB-C 與 SOT-23-5 3.3 V LDO，常見為 `ME6211` 或相容 `RT9013`）。
- **關鍵參數 `[公開資料／待實物確認]`**：`ME6211` 輸入 `2.0 ~ 6.0 V`、輸出 `3.3 V`、額定 max **`500 mA`**、典型靜態電流 `40 µA`。
- **接腳對應風險**：不同廠商 SuperMini 的 silkscreen 與 `GND/5V/3V3` 排列偶有差異，**且 SOT-23-5 LDO 同時負擔 ESP32-S3 與 `E22-900M22S` 22 dBm TX 時之散熱須實測**；本專案 `Ground_Terminal_Rev2` 需以實板量測確認 LDO 型號與腳位 `1..9`。

---

## 2. 感測器、GNSS 與即時時鐘（RTC）

### 2.1 `MAX-M10S-00B`（`main:U4`）

- **基本資訊**：`C4153167` ｜ u-blox ｜ LCC-18 ｜ Datasheet `UBX-20035208 R03 (2022-06-28, 23p)` ＋ Integration Manual `UBX-20053088 R05 (2026-04-28, 102p)`。
- **電氣參數**（DS Table 11–16, p.11–13）：
  - `VCC`：Abs Max `-0.3 ~ 3.6 V`；Recommended `1.76 ~ 3.6 V`（typ `1.8` / `3.3 V`）；**電源路徑串聯電阻不可 > `0.2 Ω`**（IM p.73）。
  - `V_IO`：Abs Max **`-0.3 ~ VCC + 0.3 V`**（max `3.6 V`）；`VIO_SEL=open` 時 `2.7 ~ VCC`（3.3 V 系統）；`VIO_SEL=GND` 時 `1.76 ~ VCC`（1.8 V ±2%）。
  - **電壓上升斜率限制（關鍵！）**：`VCC` / `V_IO` 須介於 **`25 ~ 35,000 µs/V`**，否則可能永久損壞（DS Table 11 fn.16 p.11）。
  - `V_BCKP`：Abs Max `-0.3 ~ 3.6 V`；Operating `1.65 ~ 3.6 V`。
  - Digital I/O：`VIL max 0.63 V`、`VIH min 0.68×V_IO`、`VOL max 0.4 V`、`VOH min V_IO - 0.4 V`（`±2 mA`；**`TIMEPULSE` 可達 `4 mA`**）；Abs Max `±10 mA`。
  - `VCC_RF`：輸出 **`VCC - 0.1 V`**，max **`50 mA`**（Abs Max `100 mA`）。
  - `RF_IN`：`Prfin` max **`0 dBm`**；預設 low-gain 模式外部增益 max `30 dB`（bypass `10–40 dB`）。
  - 耗電（3.0 V 預設三系統）：啟動湧浪最高 **`100 mA`**；Acquisition `11.5 mA` / Tracking `9.5 mA` + `IV_IO 2.3 mA`；Backup typ `32 µA`。
- **關鍵腳位規則**（DS p.8–10; IM p.25–29, p.73–74）：
  - **`VIO_SEL` (Pin 15)**：**3.3 V 設計必須留空（leave open）**；1.8 V 設計必須接 `GND`（IM p.73–74）。
  - **`V_BCKP` (Pin 6)**：**不使用 hardware backup 時應留空（leave open）**（IM p.74）。
  - **`RESET_N` (Pin 9)**：內部 `10 kΩ`（7–13 kΩ）上拉至 `V_IO`；**嚴禁對 `GND` 接電容**，否則上電易誤重置（IM p.28）。
  - **`TIMEPULSE` (Pin 4) 與 `SAFEBOOT_N` (Pin 18)**：內部經 **`1 kΩ`** 相連！**開機若被拉低將進入 safeboot 模式**（IM p.28–29）。
  - I2C（未使用時留空）：固定預設 **7-bit `0x42`**（`0x84` 8-bit），**僅支援 Fast-mode (400 kHz)**，不支援 100 kHz，clock stretching max `20 ms`（IM p.25）。
  - 未用 PIO 皆有內部上拉，可留空（IM p.28）。
- **官方參考電路（IM p.94–98）**：
  - Active 天線 Bias-T（經 `VCC_RF`）：`L = 27 nH`（GNSS 頻段阻抗 `>500 Ω`、`I > 300 mA`）、旁路 `C = 10 nF` (16 V X7R)、限流電阻 **`R = 10 Ω` (0.25 W)**、DC block `47 pF`（模組內部已有 DC block / B13 notch / LNA / SAW）。
  - `VCC` / `V_IO` 典型圖未強制外加固定去耦值，但須滿足 `≤0.2 Ω` 串阻與 `100 mA` 湧浪。
- **陷阱**：無內建過壓與反接保護；IM §4.3.2 (p.78) 警告 500/800 MHz 區段諧波可能干擾 GNSS，**與 900 MHz LoRa 共存建議加外部 SAW filter**；外接高增益主動天線（`≥10–15 dB`）建議切至 `bypass mode`。

---

### 2.2 `ICM-42688-P`（`main:U5, U18`）

- **基本資訊**：`C1850418` ｜ TDK InvenSense ｜ LGA-14 (2.5×3.0×0.91 mm) ｜ `DS-000347 Rev 1.2 (2020-04-19, 109p)`。
- **電氣參數**（Table 3–4, 8, p.13–14, 18）：
  - `VDD` / `VDDIO`：Abs Max `-0.5 ~ +4 V`；Recommended **`1.71 ~ 3.6 V`**。
  - **電源要求**：雜訊 **`≤ 10 mVpp`**；10%–90% 單調上升時間 **`0.01 ~ 3 ms`**。
  - 耗電（1.8 V, 25 °C）：6-Axis Low-Noise **`0.88 mA`**；Sleep `7.5 µA`。
  - 未上電衝擊耐受：**`20,000 g` (0.2 ms)**；工作溫度 `-40 ~ +85 °C`。
  - 啟動時間：暫存器就緒 `1 ms`、Accel `10 ms`、Gyro `30 ms`。
- **關鍵腳位與 I²C 位址真值表**（Table 9 & Fig. 4–6, p.19–20）：
  - **`AP_CS` (Pin 12)**：I²C/I3C 模式**必接 `VDDIO`**（注意上電預設在 SPI 模式，須依 §12.3 p.57 設定介面暫存器）。
  - **I²C 7-bit 位址**：`Pin 1 (AP_AD0) = GND` → **`0x68`**；`Pin 1 = VDDIO` → **`0x69`**。
  - **`RESV` 規則**：**`Pin 7` 必接 `GND`**；`Pin 2, 3, 10, 11` 可 NC 或接 `GND`（官方圖 p.20 將 `7, 11` 接地）。
  - **`Pin 9 (INT2/FSYNC/CLKIN)`**：若不用 `FSYNC`，Table 9 建議接 `GND`（若保留作 `INT2` 輸出則不可硬接地）。
- **官方參考電路（Fig. 5–6, p.20; Table 10, p.21）**：
  - `VDD` (Pin 8)：**`2.2 µF` + `0.1 µF`** (X7R) 對 `GND`。
  - `VDDIO` (Pin 5)：**`10 nF`** (X7R) 對 `GND`。
  - I²C Pull-up：官方範例 `10 kΩ`（依速率與 bus 電容調整）。
- **陷阱**：PDF 文字層將 `µF` 誤轉 `mF`（經影像確認實為 `µF`）；`AD0=0` (`0x68`) 會與 `DS3231MZ` 撞位址！

---

### 2.3 `BMP580`（`main:U7, U22`）

- **基本資訊**：`C22391138` ｜ Bosch ｜ LGA-10 (2.0×2.0×0.75 mm) ｜ `BST-BMP580-DS004-02 Rev 1.2 (2022-02, 74p)`。
- **電氣參數**（Table 4–6, p.10–13）：
  - `VDD`：Abs Max `-0.3 ~ 4.3 V`；Operating **`1.71 ~ 3.6 V`**。
  - `VDDIO`：Abs Max `-0.3 ~ 4.3 V`；Operating **`1.08 ~ 3.6 V`**。
  - 上升時間（10%–90%）：**`0.01 ~ 10 ms`**；**若 `< 10 µs` 須在 `VDD` / `VDDIO` 各串 `10 Ω` 電阻**（p.13 fn.a, p.49 Fig. 23）。
  - 耗電：`ipeak max 260 µA`；HR (30 Hz) `75–80 µA`；Deep Standby `0.55 µA`。
  - 時脈：I²C `100 ~ 1000 kHz`；SPI `12 MHz` (`VDDIO ≥ 1.62 V`)。
- **關鍵腳位與 I²C 位址真值表**（Table 28 p.46; §5.6 p.38）：
  - 所有 `VSS` (`Pin 3, 8, 9`) 必接 `GND`。
  - **I²C 7-bit 位址**：`Pin 5 (SDO) = GND` → **`0x46`**；`Pin 5 = VDDIO` → **`0x47`**（禁浮接）。
  - `CSB` (Pin 6)：內建 `100 kΩ` pull-up；I²C 模式最安全作法為**硬接 `VDDIO`**（避免拉低停用 I²C）。
  - `INT` (Pin 7)：不用時建議接 `GND`（保持 `int_en=0`）。
- **官方參考電路（Fig. 21–23, p.48–49）**：`VDD` (10) 與 `VDDIO` (1) 各接 **`100 nF`** 對 `GND`；快速上電（`<10 µs`）兩路各加 **`10 Ω`** 串聯電阻。
- **陷阱**：NVM 寫入限 `0–65 °C`（最多 10,000 次）；對特定組態暫存器寫入後讀出禁 hybrid burst（`CSB idle ≥ 1 µs`）。

---

### 2.4 `DS3231MZ+TRL`（`main:U8`）

- **基本資訊**：`C107410` ｜ ADI / Maxim ｜ SO-8 ｜ `19-5312 Rev 7 (2015-03, 20p)`。
- **電氣參數**（p.2–4）：
  - `VCC` / `VBAT`：Abs Max `-0.3 ~ +6.0 V`；Operating **`2.3 ~ 5.5 V`**；`VPF` `2.45 / 2.575 / 2.70 V`。
  - 邏輯：`SDA`/`SCL`/`INT#` pull-up 可獨立拉至最高 `5.5 V`；`VOL = 0.4 V @ 3 mA`（`RST#` `1 mA`）。
  - 耗電：`VCC` 待機 `130 µA`；`VBAT` 計時 typ `2 µA` (max `3 µA`)；**每 10 s 溫度轉換脈衝 `575–650 µA` (10 ms)**！
  - 工作溫度：`-45 ~ +85 °C`（表列）；I²C max **`400 kHz`**（無 clock stretching）。
- **關鍵腳位規則**（p.7–10, p.17–18）：
  - **I²C 7-bit 位址**：固定 **`0x68`**（不可改）。
  - `32KHZ` (Pin 1)：Open-drain，不用可留空，使用須外接 pull-up（`1 kΩ–10 MΩ`）。
  - `INT#/SQW` (Pin 3)：Open-drain，不用可留空，**使用必須外接 pull-up（`1 kΩ–10 MΩ`）**。
  - **`RST#` (Pin 4)**：內部已有 **`50 kΩ` pull-up 至 `VCC`**，**嚴禁外接 pull-up 電阻**（p.7, p.18）。
  - `VBAT` (Pin 6)：不用**必須接 `GND`**（Fig. 4 p.9）；作備援電源且電池模式不通訊時可省略電容。
- **官方參考電路（p.1, p.7, p.18）**：`VCC` 去耦 **`0.1 ~ 1.0 µF`**；`SCL`/`SDA`/`32KHZ`/`INT#` 外接 pull-up；`RST#` 無外部 pull-up。
- **陷阱**：首次接 `VBAT` 建議先上 `VCC` 再裝電池（p.10，原文圖片將 `µF` 誤印為 `nf`）；電池模式具 `575–650 µA` 脈衝，須留意鈕扣電池內阻。

---

### 2.5 `LIS3MDLTR`（`main:U9`）

- **基本資訊**：`C478483` ｜ STMicroelectronics ｜ LGA-12 (2.0×2.0×1.0 mm) ｜ `DocID024204 Rev 6 (2017-05, 33p)`。
- **電氣參數**（Table 5–8, p.9–12）：
  - `Vdd`：Abs Max `-0.3 ~ 4.8 V`；Operating **`1.9 ~ 3.6 V`**。
  - `Vdd_IO`：Abs Max `-0.3 ~ 4.8 V`；Operating **`1.71 V ~ Vdd + 0.1 V`**（須與 `Vdd` 同時上電）。
  - 耗電（2.5 V, 20 Hz）：HR `270 µA`、LP `40 µA`、PD `1 µA`。
  - 磁場額定：`FS = ±4/8/12/16 gauss`；`>50 gauss` 開始產生偏移劣化；**`>1000 gauss` 可能永久損壞**。
  - I²C：`100 / 400 kHz`；SPI：`10 MHz`。
- **關鍵腳位與 I²C 位址真值表**（Table 2 p.7; Table 11 p.17）：
  - **I²C 7-bit 位址（`SA1` 控制 bit 1，非 LSB！）**：`Pin 9 (SDO/SA1) = GND` → **`0x1C`**；`Pin 9 = Vdd_IO` → **`0x1E`**（禁浮接）。
  - `Pin 10 (CS)`：接 **`Vdd_IO`** 啟用 I²C。
  - **`Pin 2, 12 (Res)`**：Table 2 明載 **必接 `GND`**（Fig. 5 示意圖漏畫，以 Table 2 為準）。
  - **`Pin 4 (C1)`**：**必須接 `100 nF` 至 `GND`**。
- **官方參考電路（Fig. 5, p.14）**：`C1 = 100 nF`（Pin 4）、`Vdd` (Pin 5) 接 **`1 µF` + `100 nF`**；`SCL/SDA` 接 pull-up。
- **陷阱**：§4.3 (p.15) 警告 `>10 mA` 大電流走線須遠離磁力計；多 byte 讀取時 `SUB[7]` 須設 `1` 啟用自動遞增。

---

## 3. 電源管理晶片（充電器、保護 IC、DC-DC 與 LDO）

### 3.1 `BQ25887RGER`（`power:U5`）

- **基本資訊**：`C2761614` ｜ TI ｜ VQFN-24 `RGE` (4×4 mm, EP) ｜ I²C 2S 2A Boost Charger w/ Cell Balancing ｜ `SLUSD89B (2019-11, 85p)`。
- **電氣參數**（p.6–10）：
  - `VBUS`：Abs Max `-0.3 ~ 20 V`；Operating **`3.9 ~ 6.2 V`**（OVP rising 6.2–6.6 V）。
  - `BAT`, `SNS`, `MID`, `CBSET`：Abs Max `-0.3 ~ 12 V`；`VBAT` max `9.2 V`；預設 `VCELLREG = 4.20 V/cell (±0.5%)`。
  - `PMID` Abs Max `8.5 V`、`SW` `13 V`、`BTST` `19 V` (`BTST-SW` max `6 V`)。
  - `REGN`, `STAT`, `PG#`, `TS`, `SDA`, `SCL`, `INT#`, `CD`, `PSEL`：Abs Max **`-0.3 ~ 6 V`**；`ILIM` Abs Max **`5 V`**。
  - `VREGN`：4.7 / **`4.8`** / 5.15 V（限流 50 mA）；`fSW = 1.5 MHz`；充電 max `2.2 A`（預設 `1.50 A`）；`IINMAX` 500–3300 mA。
  - 熱阻：**`θJA = 32.4 °C/W`**、`θJC(bot) = 3.7 °C/W`；`TSHUT = 150 °C`。
- **關鍵腳位規則**（p.4–5, 16–26, 69）：
  - **I²C 位址（⚠ 官方文件內部衝突！）**：p.27 寫 `0x6A`，但 **p.29 Fig. 17 與 p.31 Register Maps 明確定義為 `0x6B`**（`1101 011`），須以實板 I²C Scan 確認！
  - **`PSEL` (Pin 24)**：**HIGH** = USB Host (**`IINDPM = 500 mA`**, 停用 ICO)；**LOW** = Adapter (**`IINDPM = 3.0 A`**, 啟用 ICO)。
  - **`CD` (Pin 3)**：Active-High Chip Disable（內部下拉 `900 kΩ`）。
  - **`TS` (Pin 7)**：**必須由 `REGN` 分壓！** JEITA 門檻以 **`% of V_REGN`** 判斷：`VT1 (0°C) = 73.25%`、`VT2 (10°C) = 68.25%`、`VT3 (45°C) = 44.75%`、`VT5 (60°C) = 34.375%`。超出 T1–T5 視窗即停充！
  - **`ILIM` (Pin 8)**：接 `R_ILIM` 至 `GND`；**不可浮空（浮空 = 限流 0！）**；不用時須短接 `GND`。
  - **`MID` (Pin 9)**：**必串 `300 Ω`** 接 2S 中點（防反接保護）。
  - **`CBSET` (Pin 10)**：串 `R_CBSET` 接 2S 中點；**平衡電流上限 `400 mA`**（預設 `CB_AUTO_EN = 1`、`CB_ACTIVE = 2 min`）。
  - `PG# (1)`, `STAT (2)`, `INT# (6)`：Open-drain（max sink `6 mA`）。
- **設計公式與 Fig. 69 參考電路（p.20, 23, 26, 69–71）**：
  - 平衡電流：$$I_{CB\_LIM} = \frac{V_{CELLREG}}{R_{CBSET} + R_{DSON\_QCBX}}$$（$R_{DSON\_QCBX} \approx 1\ \Omega$；若 $R_{CBSET} = 9.5\ \Omega$，連續功耗 $I^2 R \approx 1.52\text{ W}$！）
  - 輸入限流：$$I_{INMAX} = \frac{K_{ILIM}}{R_{ILIM}}$$（$K_{ILIM} = 1110\text{ A}\cdot\Omega$ typ / `1276` max；Fig. 69 用 `383 Ω` ≈ `2.9 A`）。
  - `TS`（103AT NTC, 0–60 °C）：`REGN → 5.23 kΩ → TS → (30.1 kΩ ∥ 10 kΩ NTC) → GND`。
  - 外部必備：`VBUS` `≥1 µF`、`PMID` `≥10 µF`（最佳 `44 µF`, 25 V+）、`L = 1 µH`、`BTST–SW = 47 nF`、`REGN = 4.7 µF`、`SNS = ≥44 µF` (16 V+)、`BAT = ≥10 µF`（derated）。
  - 電感漣波：$$I_{RIPPLE} = \frac{V_{BUS}(V_{SYS}-V_{BUS})}{V_{SYS}\cdot f_{SW}\cdot L}$$

---

### 3.2 `BQ29700DSER`（`power:U13, U16`）

- **基本資訊**：`C183096` ｜ TI ｜ WSON-6 `DSE` (1.5×1.5×0.75 mm) ｜ 單節鋰電保護 IC ｜ `SLUSBU9I (2024-08, 35p)`。
- **電氣參數與 `BQ29700` 精確門檻**（p.3–6）：
  - `BAT–VSS`：Abs Max `-0.3 ~ 12 V`；Operating `1.5 ~ 8 V`。`V-`：`BAT - 28 V ~ BAT + 0.3 V`。
  - 靜態電流：正常 max `5.5 µA`、Power-down `0.1 µA`；`θJA = 190.5 ~ 250 °C/W`。
  - **保護閾值（以 p.3 型號表為準，勿用 p.19 泛用表）**：
    - **OVP（過充）**：**`4.275 V ±10 mV`**，延遲 `1.25 s`，遲滯 `100 mV`。
    - **UVP（過放）**：**`2.800 V ±50 mV`**，延遲 `144 ms`，遲滯 `100 mV`。
    - **OCC（充電過流）**：**`-100 mV ±10 mV`**，延遲 `8 ms`。
    - **OCD（放電過流）**：**`+100 mV ±10 mV`**，延遲 `20 ms`。
    - **SCD（短路）**：**`500 mV ±100 mV`**，延遲 `250 µs`。
- **關鍵接法與背對背 N-MOSFET 方向（Fig. 9-1, p.19）**：
  - `Pin 1 (NC)`：浮空。`Pin 4 (VSS)`：接 `CELLN`。
  - `Pin 5 (BAT)`：經 **`R_BAT = 330 Ω`** 接 `CELLP`，並接 **`C_BAT = 0.1 µF`** 至 `VSS`。
  - `Pin 6 (V-)`：經 **`R_V- = 2.2 kΩ`** 接 `PACK-`。
  - **背對背雙 N-MOSFET 必為 Common-Drain**：
    - `DSG` FET（`Gate ← DOUT Pin 3`）：`Source = CELLN/VSS`，`Drain = 中點`。
    - `CHG` FET（`Gate ← COUT Pin 2`）：`Source = PACK-`，`Drain = 中點`。
  - 導通電阻公式：$$R_{DS(on),total} \le \frac{V_{OCD}}{I_{DSG,max}}$$
- **陷阱**：Fig. 9-8 (p.22) 右側 5 MΩ 選配洩放電阻誤畫成串聯在 `DOUT–G`，正確接法應依 p.4/20 跨接 `G–S`。

---

### 3.3 `MCP73831T-2ACI/OT`（`power:U9, U17`）

- **基本資訊**：`C424093` ｜ Microchip ｜ SOT-23-5 (`OT`) ｜ 1S 4.20 V 500 mA 線性充電器 ｜ `DS20001984G (2014-03, 28p)`。
- **電氣參數**（p.3–5, 25）：
  - `VDD`：Abs Max `7.0 V`；Operating **`3.75 ~ 6.0 V`**（UVLO rising `3.45 V` typ）。
  - `VREG` (`-2` 版)：**`4.20 V ±0.75%`**；`-AC` 選項：`IPREG = 10%`、`ITERM = 7.5%`、`VPTH = 66.5%` (~`2.79 V`)、`VRTH = 96.5%` (~`4.05 V`)。
  - `IREG`：`15 ~ 500 mA`（`R_PROG = 2 ~ 67 kΩ`）。
  - 熱阻：**`θJA = 230 °C/W`**（4 層最小銅箔）；`TSD = 150 °C`。
- **腳位規則**：
  - `STAT (1)`：**Tri-State**（Shutdown/無電池 `High-Z`；充電中 `LOW`；充飽 `HIGH`），不可把 5 V `VDD` 驅動端直連 3.3 V MCU。
  - `VSS (2)` 地；`VBAT (3)` 接 **`≥4.7 µF`**；`VDD (4)` 接 **`4.7 µF`**；`PROG (5)` 接 `R_PROG` 至 `VSS`。
- **設計公式（p.15, 18）**：
  $$I_{REG}\text{ (mA)} = \frac{1000\text{ V}}{R_{PROG}\text{ (k}\Omega\text{)}}, \qquad P_D = (V_{DD,max} - V_{PTH,min}) \times I_{REG,max}$$
- **陷阱**：無 Power-Path Load Sharing！充電同時若負載抽電超過 `ITERM`（500 mA 時僅 `37.5 mA`），充電器將無法判斷充飽截止；且 5 V / 500 mA 在 SOT-23-5 最差功耗達 **`1.40–1.54 W`**，必然觸發熱限流。

---

### 3.4 `TPS62133RGTR`（`power:U3`）

- **基本資訊**：`C73973` ｜ TI ｜ VQFN-16 `RGT` (3×3 mm, EP) ｜ Fixed 5.0 V / 3 A 同步降壓 ｜ `SLVSAG7F (2021-11, 43p)`。
- **電氣參數**（p.4–5）：
  - `AVIN/PVIN`：Abs Max `-0.3 ~ 20 V`；Recommended **`3.0 ~ 17 V`**。
  - **`DEF, FSW, FB, PG, VOS`：Abs Max 僅 `7 V`（切勿上拉至 >7 V `VIN`！）**。
  - `VOUT`：`DEF=LOW` **`5.0 V ±1.8%`**、`DEF=HIGH` `5.25 V`；連續 max `3 A`、`ILIMF = 4.2 A` typ。
  - `FSW=LOW`: **`2.5 MHz`**；`FSW=HIGH`: `1.25 MHz`；`θJA = 45 °C/W`。
- **腳位規則與 Fig. 9-43 參考電路（p.3, 14–16, 26）**：
  - `PVIN (11,12)`、`AVIN (10)`、`EN (13)` 同接輸入（`10 µF` + `0.1 µF`）；`AGND (6)`、`PGND (15,16)`、`EP` 連 GND。
  - Fixed 5 V 接法：`FB (5)`、`FSW (7)`、`DEF (8)` 皆接 **`GND`**；`SS/TR (9)` 接 **`3.3 nF`** ($t_{SS} = C_{SS}\cdot 1.25/2.5\mu\text{A} \approx 1.65\text{ ms}$)。
  - `SW (1–3)` 接 **`2.2 µH`**（`XFL4020-222ME_`）或 `1 µH` + **`≥22 µF`**；`VOS (14)` Kelvin 接 `VOUT`；`PG (4)` 經 `100 kΩ` 上拉至 `VOUT`。

---

### 3.5 `TPS63020DSJR`（`power:U11, U14`）

- **基本資訊**：`C15483` ｜ TI ｜ VSON-14 `DSJ` (3×4 mm, EP) ｜ 4 A 開關升降壓（Adjustable）｜ `SLVS916I (2019-10, 34p)`。
- **電氣參數**（p.5–6）：
  - **`VIN, VINA, VOUT, EN, PS/SYNC, FB, PG`**：Abs Max `-0.3 ~ 7 V`；Recommended **`VIN/VINA: 1.8 ~ 5.5 V`**、**`VOUT: 1.2 ~ 5.5 V`**。（嚴禁接 2S 電池 `8.4 V`！）
  - `V_FB`：PWM 模式 **`500 mV ±1%`**；`fSW = 2.4 MHz`；平均開關限流 `ISW = 4.0 A` typ（Boost max ~`2 A`）。
  - 熱阻 `θJA = 41.8 °C/W`；**`VIN/VINA/L1` HBM ESD 僅 `±500 V`**。
- **關鍵腳位規則**（p.4, 8, 13, 15, 21, 23）：
  - **`VINA` (Pin 1)（重要 Rev G–I 規定！）**：晶片內部已具 `VIN → VINA` 電阻，**Rev G 起移除 `VINA–VIN` 外部直連**；僅須接 **`0.1 µF` 至 `GND`（嚴禁 `> 0.22 µF`！）**（p.15 §8.2.2.5）。
  - **`EN` (12)**、`PS/SYNC` (13)：**不可浮空**（`PS/SYNC=HIGH` 強制 PWM、`LOW` 省電）。
  - `PG` (14)：不用可浮空；`GND (2)` 與 `PGND (EP)` 單點連接。
- **設計公式與參考電路（p.13–16, 21 Fig. 28）**：
  - 輸出電壓：$$V_{OUT} = V_{FB}\left(1 + \frac{R_1}{R_2}\right) \quad (V_{FB}=0.5\text{ V})$$
  - Boost 峰值電流：$$D = \frac{V_{OUT}-V_{IN}}{V_{OUT}}, \qquad I_{PEAK} = \frac{I_{OUT}}{\eta(1-D)} + \frac{V_{IN}\cdot D}{2 f_{SW} L}$$
  - 推薦 LC：`1.0 µH` + `2×22 / 3×22 / 4×22 µF`；`1.5 µH` + `3×22 ~ ≥100 µF`（注意 Table 1 中 `1.0 µH` 未列入 `≥100 µF`！）。
  - **2 A 負載瞬態前饋 RC（Fig. 28, p.21）**：在 `R1 (1 MΩ)` 兩端並聯 **`68 kΩ` 串 `4.7 pF`**。

---

### 3.6 `SGM2212-3.3XKC3G/TR`（`main:U3, U16`, `power:U8`）

- **基本資訊**：`C3294699` ｜ SGMICRO ｜ SOT-223-3 ｜ 800 mA Fixed 3.3 V LDO ｜ `Rev. A.2 (2023-07, 17p)`。
- **電氣參數**（p.3, 5–6）：
  - `VIN`：Abs Max `22 V`；Operating `2.7 ~ 20 V`；`VOUT = 3.3 V ±1%`（全溫 ±1.5%）；`IOUT max = 800 mA`。
  - `VDROP`：max `80 mV` @100 mA、`380 mV` @500 mA、`610 mV` @800 mA。
  - `PSRR = 80 dB` (@120 Hz)；Noise `~66 µVrms`；`TSHDN = 165 °C`；**`θJA = 117 °C/W`**。
- **關鍵接線與穩定性規則（極重要！p.3–4, 10）**：
  - Pin 1 `GND`、Pin 2 `VOUT`、Pin 3 `VIN`、**散熱片 `TAB` = `VOUT`（絕非 `GND`！）**。
  - **`CIN`**：`≥1 µF` effective（建議 `≥2.2 µF`）。
  - **`COUT`（穩定性窗口！）**：**有效容值必須落在 `1 µF ~ 10 µF` 範圍**（p.3–4）。超過上限恐影響環路相位裕度與瞬態穩定性！
- **熱設計**：`5 V → 3.3 V @ 800 mA` 時 $P_D = 1.36\text{ W}$、溫升 $+159\ ^\circ\text{C}$（必觸發熱關斷）。

---

### 3.7 `TPS7A2033PDBVR`（`main:U24`）

- **基本資訊**：`C2862740` ｜ TI ｜ SOT-23-5 (`DBV`) ｜ 300 mA Ultra-Low-Noise Fixed 3.3 V LDO（`P` 版含 `150 Ω` 主動放電）｜ `SBVS338H (2024-07, 63p)`。
- **電氣參數**（p.5–7）：
  - `VIN, VEN`：Abs Max `-0.3 ~ 6.5 V`；Recommended **`VIN: 3.6 ~ 6.0 V`**（`VOUT + 0.3 V` 以上確保穩壓）。
  - `VDROP` max **`145 mV` @300 mA**；`PSRR = 95 dB` (@1 kHz) / `75 dB` (@100 kHz)；Noise **`7 µVRMS`**。
  - `EN`：內部 smart `500 kΩ` pulldown（浮空關閉）；不用控時直連 `IN`。
  - `θJA = 187.1 °C/W`；`TSD = 165 °C`；`P` 版主動放電 `150 Ω`（逆電流限 ≤5% 額定）。
- **腳位與參考電路（Fig. 7-4, p.30）**：`IN (1)`、`GND (2)`、`EN (3)`、`N/C (4, 無內部連接，可懸空或接 GND)`、`OUT (5)`；`CIN ≥ 1 µF`（`0.47 µF` eff）、**`COUT = 1 ~ 200 µF` (`ESR ≤ 100 mΩ`)**。
- **熱提醒**：`5.0 V → 3.3 V @ 300 mA` 時 $P_D = 0.51\text{ W}$，溫升 **`+95.4 °C`**；供應 GPS（~`15–100 mA`）則溫升低且合理。

---

## 4. 關鍵功率半導體與保護元件

| 元件 (LCSC) | 類型／製造商／封裝 | 腳位對應 | 關鍵額定值（來源 PDF） | 關鍵應用判讀 |
|---|---|---|---|---|
| **`CSD16406Q3`** (`C2861720`) | N-MOSFET / TI / SON 3.3×3.3 | `1–3=S`, `4=G`, `5–8 & EP=D` | $V_{DS}=25\text{ V}$, $V_{GS}=-12/+16\text{ V}$, $V_{GS(th)}=1.4/1.8/2.2\text{ V}$, $R_{DS(on)}$: `5.9/7.4 mΩ` @4.5 V（3.3 V 曲線目測 ~`8–9 mΩ`）, $I_D=60\text{ A}$(pkg), $Q_g=5.8\text{ nC}$, $R_{\theta JA}=45\text{–}55\ ^\circ\text{C/W}$ | `BQ29700` 官方推薦料；低溫 `3.0 V` 附近 $R_{DS(on)}$ 上升須重驗 OCC/OCD |
| **`AOD4184A`** (`C5370959`) | N-MOSFET / **TECH PUBLIC** / TO-252 | `1=G`, `2 & Tab=D`, `3=S` | $V_{DS}=40\text{ V}$(p.1 Features 誤植 60V), $V_{GS}=\pm 20\text{ V}$, **$V_{GS(th)}=1.0/1.5/\mathbf{3.0\text{ V}}$**, $R_{DS(on)}$: `12/17 mΩ` @4.5 V、**3.3 V 未保證（曲線陡升 `>30 mΩ`）**, $I_D=53\text{ A}$ | **❌ 不可用 3.3 V GPIO 直推！**須 ≥4.5 V 驅動或換邏輯電平 MOSFET |
| **`AO3400A`** (`C5379092`) | N-MOSFET / **MSKSEMI** / SOT-23 | `G/S/D` (圖未標號，依標準 `1=G,2=S,3=D`) | $V_{DS}=30\text{ V}$, $V_{GS}=\pm 12\text{ V}$, $V_{GS(th)}=0.5/0.9/1.2\text{ V}$, $R_{DS(on)}$: `24/36 mΩ` @4.5 V（**2.5/3.3 V 未列表**）, $I_D=5.8\text{ A}$, $R_{\theta JA}=80\ ^\circ\text{C/W}$ | 輕載（如蜂鳴器 `<100 mA`）3.3 V 可導通；大電流不建議僅 3.3 V 驅動 |
| **`L8050QLT1G`** (`C49581`) | NPN BJT / LRC / SOT-23 | `1=B`, `2=E`, `3=C` | $V_{CEO}=25\text{ V}$, $I_C=800\text{ mA}$, $h_{FE}=150\text{–}300$, $V_{CE(sat)}\le 0.5\text{ V}$, $P_D=225\text{ mW}$ (FR-5, $556\ ^\circ\text{C/W}$) | ESP32 自動下載電路合適；連續 `800 mA` 會超功耗 |
| **`SMBJ5.0A`** (`C484018`) | 單向 TVS / TSC / SMB | 色環 = Cathode | $V_{RWM}=5.0\text{ V}$, $V_{BR}=6.4\text{–}7.0\text{ V}$, **$V_C=9.2\text{ V}$** @68 A, $I_R\le 800\ \mu\text{A}$, $C_J\approx 5\text{–}6\text{ nF}$ (0 V) | 僅限電源軌（漏電大）；**`V_C=9.2 V` 高於 `1206L200` `Vmax=6 V`** |
| **`1206L200PR`** (`C151163`) | PPTC / Littelfuse / 1206 | 無極性 | **$V_{max}=6\text{ Vdc}$**, $I_{hold}=2.00\text{ A}$ (**60 °C 降為 `1.50 A`**), $I_{trip}=3.50\text{ A}$, $R_{1max}=0.080\ \Omega$, $t_{trip}\le 1.5\text{ s}$ @8 A | 2 A 時壓降可達 `0.16 V`；高溫裕度須依 `1.50 A` 評估 |
| **`PESD0402-140`** (`C10662`) | 雙向 ESD / Littelfuse / 0402 | 無極性 | $V_{DC}=14\text{ V}$, $C_p=\mathbf{0.25\text{ pF}}$ typ, $V_{T(TLP)}=250\text{ V}$, $V_C=40\text{ V}$, 1.575 GHz IL `~-0.06 dB` | **✅ 極適合 GPS `RF_IN`**；**嚴禁用於電源軌** |
| **`LESD5D5.0CT1G`** (`C7433850`) | 雙向 ESD / KUU / SOD-523 | 無極性 | $V_{RWM}=5\text{ V}$, $V_{BR}=5.6\text{–}8\text{ V}$, $V_C=10\text{ V}$ @1 A, **$C_J$ max `20 pF`** (0 V; typ ~4.6 pF @3.3 V), MSL 3 | USB FS 12 Mbps 勉強可用但 worst-case 偏高；**禁用於 HS 480 Mbps** |
| **`1N5819HW-7-F`** (`C82544`) | Schottky / Diodes / SOD-123 | `1=K`(色環), `2=A` | $V_R=40\text{ V}$, $I_F=1.0\text{ A}$, $V_F\le 0.450\text{ V}$ @1 A, $I_R$ (4 V, 100 °C) max `2 mA`, $R_{\theta JA}=225\ ^\circ\text{C/W}$ | $V_F$ 低但散熱弱；OR-ing 連續 1 A 溫升 ~`101 °C` |
| **`SS14`** (`C2837270`) | Schottky / JSMICRO / SMA | 色環 = Cathode | $V_R=40\text{ V}$, $I_F=1.0\text{ A}$, $V_F\le 0.55\text{ V}$ @1 A, $I_R$ (40 V, 100 °C) `10 mA`, $R_{\theta JA}=75\ ^\circ\text{C/W}$, $T_J\le 125\ ^\circ\text{C}$ | 散熱優於 `1N5819HW`；但 $V_F$ 上限較高 |
| **`AOD4185`** (`C400894`) | P-MOSFET / AOS / TO-252 (DPAK) | `1=G`, `2 & Tab=D`, `3=S` | $V_{DS}=-40\text{ V}$, $V_{GS}=\pm 20\text{ V}$, $I_D=-40\text{ A}$, $V_{GS(th)}=-1.7/-1.9/-3.0\text{ V}$, $R_{DS(on)} < 15\text{ m}\Omega$ @`-10 V` / **`< 20 mΩ` @`-4.5 V`**, $R_{\theta JA}=41/50\ ^\circ\text{C/W}$ | **✅ 2026-12-30 新導入（`Cam&Mos:Q1, Q3`）**：搭配 `L8050` 前級作 High-Side 切換（[AOD4185.pdf](../../PCB/datasheet/AOD4185.pdf)） |
| **`SN74LVC1G125DBVR`** (`C23654`) | 單通道三態緩衝器 / TI / SOT-23-5 | `1=OE#`, `2=A`, `3=GND`, `4=Y`, `5=VCC` | $V_{CC}=1.65\text{–}5.5\text{ V}$, 支援 **`Ioff` Partial Power-Down**（掉電隔離漏電 `±10 µA max`）, `IOL/IOH = ±32 mA` @`4.5 V` | **✅ 2026-12-30 新導入（`main:U29–U31`）**：跨電源域 `TX`/`RX`/`GPS_TX` 零倒灌隔離（[SN74LVC1G125DBVR.pdf](../../PCB/datasheet/SN74LVC1G125DBVR.pdf)） |
| **`B340A-13-F`** (`C85098`) | Schottky / Diodes Inc. / SMA (DO-214AC) | `1=K`(色環), `2=A` | $V_{RRM}=40\text{ V}$, $I_O=3.0\text{ A}$, $V_F \le 0.50\text{ V}$ @3 A, $I_R \le 500\ \mu\text{A}$ @40 V, $I_{FSM}=80\text{ A}$ | **✅ 2026-12-30 新導入（`Cam&Mos:D1, D2`）**：取代原案 `SS34`（庫名稱唯一）作感性負載續流二極體（[B340A-13-F.pdf](../../PCB/datasheet/B340A-13-F.pdf)） |
| **`USBLC6-2SC6`** (`C7519`) | 專用 USB ESD 陣列 / ST / SOT-23-6L | `1&6=I/O1`, `2=GND`, `3&4=I/O2`, `5=VBUS` | $V_{RWM}=5.25\text{ V}$, $V_{BR}=6\text{ V}$, $C_{IO} \le \mathbf{3.5\text{ pF}}$ max, $I_R \le 150\text{ nA}$ max, IEC 61000-4-2 15 kV air / 8 kV contact | **✅ 2026-12-30 新導入（`main:U11, U26`）**：取代 `LESD5D5.0CT1G` 保護 USB1/USB2（[USBLC6-2SC6.pdf](../../PCB/datasheet/USBLC6-2SC6.pdf)） |
| **`FXL0420-1R5-M`** (`C167205`) | 模壓電感 / Cjiang / SMD 4.4×4.2 mm | 無極性 | $L = 1.5\ \mu\text{H}$ (±20%), $I_{rms}=5\text{ A}$, **$I_{sat}=6\text{ A}$**, $DCR=46\text{ m}\Omega$ | **✅ 2026-12-30 新導入（`power:L1, L2`）**：提升 `TPS63020` 低壓滿載 $I_{sat}$ 裕度與 `≥100 µF` 穩定性（[FXL0420-1R5-M.pdf](../../PCB/datasheet/FXL0420-1R5-M.pdf)） |
| **`1812L260/16MR`** (`C207075`) | PPTC / Littelfuse / 1812 | 無極性 | **$V_{max}=16\text{ Vdc}$**, $I_{hold}=2.6\text{ A}$, $I_{trip}=5.0\text{ A}$, $R_{min/max}=15/50\text{ m}\Omega$ | **✅ 2026-12-30 新導入（`power:F1`）**：消除與 `SMBJ5.0A` `Vc=9.2 V` 的耐壓間隙（[1812L260-16MR.pdf](../../PCB/datasheet/1812L260-16MR.pdf)） |
