# Rocket 2027 Rev2 航電全系統原理圖審查報告（`rocket_main_smd_Rev2`）

> 2027-01-02　Rev2 供電改依 [ADR-0079](../adr/0079-rev2-power.md)。下文保留原版紀錄，舊網表與檢查結果不適用於本次修改。

## 2027-01-02　#8 原理圖複核

EasyEDA MCP 匯出後比對料號、元件腳號及網路，再次匯出結果一致。已接腳位按 enet 的非空 pinInfoMap.net 統計。

| 原理圖 | 元件 | 網路 | 已接腳位 |
| --- | ---: | ---: | ---: |
| Power | 120 | 72 | 384 |
| Cam & Mos | 40 | 31 | 122 |

兩圖均無單腳網路，原生嚴格檢查 0 錯誤。各剩一組 ATTRMATCHCODE 警告，已對照修改前的料號，採購前仍須複核庫屬性和封裝。

- Power 的 R3、R26 分別為 C25132、C21190。
- Cam & Mos 的 Q1/Q3、R2/R5、R8/R10、J_ARM_M/B 依序為 C400894、C21190、C23138、C431092。

網表通過只代表圖面接線符合設計。未驗證 BMS 與中點相容性、USB 充電、實體安全接點、低電壓帶載或光耦時序。

## 舊版審查紀錄


- **審查對象**：[rocket_main_smd_Rev2.eprj2](../../PCB/rocket_main_smd_Rev2.eprj2)（**2026-12-30 已完成 P0 + P1 + 可落地 P2 原理圖修正與 DRC/網表/視覺驗證**；修改前備份位於 `PCB/rocket_main_smd_Rev2_backup_20261230.eprj2`（僅留本機），交接清單見 [REV2_HARDWARE_HANDOFF.md](REV2_HARDWARE_HANDOFF.md)）
  - `main_Rev2`（210 元件 / 139 網路，DRC: 0 error / 0 fatalError / 0 short）
  - `power_Rev2`（96 元件 / 77 網路，DRC: 0 error / 0 fatalError / 0 short）
  - `Cam&Mos_Rev2`（34 元件 / 24 網路，DRC: 0 error / 0 fatalError / 0 short）
  - `Ground_Terminal_Rev2`（10 元件 / 12 網路，DRC: 0 error / 0 fatalError / 0 short）
- **技術基準**：[IC_DESIGN_REFERENCE.md](IC_DESIGN_REFERENCE.md) 及 [PCB/datasheet/](../../PCB/datasheet/) 內 **33 份**本機官方原廠 PDF（含已歸檔之 `E22-900M22S.pdf` v1.3 及 6 份新導入元件 PDF）
- **韌體交叉基準**：`main_rev2_pins.h`、`backup_rev2_pins.h`、`ground_receiver_pins.h`、`camera_pins.h`
- **更新日期**：2026-12-30

---

## 1. 審查結論與放行判定（Gate Verdict）

> **判定結果：`SCHEMATIC_FIXED_PENDING_PCB_AND_BENCH`（原理圖已修正並通過 DRC/網表驗證；待更新 PCB 重新拉線與完成台架量測後解除飛行放行限制）**
>
> 四塊 Rev2 板的 **4 項 P0 必改缺陷及所有可落地 P1/P2 原理圖項目已於 2026-12-30 修正完成**（見 §6.2 狀態欄與 [REV2_HARDWARE_HANDOFF.md](REV2_HARDWARE_HANDOFF.md)）；最終匯出之 4 份 `.enet` 網表皆為 **0 error、0 fatalError、0 短路、0 單腳懸空命名網路**，且 `main_Rev2` 兩路 `SGM2212-3.3` 輸出電容已壓回規範內（`VCC_3V3 = 8.41 µF`、`VCC_3V3_B = 7.90 µF`）。韌體 `main_rev2_pins.h` 已對齊 `kBatteryDividerScale = 3.2667f`（含 `power:J_VBAT_SENSE` 串聯 `R26 = 1 kΩ`）並通過 3 環境編譯。**第二輪（2026-12-30，Category A 決議）另補 `Cam&Mos:J_ARM_M/B`、`main:R84`、`power:J_VBAT_SENSE/R26/R27/R28/TP_PG/TP_INT`，4 張圖 DRC 0 error / 0 fatalError。**

> **2026-12-31 PCB 進度**　Power 已完成網表同步，PCB DRC 仍有 64 筆間距錯誤、73 筆連接性錯誤。其餘三板仍須從原理圖更新 PCB。依[交接清單 §2](REV2_HARDWARE_HANDOFF.md)完成布局、重拉與 DRC 複核後，再進入 §5 上電量測。

> **2026-12-31 原理圖複核修正（第三輪）**　已同步 `main_Rev2`（215 件 / 145 網：`U2.9` 與 `C1–C4` 接回 `VCC_3V3`、`CARD1/2.1` DAT2 補 `R85/R86` 10 kΩ、SD 上拉 `R23/R32/R36/R51/R61/R62` 統一 10 kΩ、`L5.2` 後補 `C68` 1 µF、`PWM_B` 補 `R87` 100 kΩ、移除重複 `SEN_3V3` 標籤並補 4 則註記）與 `Cam&Mos_Rev2`（36 件 / 24 網零電氣差異，A4 擴 A2 消除 250 筆圖框警告並標註致動器供電限制）。**本輪未更新任何 PCB**，詳見[交接清單 §2.6](REV2_HARDWARE_HANDOFF.md#26-第三輪原理圖修正與同步--2026-12-31接手-codex-中斷任務未更新-pcb)。

### 1.1 四塊板發現項目嚴重度統計

| 板別 | `P0` 必改缺陷 | `P1` 重大風險 | `P2` 次要改進 | `P3` 資訊／待實測 | 單板狀態 |
|---|---:|---:|---:|---:|---|
| **`power_Rev2`** | **2** | **5** | **3** | **1** | `BLOCKED` |
| **`Cam&Mos_Rev2`** | **2** | **2** | **1** | **1** | `BLOCKED` |
| **`main_Rev2`** | **0** | **5** | **6** | **3** | `USER_REVIEW`（需修正/驗證） |
| **`Ground_Terminal_Rev2`** | **0** | **1** | **1** | **1** | `USER_REVIEW` |
| **跨板與文件一致性** | **0** | **2** | **1** | **1** | `USER_REVIEW`（`E22 v1.3` 已核對） |
| **合計** | **4** | **15** | **12** | **7** | **`BLOCKED`** |

---

## 2. 全系統架構核對表

### 2.1 Power Tree（電源樹與標稱去耦電容）

| 電源軌 | 所在板 | 來源／穩壓器 | 額定輸出 | 標稱總電容（對 GND） | 關鍵核對結果 |
|---|---|---|---:|---:|---|
| `USB_5V` | `power` | `USB1` → `F1 (1812L260/16MR)` ＋ `U2 (SMBJ5.0A)` | 5.0 V | 54.50 µF | ✅ `C1/C2` 已換 `0805 25 V`；`F1` 已升 `16 V / 2.6 A` |
| `BAT_2S+` | `power` | `CN1` (2S Li-ion) ↔ `U5 (BQ25887)` | 6.0–8.4 V | 10.20 µF | ✅ `R7=33 Ω 1 W`、`TS→BQ_REGN`、`PSEL→GND`、`R3=750 Ω` |
| `5V_MAIN` | `power` | `U3 (TPS62133RGTR)` Fixed 5 V | 5.0 V / 3 A | 32.10 µF | ✅ 符合 Fig. 9-43；接 `U6` → `main:M_PWR1` |
| `3V3` | `power` | `U8 (SGM2212-3.3)` ← `5V_MAIN` | 3.3 V / 0.8 A | 10.10 µF | 壓線在 `SGM2212` `COUT ≤ 10 µF` 上限（**勿再加大**） |
| `BAT_1S+` | `power` | `U10` ↔ `U13 (BQ29700)` + `U9 (MCP73831)` | 2.8–4.2 V | 24.70 µF | ✅ `R10=4.7 kΩ` 降溫；Load-Sharing 仍建議離線充 |
| `5V_BACKUP` | `power` | `U11 (TPS63020DSJR)` ← `BAT_1S+` | 5.045 V | 88.00 µF | ✅ `0805 25 V`、`VINA` 獨立 `C42=100 nF`、`L1=1.5 µH` |
| `BAT_1S+_CAM` | `power` | `U1` ↔ `U16 (BQ29700)` + `U17 (MCP73831)` | 2.8–4.2 V | 24.70 µF | 同 `BAT_1S+`（`R24=4.7 kΩ`） |
| `5V_CAM` | `power`+`Cam_Mos` | `U14 (TPS63020DSJR)` ← `BAT_1S+_CAM` | 5.045 V | 88 µF + 100.1 µF | ✅ `0805 25 V`、`C43=100 nF`、`L2=1.5 µH`、`D3=SMBJ5.0A` |
| `VCC_5V` | `main` | `D8 (M_PWR1)` OR `D2 (VBUS)` | ~4.5–4.7 V | **130.10 µF** | ✅ `C5 (100 µF)` 已移至此軌；`D2/D8` 溫升待實測 |
| `VCC_3V3` | `main` | `U3 (SGM2212-3.3)` ← `VCC_5V` | 3.3 V / 0.8 A | **8.41 µF** | ✅ 已修正符合 `SGM2212` `1–10 µF` 規範 |
| `SEN_3V3` | `main` | `VCC_3V3` → `L3` 磁珠 | 3.3 V | 3.61 µF | 供 `U5`, `U7`, `U9`, `mag_sen` |
| `GPS_VCC` / `GPS_VDD_FILT` | `main` | `VCC_5V` → `L5` → `U24 (TPS7A2033)` → `L6` → `L2` | 3.3 V / 0.3 A | **1.10 µF** + **1.10 µF** | ✅ `L2` 後已補 `C63 (1 µF) + C64 (100 nF)` |
| `VCC_5V_B` | `main` | `D7 (B_PWR1)` OR `D6 (VBUS_B)` | ~4.5–4.7 V | 20.10 µF | 與 `VCC_5V` 實體隔離 |
| `VCC_3V3_B` | `main` | `U16 (SGM2212-3.3)` ← `VCC_5V_B` | 3.3 V / 0.8 A | **7.90 µF** | ✅ 已修正符合 `SGM2212` `1–10 µF` 規範 |
| `SEN_3V3_B` | `main` | `VCC_3V3_B` → `L4` 磁珠 | 3.3 V | 2.51 µF | 供 `U18`, `U22` |
| `VCC_3V3` | `Ground_Terminal` | `U1 (SuperMini)` 板載 LDO | 3.3 V | 111.11 µF | 須實板確認板載 LDO 額定電流與熱表現 |

### 2.2 全系統 I²C 匯流排與 7-bit 位址映射表

| 匯流排（MCU 腳位） | 電源域 / Pull-up | 掛載裝置與硬體腳位 | 7-bit 位址 | 韌體常數 | 核對 |
|---|---|---|---:|---:|---|
| `I2C_A` (`U1` IO11/IO12) | `VCC_3V3` / `R67,R68=4.7 kΩ` | `U5` (`ICM-42688-P`, `AD0=SEN_3V3`) | **`0x69`** | `0x69` | ✅ 避開 `U8` |
| `I2C_A` | 同上 | `U7` (`BMP580`, `SDO=GND`) | **`0x46`** | `0x46` | ✅ |
| `I2C_A` | 同上 | `U8` (`DS3231MZ`, 固定) | **`0x68`** | `0x68` | ✅ |
| `I2C_A` | 同上 | `U9` (`LIS3MDLTR`, `SA1=GND`) | **`0x1C`** | `0x1C` | ✅ |
| `I2C_EXT` (`U1` IO14/IO13) | `VCC_3V3` / `R69,R70=4.7 kΩ` | `U23` (`MCP23017`, `A0-A2=GND`) | **`0x20`** | `0x20` | ✅ |
| `I2C_B` (`U15` IO11/IO12) | `VCC_3V3_B` / `R71,R72=4.7 kΩ` | `U18` (`ICM-42688-P`, `AD0=GND`) | **`0x68`** | `0x68` | ✅ 無 `U8` |
| `I2C_B` | 同上 | `U22` (`BMP580`, `SDO=GND`) | **`0x46`** | `0x46` | ✅ |
| `BQ_I2C` (`power:J_BQI2C`) | `3V3` / `R17,R18=10 kΩ` | `U5` (`BQ25887RGER`) | **`0x6B`** (PDF p.29/31) | `0x6A` (衝突!) | **⚠ 衝突（僅台架除錯，Rev2 不跨板）** |

### 2.3 跨板連接器對照表

| 路徑 | 來源板／座 | 目的板／座 | 腳位定義 | 狀態 |
|---|---|---|---|---|
| 主飛控 5 V | `power:U6` | `main:M_PWR1` | `1:GND, 2:5V_MAIN` | ✅ |
| 備援 5 V | `power:U12` | `main:B_PWR1` | `1:GND, 2:5V_BACKUP` | ✅ |
| 相機 5 V | `power:U15` | `Cam_Mos:U15` | `1:GND, 2:5V_CAM` | ✅ |
| 主回收驅動 | `main:CN2` | `Cam_Mos:CN2` | `1:GND, 2:Release_main/TRIG_M, 3:PWM_M` | ✅（但後級 Low-Side 有 P0） |
| 備援回收驅動 | `main:CN1` | `Cam_Mos:CN4` | `1:GND, 2:Release_backup/TRIG_B, 3:PWM_B` | ✅（同上） |
| 主相機同步 | `main:CAM_1` | `Cam_Mos:CAM_1` | `1:GND, 2:CAM_1` | ✅ |
| 備援相機同步 | `main:CAM_2` | `Cam_Mos:CAM_2` | `1:GND, 2:CAM_2` | ✅ |
| 電池監控 I²C | `power:J_BQI2C` | **（刻意不接）** | `1:BQ_SDA, 2:BQ_SCL, 3:GND` | ✅ 決議：僅台架除錯座 |
| 電池電壓 | `power:J_VBAT_SENSE`（新） | `main:CN4` | `1:GND, 2:VBAT_SENSE(經 R26 1 kΩ)` | ✅ 新增 |

### 2.4 韌體腳位交叉比對摘要

- **`main_Rev2` (`U1`)**：全部 **36 組**腳位（`I2C_A`, `I2C_EXT`, `LoRa SPI`, `SD SPI`, `GNSS UART1`, `Peer UART2`, `MAIN_SAFE`, `Release_main`, `PWM_M`, `ADC_IN`, `BUZZER`, `Water_*`, `mag_sen`, `DS3231_*`, `UART0`, `GPIO0`, `IO46=NC`）**逐腳 100% 吻合 `main_rev2_pins.h`**。
  - **例外**：`ADC_IN` 實際分壓比為 **`3.20×`**（`R13=33 kΩ, R18=15 kΩ`；加 `power:R26=1 kΩ` 後為 **`3.2667×`**），原韌體 `3.0f` 誤差 **6.67%**（見 `M-P1-04`，現已對齊 `3.2667f`）。
- **`main_Rev2` (`U15`)**：全部 **17 組**腳位（含關鍵交叉 `Peer RX=IO13 ← TX`、`Peer TX=IO14 → RX` 與唯讀 `GNSS RX=IO48 ← GPS_TX_B`）**逐腳 100% 吻合 `backup_rev2_pins.h`**。
- **`Ground_Terminal_Rev2` (`U1`)**：腳位 `1..9` 對應 `DIO1, BUSY, NRST, MISO, MOSI, SCK, NSS, TXEN, RXEN` **100% 吻合 `ground_receiver_pins.h`**（`GROUND_TERMINAL_REV2`）。

---

## 3. 分板詳細審查結果（P0–P3）

### 3.1 `power_Rev2`

| ID | 嚴重度 | 分類 | 受影響元件／網路 | 問題描述與 Datasheet 量化依據 | 建議修正方案 |
|---|---|---|---|---|---|
| **P-P0-01** | **P0** | Proven Defect | `U5` (`BQ25887`), `R7` (`10 Ω`, `RC0603FR-0710RL`) | **`CBSET` 平衡電阻額定功率不足 14.6 倍（燒毀風險）**。依 [BQ25887RGER.pdf](../../PCB/datasheet/BQ25887RGER.pdf) p.20，預設 `CB_AUTO_EN=1`、`CB_ACTIVE=2 min`，平衡電流 $I_{CB} = 4.2 / (10 + 1) = 381.8\text{ mA}$ ⇒ **$P_{R7} = 0.382^2 \times 10 = \mathbf{1.458\text{ W}}$**；現行 `0603` 封裝額定僅 `0.1 W`。 | 更換 `R7` 為 **`≥2 W`（例如 2512）** 電阻，或提高阻值（例 `33 Ω / 1 W` 將 $I_{CB}$ 限於 ~`123 mA`, `0.50 W`；或 `47 Ω / 0.5 W` 限於 ~`87 mA`, `0.36 W`）。 |
| **P-P0-02** | **P0** | Proven Defect | `U5` (`BQ25887`), `R8`/`R9` (`10 kΩ`), Pin 7 `TS` | **`TS` 分壓誤上拉至 `3V3` 而非 `REGN`（常溫直接踩在停充門檻！）**。`BQ25887` 依 `% of V_REGN`（4.7–5.15 V，typ `4.8 V`）判斷 JEITA（p.23）。現行 `R8=R9=10 kΩ` 接 `3V3` 得 `V_TS = 1.650 V`：對 `4.8 V` 為 **`34.375%`**（**恰好踩在 `VT5 = 34.375%` 60 °C 停充線上**）；對 `5.15 V` max 為 **`32.04%`**（直接判 Hot Fault 停充！）。更糟的是，`3V3` 源自 2S 電池→`U3`→`U8`，無電池或過放切斷時 `TS = 0 V` 永遠無法充電！ | 改為自 `U5.11 (REGN)` 供電：接 NTC 依公式 `5.23 kΩ` / `30.1 kΩ` ∥ `10 kΩ NTC`（Fig. 69 p.69）；若暫不用 NTC，**改接 `REGN → 10 kΩ → TS → 10 kΩ → GND`**（固定 `50%` 位於常溫區）。 |
| **P-P1-01** | **P1** | Proven Defect | `U5.24` (`PSEL`), `R3` (`1.3 kΩ`) | **`PSEL` 直連 `USB_5V` (HIGH) 強制鎖死 `IINDPM = 500 mA`**（p.18），停用自動 ICO 且與 `R3 = 1.3 kΩ`（`ILIM = 1110/1300 = 0.854 A` typ）設定矛盾，2S 電池充電將極慢。 | 確認是否改將 `PSEL` 接 **`GND`（Adapter 模式, 3.0 A / ICO）**並配合 `R3` 限制實際輸入上限（例如 `560 Ω` ≈ `2.0 A`）。 |
| **P-P1-02** | **P1** | Proven Defect | `U11`, `U14` (`TPS63020DSJR`), Pin 1 `VINA` | **`VINA` 直連 `BAT_1S+`（掛載 `24.7 µF`）違反 Rev G–I 規定**。`SLVS916I` p.15 §8.2.2.5 明載 Rev G 已移除外部 `VINA–VIN` 直連，且 `VINA–GND` 電容**應為 `0.1 µF`、嚴禁 `> 0.22 µF`**。 | 斷開 `U11.1`/`U14.1` 與 `BAT_1S+` 銅箔（`EN`/`PS/SYNC` 保留接 `BAT_1S+` 或 `VINA`），各補一顆 **`100 nF` (0402/0603)** 至 `GND`。 |
| **P-P1-03** | **P1** | Design Risk | `C1,C2,C27–C30,C36–C39` (`GRM188B30J226MEA0D`) | **`5 V` 電源軌大量使用 `0603 6.3 V 22 µF` MLCC**。額定 `6.3 V` 對 `5.0 V` 僅剩 1.3 V 裕度（`USB_5V` 突波或過沖風險），且 `0603 22 µF` 在 5 V DC Bias 下有效容值通常大幅衰減，可能導致 `TPS63020` 漣波上升或環路不穩。 | 改為 **`0805` 或 `1206`、耐壓 `≥10 V`（建議 `16 V` / `25 V`）X5R/X7R**，如 `CL21A226MAYNNNE`（本板已用）。 |
| **P-P1-04** | **P1** | Design Risk | `U9`, `U17` (`MCP73831T-2ACI/OT`), `R10,R24` (`2 kΩ`) | **(a) 熱過載**：`2 kΩ` 設定 `500 mA`，在 SOT-23-5 (`θJA = 230 °C/W`) 最差功耗 $P_D = (5.25 - 2.7) \times 0.55 = \mathbf{1.40\text{ W}}$（典型 3.7 V 時 `0.65 W`, `+149 °C`），必觸發熱限流。<br>**(b) 無 Load-Sharing 無法截止**：`U11`/`U14` 的 `EN` 永久接 `BAT_1S+`，充電中系統若抽電 `> 37.5 mA` (`ITERM = 7.5%`) 將永不判斷充飽（持續浮充傷電池）。 | 若需 USB 邊充邊供電，建議改用含 Power-Path 之充電器或加 P-MOSFET 負載切換；並將充電電流下修（例 `R_PROG = 4.7 kΩ` → ~`213 mA`）或加大銅箔。 |
| **P-P1-05** | **P1** | Design Risk | `F1` (`1206L200PR`), `U2` (`SMBJ5.0A`) | **(a) 電壓間隙**：`1206L200PR` `Vmax = 6 Vdc`，但 `SMBJ5.0A` 突波箝位 `Vc = 9.2 V`（6–9.2 V 突波區間超過 PPTC 額定）。<br>**(b) 高溫降額**：60 °C 下 `I_hold` 降至 **`1.50 A`**，若三路充電器（`BQ25887` + 2×`MCP73831`）同時運作，總電流易超過 `1.5 A` 跳脫。 | 評估改用更高 `Vmax` PPTC 或限制 3 路同時總充電電流；確認 `SMBJ5.0A` 漏電（`≤800 µA`）僅在 `USB_5V` 可接受。 |
| **P-P2-01** | **P2** | Design Risk | `U11` / `U14` (`TPS63020`), `L1`/`L2` (`1 µH`) | **低壓滿載 $I_{SAT}$ 裕度緊繃**：`BAT_1S+` `3.0 V → 5.045 V` @ `2 A`、`η=0.90` 時，$I_{PEAK} = 3.98\text{ A}$，加 20% 裕度需 `4.78 A`；現行 `DFE252012F-1R0M=P2` 標稱 `4.7 A`。另 `5V_CAM` 併接 `Cam_Mos:C1 (100 µF)` 後總容值超過 `1 µH` 推薦表。 | 改用 TI 推薦 **`1.5 µH`**（`XFL4020-152ME`, `5.1 A`），同時解決 `I_SAT` 裕度與 `≥100 µF` 穩定性。 |
| **P-P2-02** | **P2** | Design Risk | `U13`/`U16` (`BQ29700`), `Q1–Q4` (`CSD16406Q3`) | 低溫或電池接近 UVP（`2.8–3.3 V`）時，`CSD16406Q3` $R_{DS(on)}$ 上升（3.3 V 約 `8–9 mΩ`/顆 ×2 = `17 mΩ`，OCD 降至 ~`5.9 A`、4.5 V 時約 `8.5 A`）。須確認不會誤跳脫。 | 實測 `BAT_1S+` `3.0 V` 下最大脈衝負載電流，確認小於 `OCD` 門檻並保留裕度。 |
| **P-P2-03** | **P2** | Design Risk | `U5.1` (`PG#`), `U5.6` (`INT#`) | 皆為 Open-Drain 未用腳；留空不致損壞，但建議預留測試點／`10 kΩ` 上拉以便除錯。 | 下版增加 TP 測試點。 |
| **P-P3-01** | **P3** | Info | `U5` (`BQ25887`), `J_BQI2C` | TI Datasheet 內部 `I2C` 位址衝突（p.27 `0x6A` vs p.29/31 **`0x6B`**）；且 `main_Rev2` 無對應插槽，韌體目前探測 `0x6A`。 | 實板 I²C Scan 確認實際位址並同步更新 `main_rev2_pins.h` 註解與常數。 |

- **已核對通過（`power_Rev2`）**：
  - `U3 (TPS62133RGTR)`：完全符合 Fig. 9-43（`FB`/`DEF`/`FSW` 接 `GND` 固定 5 V / 2.5 MHz、`SS=3.3 nF`、`U4=2.2 µH XFL4020-222MEC`、`VOS` 接 `5V_MAIN`、`PG` `100 kΩ` 上拉）。
  - `U13/U16 (BQ29700DSER)` ＋ `Q1–Q4 (CSD16406Q3)`：背對背 **Common-Drain** 方向與 Fig. 9-1 完全一致（`Q1/Q3` `S=BAT_GND`、`D=中點`、`G=DOUT`；`Q2/Q4` `S=GND`、`D=中點`、`G=COUT`）；`R_BAT=330 Ω`、`C_BAT=100 nF`、`R_V-=2.2 kΩ` 正確。
  - `U11/U14 (TPS63020DSJR)`：`R13/R20=1 MΩ`、`R12/R19=110 kΩ` 得 `5.045 V`；`R14/R21=68 kΩ + C23/C32=4.7 pF` 符合官方 Fig. 28 2 A 瞬態改善網路。
  - `USB1`：`CC1 (A5)` / `CC2 (B5)` 各自獨立 `5.1 kΩ` 下拉（`R4`, `R5`）。
  - `U8 (SGM2212-3.3)`：`COUT = 10 µF + 100 nF`（貼近 `10 µF` 上限，符合規範；切勿再併加大電容）。

---

### 3.2 `Cam&Mos_Rev2`

| ID | 嚴重度 | 分類 | 受影響元件／網路 | 問題描述與 Datasheet 量化依據 | 建議修正方案 |
|---|---|---|---|---|---|
| **C-P0-01** | **P0** | Proven Defect | `Q1–Q4`, `J1`, `J3`, `CN2`, `CN4` (`Vout-_M`/`Vout-_B`) | **Low-Side 切斷伺服地線造成倒灌風險（可能燒毀 ESP32-S3 GPIO！）**。`Q1/Q2` 切換 `J3.2 (Vout-_M)` 地線，但 `J3.3 (PWM_M)` 直連 `main:U1.15 (IO3)`（`J1.3` 連 `U15.35 IO42`）。當 MOSFET **關閉**時，伺服馬達內部電路將把 `Vout-` 拉高至 **`Vin+`（5 V ~ 8.4 V）**，電流會經伺服 PWM 輸入端倒灌回 ESP32-S3（Abs Max **`3.6 V`**），可能損壞 MCU 或導致伺服微動作！ | **改為 High-Side Load Switch（P-MOSFET＋NPN 前級驅動）**，保持伺服 `GND` 永久直連系統 `GND`；並在 `PWM_M`/`PWM_B` 加 `330 Ω–1 kΩ` 串阻與隔離。 |
| **C-P0-02** | **P0** | Proven Defect | `Q1–Q4` (`AOD4184A`), `R1/R4` (`1.8 kΩ`), `LED1/LED2` | **`AOD4184A`（TECH PUBLIC 版）在 3.3 V 下未保證完全導通！**依 [AOD4184A.pdf](../../PCB/datasheet/AOD4184A.pdf) p.2，**$V_{GS(th)}$ max 高達 `3.0 V`**（`-50 °C` 時再升 `+0.25 V`），且 `R_DS(on)` 曲線於 `3.3 V` 陡升超過 `30 mΩ`。加上 `R2=100 Ω` 與 `R1=1.8 kΩ + LED1` 並聯對地分壓，實算 `V_Gate ≈ 3.22–3.23 V`（overdrive 僅 `≤ 0.23 V`），大電流伺服啟動時易處於線性區發熱壓降甚至無法驅動！ | 更換為 **真 2.5 V / 3.3 V Logic-Level MOSFET**（$V_{GS(th)}$ max `≤ 1.5 V`、有保證 `R_DS(on)` @ `V_GS = 2.5 V` 或 `3.3 V`），或改用 Gate Driver（≥`5 V` 驅動）；並將指示 LED 移至驅動端前級以免拉低 `V_GS`。 |
| **C-P1-01** | **P1** | Design Risk | `J1`, `J3` (`MR30PW`) | 缺反向續流二極體（Flyback Diode）跨接於電感性負載兩端（`Vin+`–`Vout-`）；關斷瞬間感應電壓尖峰可能衝擊 MOSFET。 | 若驅動純馬達/線圈或長線伺服，並聯適當額定 Schottky（如 `SS34`）與 TVS 吸收尖峰。 |
| **C-P1-02** | **P1** | Design Risk | `U1`, `U2` (`ESP32-CAM`), `CAM_1`/`CAM_2` | 兩塊 `ESP32-CAM` 共用 `5V_CAM`（由 `power:U14 TPS63020` 供給）。雙機同時開機/錄影/Wi-Fi 初始化峰值可能接近 `TPS63020` 2 A 限流；且 `main:U23 (GPA1/GPA0)` 與 `ESP32-CAM GPIO13` 間無串聯限流電阻（單邊斷電易倒灌）。 | 建議 `CAM_1`/`CAM_2` 各串 `1 kΩ` 限流電阻並確認 `5V_CAM` 瞬態壓降；**`U1/U2` 實際板載 `GPIO13` 配線與 SD 卡衝突需實物複驗**。 |
| **C-P2-01** | **P2** | Design Risk | `U15` (`ZX-VH3.96-2PLT`) | `5V_CAM` 輸入有 `C1 = 100 µF`（`EEHZA1V101P`）很好，但熱插拔或接長線時無 TVS 保護。 | 可選配 `SMBJ5.0A` 或 TVS。 |
| **C-P3-01** | **P3** | Info | `U1, U2` Pin `P$8 (3V3)` | EasyEDA lint R006 誤報為 P0；實務上 `ESP32-CAM` 由 `5V` 經板載 `AMS1117-3.3` 供電，`3V3` 輸出腳留空屬於正常用法。 | 於原理圖加註 `DNP / Output only` 註記。 |

- **已核對通過（`Cam&Mos_Rev2`）**：`R3/R6 = 100 kΩ` Gate 下拉電阻配置正確（確保開機預設 OFF）；`C1 (100 µF) + C2 (100 nF)` 去耦齊全。

---

### 3.3 `main_Rev2`

| ID | 嚴重度 | 分類 | 受影響元件／網路 | 問題描述與 Datasheet 量化依據 | 建議修正方案 |
|---|---|---|---|---|---|
| **M-P1-01** | **P1** | Proven Defect | `U3`, `U16` (`SGM2212-3.3XKC3G`), `VCC_3V3`, `VCC_3V3_B` | **輸出電容大幅超出 `SGM2212-3.3` 穩定性上限！**依 [SGM2212-3.3XKC3G.pdf](../../PCB/datasheet/SGM2212-3.3XKC3G.pdf) p.3–4，**`COUT` 有效容值必須介於 `1 µF ~ 10 µF`**。現行 `VCC_3V3` 掛載標稱 **`162.61 µF`**（超限 16 倍），`VCC_3V3_B` 掛載 **`41.30 µF`**（超限 4 倍），雖含 MLCC DC-Bias 折減，但 `C5 = 100 µF`（鋁固態電容）無 DC-Bias 衰減，恐影響相位裕度與負載瞬態。 | 改用允許大容值輸出之高電流 LDO/Buck（如 `TPS7A20`/1A 級或降壓晶片），或嚴格確認實板開關瞬態波形與振盪風險；同時提醒 `5 V → 3.3 V @ 800 mA` 在 `SOT-223` 溫升達 **`+159 °C`**。 |
| **M-P1-02** | **P1** | Design Risk | `U1` (`VCC_3V3`) ↔ `U15` (`VCC_3V3_B`), `TX`, `RX`, `GPS_TX`/`GPS_TX_B` | **跨電源域倒灌（Back-Powering）風險**：(a) Peer UART **`TX`/`RX` 為零串聯電阻直連**（`U1.5↔U15.21`, `U1.6↔U15.22`）；(b) `GPS_TX` 經 `R75=1 kΩ` 接 `U15.25`（單邊斷電時 `3.3 V` Idle High 仍可經 `1 kΩ` 灌入 `U15` ESD 二極體）。 | 若雙飛控電源隔離驗證要求零倒灌，於 `TX`, `RX`, `GPS_TX_B` 加入具 **`Ioff`（Partial Power-Down）** 之緩衝器（例 `SN74LVC1G125` / `TXU0202`）；最低限度於 Peer `TX`/`RX` 補串 `1 kΩ`。 |
| **M-P1-03** | **P1** | Design Risk | `U4` (`MAX-M10S-00B`), `R8` (`10 Ω`, 0402), `L2` | **(a) `R8` 額定功率不足**：u-blox IM p.98 規定主動天線 Bias-T 限流電阻為 **`10 Ω, 0.25 W`**；本板使用 **`RC0402FR-0710RL`（`0.0625 W`）**，若同軸天線短路（`VCC_RF = 3.2 V`），瞬間耗散約 **`1.0 W`** 會立即燒毀。<br>**(b) `U4.7/U4.8` 後端缺就近去耦電容**：`L2` 磁珠後直接進 `U4` 未置 `1 µF/100 nF`。<br>**(c) 缺外部 SAW filter**：IM §4.3.2 提醒與 sub-GHz LoRa 共存建議加裝。 | 將 `R8` 升為 **`0805` / `1206`（`≥0.25 W`）**；於 `U4.7/U4.8` 靠近處補 `1 µF + 100 nF`；確認 921.5 MHz LoRa 發射時 GNSS `C/N0` 實測退化量。 |
| **M-P1-04** | **P1** | Proven Defect | `U1.39` (`ADC_IN`), `R13` (`33 kΩ`), `R18` (`15 kΩ`), `CN4` | **硬體分壓比與韌體常數不一致（誤差 6.67%）！**實際分壓比 `(33+15)/15 =` **`3.20×`**（8.4 V 讀得 `2.625 V`），但 `main_rev2_pins.h` 寫死 `kBatteryDividerScale = 3.0f`（8.4 V 會誤報 `7.875 V`，導致低電量誤判！）。另 `CN4` 為外接感測輸入，無 TVS/鉗位保護。 | 將 `kBatteryDividerScale` 更正為 **`3.2f`**（第二輪於 `power:J_VBAT_SENSE` 串 `R26=1 kΩ` 後改為 **`3.2667f`**，並以萬用表實測校正）；確認 `CN4` 最大輸入電壓 `< 10 V`。 |
| **M-P1-05** | **P1** | Design Risk | `U4.4` (`TIMEPULSE`), `R9` (`1.5 kΩ`), `LED2` | **`TIMEPULSE` 啟動 Safeboot 邊界風險**：u-blox IM p.28–29 警告 `TIMEPULSE` 內部經 `1 kΩ` 連至 `SAFEBOOT_N`；上電瞬間若被拉低將進入 Safeboot。現行接 `R9=1.5 kΩ` + `LED2 (KPT-1608EC)` 到 `GND`，需仰賴 LED $V_F \approx 2.0\text{ V}$ 高於門檻，若低溫/漏電或換裝低 $V_F$ 燈珠恐誤觸。 | 建議以 **MOSFET 緩衝驅動 `LED2`**（或移除 `LED2` 改由 `U1` 轉點亮），確保 `TIMEPULSE` 上電無任何對地負載。 |
| **M-P2-01** | **P2** | Design Risk | `U14`/`U25` (`CP2102N`), `C32/C53`, `USB1/USB2` | **(a) 缺少 `4.7 µF` 就近電容**：停用內部 LDO 時 Fig. 2.3 要求 `VREGIN/VDD` 緊靠 **`4.7 µF + 0.1 µF`**（本板共掛於大 `VCC_3V3` 電源軌，但應確認個別緊靠 `Pin 6/7` 放置 `100 nF`+`4.7 µF`）。<br>**(b) `C32/C53 = 1 µF`**：與 `22.1k/47.5k` 形成 `τ = 15.1 ms`（5τ = `75 ms`），拔插偵測略慢，實務一般用 `0.1 µF`。<br>**(c) 12-pin USB-C (`MC-403L68-Z20`)**：僅接 `A6/A7`（無 `B6/B7`），**線材反插時可能無 USB 資料連線**（視連接器內部是否已並聯，須實測正反插！）。 | 實測 USB-C 正反插通訊穩定度；下版可改用 16-pin USB-C 並將 `C32/C53` 調為 `100 nF`。 |
| **M-P2-02** | **P2** | Design Risk | `U11–U13`, `U26–U28` (`LESD5D5.0CT1G`) | USB `D+/D-` 上之 `LESD5D5.0CT1G` 保證 **`C_J max = 20 pF`**（typ `~4.6 pF` @3.3 V），對 USB FS 12 Mbps 勉強可用但 worst-case 偏高；且 `VBUS` 上 `V_RWM = 5.0 V` 在 USB 5.25 V 上限幾乎無餘裕。 | 下版改用 `<1–3 pF` 專用 USB ESD 陣列（如 `USBLC6-2SC6` / `SP0503BAHTG`）。 |
| **M-P2-03** | **P2** | Design Risk | `U8` (`DS3231MZ`) Pin 3 `INT#/SQW` | `INT#/SQW` 為 **Open-Drain** 輸出（直連 `U1.17 IO9`），未設外部上拉電阻；依官方建議須外接 `1 kΩ–10 MΩ`（雖可暫用 ESP32-S3 內部 ~45 kΩ 上拉，但抗雜訊較弱）。 | 補一顆 `10 kΩ` 外部上拉至 `VCC_3V3`。 |
| **M-P2-04** | **P2** | Design Risk | `WAT_SEN` (`U1.9 IO16`) | `Water_power` 自 `U1.9 (IO16)` 直連外部插座，**無串聯限流電阻**；若外部線路意外短路到 `GND` 或鹽水低阻，可能超過 ESP32-S3 單腳驅動額定電流（`40 mA` typ）。 | 串接 `330 Ω–1 kΩ` 保護電阻（限制短路電流 `≤ 10 mA`）。 |
| **M-P2-05** | **P2** | Design Risk | `U5`/`U18` Pin 9 (`INT2/FSYNC`) | `ICM-42688-P` Table 9 規定若不使用 `FSYNC`，`Pin 9` 建議接 `GND`（現行留空）。 | 若韌體不使用 `INT2`，下版接 `GND`；若保留作 `INT2` 中斷輸出，須確保關閉 `FSYNC`。 |
| **M-P2-06** | **P2** | Design Risk | `U1.15 (IO3 = PWM_M)`, `CN5` (`MAIN_SAFE`/`BACKUP_SAFE`) | (a) `IO3` 為 strapping 腳（無內部上下拉），外接長線須確認 `EFUSE_STRAP_JTAG_SEL=0` 且不被拉出異常電平；<br>(b) `CN5` 為單一 XT30 Shorting Key 經 `D3/D4 (SS14)` 同時控制 Main/Backup Safe（電氣上 `SS14` `V_F ≈ 0.2 V < V_IL 0.825 V` 合格，但屬單一機械共模元件，需對照 TASA §4.6 獨立保險要求確認）。 | 文件化 `CN5` 設計依據與 TASA 審查佐證。 |
| **M-P3-01** | **P3** | Info | `U2` (`E22-900M22S`), `RF2` | **`E22-900M22S v1.3` 22 支腳位已確認 100% 正確**（Abs Max `3.7 V`、TX `119 mA` 加 30% 裕度 `≥155 mA`）。尚待歸檔 PDF 至 `PCB/datasheet/`，並於 PCB 端確認：模組正下方無高速/電源線、僅使用郵票孔 `Pin 21` 至 `RF2`（禁止與 IPEX 雙接）。 | 歸檔 `E22-900M22S.pdf`（**勿混入 20-pin `E22-900MM22S`**）並做 PCB 佈線複核。 |
| **M-P3-02** | **P3** | Info | `D2`, `D8` (`1N5819HW-7-F`) | `SOD-123` `R_θJA = 225 °C/W`，連續 1 A 溫升達 `~101 °C` 且高溫逆向漏電 `1–3 mA`；建議實測滿載壓降與溫度。 | 若溫度偏高改換 `SS14`/`SS24` (`SMA` `75 °C/W`)。 |
| **M-P3-03** | **P3** | Info | `U10` (`BS-0601-SK-4W`) | `DS3231MZ` 每 10 s 有 `575–650 µA (10 ms)` 溫度轉換脈衝，須確認所選鈕扣電池（如 `CR1220`/`CR2032`）內阻可承擔。 | 確認電池規格書與實裝型號一致。 |

- **已核對通過（`main_Rev2`）**：
  - `U1`/`U15` `EN` RC（`10 kΩ + 1.1 µF = 11 ms`）、`Q1/Q2/Q4/Q5 (L8050)` 自動下載電路與 UART0 交叉、USB-C `CC1/CC2` 獨立 `5.1 kΩ` 下拉皆正確。
  - `U25`/`U14 (CP2102N)`：`VBUS` 分壓 **`22.1 kΩ / 47.5 kΩ`**（3.41 V）完全符合 Rev 1.5、`RSTb` `1 kΩ` 上拉、`SUSPENDb` `10 kΩ` 下拉（防 reset 浮高）、`Pin 10 NC` 留空、`EP` 接地、免外串 `D+/D-` 電阻。
  - `U4 (MAX-M10S)`：`VIO_SEL` / `V_BCKP` 依 3.3 V 不備援規範留空、`RESET_N` 未接對地電容、`D1 (PESD0402-140)` `0.25 pF` 極適合 GPS `RF_IN`、`L1 = 27 nH` 與 `C13 = 10 nF` 正確。
  - `U5`/`U18 (ICM-42688-P)`：`RESV` 腳位接地、`AP_CS` 接 `SEN_3V3`、`U5=0x69` 避開 `DS3231 0x68`、`2.2 µF + 100 nF + 10 nF` 去耦齊全。
  - `U7`/`U22 (BMP580)`：`SDO=GND` (`0x46`)、`CSB=SEN_3V3`、`VDD` 經 `10 Ω + 100 nF` 防快速上電、`INT` 經 `100 kΩ` 下拉。
  - `U8 (DS3231MZ)`：`RST#` 正確無外部上拉（符合禁外接上拉規定）。
  - `U9 (LIS3MDLTR)`：`Res (2,12)=GND`、`C1 (4)=100 nF`、`SA1 (9)=GND` (`0x1C`)、`CS (10)=SEN_3V3`、`1 µF + 100 nF` 去耦齊全。
  - `U23 (MCP23017)`：`A0–A2=GND` (`0x20`)、`RESET#` `10 kΩ` 上拉、`GPA7` 未作輸入使用。
  - `U24 (TPS7A2033PDBVR)`：`EN=IN`、`OUT` 接 `1 µF + 100 nF`（符合 `0.47–200 µF`）、`NC (4)` 允許接 `GND`。
  - `U2 (E22-900M22S)`：22 支腳位完全吻合 `v1.3` 規範（`1–5,10–12,20,22=GND`、`6=RXEN`、`7=TXEN`、`8=DIO2 NC`、`9=VCC`、`13–19=控制/SPI`、`21=ANT→RF2.5`），`VCC_3V3` 低於 `3.7 V` 上限。
  - `CARD1/CARD2`：SPI 上拉與 `22 Ω` 串聯阻尼配置合理。
  - `BUZZER1 + Q3 (AO3400A) + D9 (1N5819HW)`：續流二極體與 `100 kΩ` Gate 下拉齊全。

---

### 3.4 `Ground_Terminal_Rev2`

| ID | 嚴重度 | 分類 | 受影響元件／網路 | 問題描述與 Datasheet 量化依據 | 建議修正方案 |
|---|---|---|---|---|---|
| **G-P1-01** | **P1** | Unknown Evidence | `U1` (`rocket_ESP32_S3_Mini`), `U2` (`E22-900M22S`), `VCC_3V3` | **載板 LDO 電流與熱裕度未證實**：依 `E22-900M22S v1.3` p.4/p.7，`U2` TX 需 `119 mA`（加 **≥30% 裕度 ≈ `155 mA`**）。第三方 `ESP32-S3 SuperMini` 常見板載 SOT-23-5 `ME6211`（max `500 mA`），若同時供給 ESP32-S3（~`100–355 mA`）與 `U2`，壓差 `5 → 3.3 V` 時溫升偏高且可能觸發過熱保護；**另須實板核對 SuperMini 腳位 1..9 silkscreen**。 | 實測 22 dBm 連續發射時 `3V3` 壓降與 LDO 表面溫度；必要時外加獨立 `3.3 V / ≥500 mA` LDO/Buck 從 `5V` 專供 `U2`。 |
| **G-P2-01** | **P2** | Design Risk | `R2` (`100 kΩ`), `R3` (`10 kΩ`) | `TXEN` 下拉 `100 kΩ`、`RXEN` 下拉 `10 kΩ` 阻值不一致（皆能有效下拉防止浮空，但建議統一 `10 kΩ` 提升抗雜訊）。 | 下版統一為 `10 kΩ`。 |
| **G-P3-01** | **P3** | Info | `U1.5V`, `U2.8 (DIO2)` | `5V` 留空於純 USB 供電正常；`DIO2` 留空配合 `kForceExternalRfSwitch = true` 符合 `E22-900M22S v1.3` §4.1 規定。 | 註記於原理圖避免誤報。 |

- **已核對通過（`Ground_Terminal_Rev2`）**：
  - `U2 (E22-900M22S)`：22 支腳位完全吻合 `v1.3` 規範與 `ground_receiver_pins.h`（`GROUND_TERMINAL_REV2`）；`R2/R3` 皆具下拉防浮空。

---

## 4. EasyEDA 規則檢查器（Lint）誤報平反紀錄

| 原始 Lint 告警 | 板別／元件 | 查證後裁定 | 原廠依據 |
|---|---|---|---|
| `P0 R006` 未接腳 | `main:U4.6 (V_BCKP)`、`U4.15 (VIO_SEL)` | **誤報（合規）** | `MAX-M10S_IntegrationManual.pdf` p.73–74：3.3 V 不備援模式**必須/應該留空** |
| `P0 R046` Res 接地 | `main:U9.2, U9.12 (LIS3MDL Res)` | **誤報（合規）** | `LIS3MDLTR.pdf` Table 2 p.7：明確規定 **Connect to GND** |
| `P0 R006` 未接腳 | `Cam_Mos:U1/U2 P$8 (3V3)` | **誤報（正常）** | `ESP32-CAM` 由 `5V` 供電，`3V3` 為板載 LDO 輸出 |
| `P0 R006` 未接腳 | `Ground_Terminal:U1.5V` | **誤報（正常）** | USB 供電時 `5V` 腳位為輸出，未接外部電源屬正常 |

---

## 5. 待決事項（`TBD`）與上電／台架驗證清單

1. **`[SPEC]` 歸檔 `E22-900M22S v1.3` 官方 PDF**：規格與 22 支腳位已完成核對，僅待將使用者提供之 `E22-900M22S User Manual v1.3` 歸檔為 `PCB/datasheet/E22-900M22S.pdf`（**勿混存 20-pin 的 `E22-900MM22S v1.0`**）。
2. **`[SPEC]` 修正 P0 項目後再打板／實機送電**：優先處理 `P-P0-01` (`R7`)、`P-P0-02` (`BQ25887 TS`)、`C-P0-01` (`Cam&Mos` High-Side 切換) 與 `C-P0-02` (`AOD4184A` 3.3 V 驅動)。
3. **`[TBD-MEASURE]` 上電必測項目**：
   - `power_Rev2`：`U5` I²C Scan 確認 `0x6A` vs `0x6B`；`TS` 節點電壓（目標 `45%–68%` of `V_REGN`）；`U11`/`U14` 2 A 滿載 `5 V` 漣波與 `L1`/`L2` 溫升；`U9`/`U17` 充電電流與溫升（目標 `Tj < 125 °C`）。
   - `main_Rev2`：`U3`/`U16` (`SGM2212-3.3`) 負載階躍瞬態波形（驗證大 `COUT` 無振盪）；`U4.7/U4.8` 上電斜率（`25–35,000 µs/V`）；`USB1`/`USB2` 正反插枚舉與 12 Mbps 訊號邊緣；`GPS_TX_B` / Peer `TX` / `RX` 單邊斷電倒灌電流（目標 `≈ 0 mA`）；`LoRa 921.5 MHz @ 22 dBm` 發射下 `MAX-M10S` `C/N0` 共存退化。
   - `Cam&Mos_Rev2`：伺服動作峰值電流與 `V_GS` / `V_DS` 實測；確認 `ESP32-CAM` 實板 `GPIO13` 配線。
   - `Ground_Terminal_Rev2`：實板 `SuperMini` 腳位 `1..9` 對應、`22 dBm` 連續 TX 下 `3V3` 壓降與 LDO 溫升。

---

## 6. 全系統正確項目 vs 錯誤／風險項目總清冊

### 6.1 核對正確項目（PASS）

- **網表與韌體腳位一致性**：
  - 4 塊板皆 **0 個單腳懸空（Single-Pin Net）誤打網名**。
  - `main:U1`（36 組腳位）、`main:U15`（17 組腳位，含 Peer UART 交叉與唯讀 `GPS_TX_B`）、`Ground_Terminal:U1`（9 組 LoRa 腳位）**逐腳 100% 吻合韌體**。
  - 跨板電源與控制連接器（`M_PWR1↔U6`、`B_PWR1↔U12`、`Cam_Mos:U15↔power:U15`、`CN2↔CN2`、`CN1↔CN4`、`CAM_1↔CAM_1`、`CAM_2↔CAM_2`）**腳位定義全數對應**。
- **`main_Rev2` 正確項目**：
  - `U1`/`U15 (ESP32-S3-WROOM-1-N16R2)`：`EN` RC（`10 kΩ + 1.1 µF`）、`Q1/Q2/Q4/Q5 (L8050)` 自動下載電路、UART0 交叉、`USB1/USB2` `CC1/CC2` 獨立 `5.1 kΩ` 下拉。
  - `U2 (E22-900M22S)`：**22 支腳位 100% 吻合 `v1.3` 規範**，`DIO2` 留空、`TXEN`/`RXEN` 獨立控管且有下拉。
  - `U25`/`U14 (CP2102N)`：`VBUS` 分壓 **`22.1 kΩ / 47.5 kΩ`**（`3.41 V`）、`RSTb` `1 kΩ` 上拉、`SUSPENDb` `10 kΩ` 下拉、`NC (10)` 留空、`EP` 接地、免外串 `D+/D-` 電阻。
  - `U4 (MAX-M10S-00B)`：`VIO_SEL` / `V_BCKP` 依 3.3 V 不備援規範留空、`RESET_N` 無對地電容、`D1 (PESD0402-140)` `0.25 pF` 適合 GPS、`L1=27 nH` 與 `C13=10 nF` 正確。
  - `U5`/`U18 (ICM-42688-P)`：`RESV` 接地、`AP_CS` 接 `SEN_3V3`、`U5=0x69` 成功避開 `DS3231 0x68`、`2.2 µF + 100 nF + 10 nF` 去耦齊全。
  - `U7`/`U22 (BMP580)`：`SDO=GND` (`0x46`)、`CSB=SEN_3V3`、`VDD` 經 `10 Ω + 100 nF` 保護、`INT` `100 kΩ` 下拉。
  - `U8 (DS3231MZ)`：`RST#` 正確無外部上拉；`U9 (LIS3MDLTR)`：`Res (2,12)=GND`、`C1=100 nF`、`SA1=GND` (`0x1C`)、`CS=SEN_3V3`、`1 µF + 100 nF` 去耦齊全。
  - `U23 (MCP23017)`：`A0–A2=GND` (`0x20`)、`RESET#` `10 kΩ` 上拉、`GPA7` 未作輸入；`U24 (TPS7A2033)`：`EN=IN`、`OUT=1.1 µF`、`NC (4)` 接 `GND` 合規。
  - `CARD1/CARD2`：SPI 上拉與 `22 Ω` 串阻合理；`BUZZER1 + Q3 + D9`：具續流二極體與 `100 kΩ` Gate 下拉。
- **`power_Rev2` 正確項目**：
  - `U3 (TPS62133RGTR)`：完全符合 Fig. 9-43；`U13/U16 (BQ29700)` + `Q1–Q4 (CSD16406Q3)`：**Common-Drain 背對背方向正確**、`R_BAT/C_BAT/R_V-` 數值符合規範。
  - `U11/U14 (TPS63020)`：`1 MΩ / 110 kΩ` 得 `5.045 V`、`68 kΩ + 4.7 pF` 符合官方 Fig. 28 2 A 瞬態補償。
  - `USB1` `CC1/CC2` 獨立 `5.1 kΩ`；`U8 (SGM2212-3.3)` `COUT = 10.1 µF`（貼線合規）。
- **`Cam&Mos_Rev2` 與 `Ground_Terminal_Rev2` 正確項目**：
  - `Cam_Mos`：`R3/R6 = 100 kΩ` Gate 下拉正確、`C1 (100 µF) + C2 (100 nF)` 去耦齊全、`ESP32-CAM 3V3` 輸出腳留空正常。
  - `Ground_Terminal`：`U2 (E22-900M22S)` 22 腳位完全吻合 `v1.3` 規範、`R2/R3` 下拉防浮空、`U1.5V` 留空正常。
- **EasyEDA Lint 誤報已平反**：`U4.6 (V_BCKP)`、`U4.15 (VIO_SEL)`、`U9.2/U9.12 (LIS3MDL Res)`、`Cam_Mos:U1/U2 3V3`、`Ground_Terminal:U1 5V` 皆確認為合規接法。

### 6.2 錯誤與風險項目（FAIL / RISK）與修正狀態

| 嚴重度 | ID | 板別 | 元件／網路 | 問題摘要 | 狀態／修正結果 |
|---|---|---|---|---|---|
| **P0 錯誤** | `P-P0-01` | `power` | `U5`, `R7` | `CBSET` 平衡電阻功耗 `1.458 W`（額定 0.1 W 的 14.6 倍） | ✅ 已於原理圖修正：改 `25121WF330JT4E` (`C53728`, `33 Ω / 1 W`, 實耗 `0.504 W`) |
| **P0 錯誤** | `P-P0-02` | `power` | `U5.7 (TS)`, `R8/R9` | `TS` 誤接 `3V3` → 常溫踩在 `VT5=34.375%` 停充；無電池為 `0 V` | ✅ 已於原理圖修正：`R9.2` 改接 `BQ_REGN`（源自 `U5.11 REGN`） |
| **P0 錯誤** | `C-P0-01` | `Cam_Mos` | `Q1/Q3`, `J1/J3`, `CN2/CN4` | Low-Side 切地致 `Vout-` 浮高，經 `PWM` 倒灌 ESP32-S3（>3.6 V） | ✅ 已於原理圖修正：改 High-Side `AOD4185` + `Q5/Q6 L8050`，`J3.2/J1.2→GND`，`PWM` 串 `330 Ω` (`R8/R10`) |
| **P0 錯誤** | `C-P0-02` | `Cam_Mos` | `Q1–Q4` | 原 `AOD4184A` 在 3.3 V 不保證導通 | ✅ 已於原理圖修正：移除 `Q2/Q4`，`Q1/Q3` 換 `AOD4185` (`C400894`) 由 `VIN+` 經 `L8050` 驅動，`LED1/2` 移至 `VOUT+` |
| **P1 重大** | `P-P1-01` | `power` | `U5.24 (PSEL)`, `R3` | `PSEL` 接 `USB_5V` 鎖死 `500 mA`，與 `ILIM 0.854 A` 衝突 | ✅ 已於原理圖修正：`U5.24→GND`、`R3→0402WGF7500TCE` (`C25132`, `750 Ω` ≈ `1.48 A`) |
| **P1 重大** | `P-P1-02` | `power` | `U11/U14.1 (VINA)` | `VINA` 直連 `BAT_1S+` (`24.7 µF`) 違反 Rev G–I `≤0.22 µF` | ✅ 已於原理圖修正：斷開電池直連，各補 `C42/C43` (`100 nF`) 至 `GND` |
| **P1 重大** | `P-P1-03` | `power` | `C1,C2,C27–30,C36–39` | `5 V` 軌用 `0603 6.3 V 22 µF` MLCC，裕度低且 DC-Bias 衰減大 | ✅ 已於原理圖修正：全換 `CL21A226MAQNNNE` (`C45783`, `0805 25 V X5R 22 µF`) |
| **P1 重大** | `P-P1-04` | `power` | `U9/U17` (`MCP73831`) | `500 mA` SOT-23-5 最差 `1.40 W` 過熱且無 Load-Sharing 難截止 | ⚠ 部分修正：`R10/R24` 已換 `AR03FTDX4701A` (`4.7 kΩ`, ~`213 mA`)；**仍須離線充電／測溫 (`TBD-MEASURE`)** |
| **P1 重大** | `P-P1-05` | `power` | `F1`, `U2` | 原 `F1` `6 V` vs `SMBJ5.0A` `Vc=9.2 V` 耐壓間隙；60 °C 降額 `1.50 A` | ✅ 已於原理圖修正：`F1` 換 `1812L260/16MR` (`C207075`, `16 V / 2.6 A hold`) |
| **P1 重大** | `C-P1-01` | `Cam_Mos` | `J1`, `J3` | 感性負載缺續流二極體 | ✅ 已於原理圖修正：補 `D1/D2` `B340A-13-F` (`C85098`, `K=VOUT+`, `A=GND`) |
| **P1 重大** | `C-P1-02` | `Cam_Mos` | `U1/U2` (`ESP32-CAM`) | `CAM_1/2` 無限流電阻；雙機共用 `5V_CAM` 峰值待測 | ⚠ 部分修正：`CAM_1/2` 已串 `R11/R12` (`1 kΩ`, `0603WAF1001T5E`)；**`GPIO13` 配線與峰值待實測** |
| **P1 重大** | `M-P1-01` | `main` | `U3/U16` (`SGM2212-3.3`) | 原 `COUT` 掛 `162.61 µF` / `41.30 µF`，超穩定上限 `1–10 µF` | ✅ 已於原理圖修正：`C5 (100 µF)` 移至 `VCC_5V`；重配後 `VCC_3V3=8.41 µF`、`VCC_3V3_B=7.90 µF` |
| **P1 重大** | `M-P1-02` | `main` | `TX`, `RX`, `GPS_TX_B` | 跨電源域倒灌風險（Peer UART 零歐直連、`GPS_TX_B` `1 kΩ`） | ✅ 已於原理圖修正：加入 `U29–U31` `SN74LVC1G125DBVR` (`C23654`)＋`C65–67`＋`R81–83` 隔離 |
| **P1 重大** | `M-P1-03` | `main` | `U4` (`R8`, `L2`, `RF_IN`) | `R8` 0402 功率不足；`L2` 後缺去耦；缺 SAW | ⚠ 部分修正：`R8` 已換 `1206W4F100JT5E` (`0.25 W`)，`L2` 後已補 `C63 (1 µF)+C64 (100 nF)`；**SAW 待實測評估** |
| **P1 重大** | `M-P1-04` | `main` | `U1.39` (`ADC_IN`), `CN4` | 實板分壓 **`3.20×`** vs 原韌體 `3.0f`（誤差 `6.67%`）；`CN4` 無保護 | ⚠ 部分修正：`main_rev2_pins.h` 已改 **`3.2667f`**（含 `power:R26`）並通過 3 env 編譯；`power:J_VBAT_SENSE` 已補供線；**實測精度待確認** |
| **P1 重大** | `M-P1-05` | `main` | `U4.4` (`TIMEPULSE`), `LED2` | 直掛 LED 具開機誤觸發 `SAFEBOOT_N` 邊界風險 | ✅ 已於原理圖修正：加 `Q6` (`AO3400A`)＋`R78` (`1 MΩ` 下拉) 緩衝驅動 `LED2` |
| **P1 重大** | `G-P1-01` | `Ground_Terminal` | `U1`, `U2` (`E22`) | SuperMini 板載 LDO 負擔 `U2` TX (`155 mA` 含裕度)＋S3 熱裕度未知 | **OPEN (`TBD-MEASURE`)**：實測 `3V3` 壓降與溫度，必要時外加獨立 3.3 V |
| **P1 重大** | 跨板 | `power↔main` | `J_BQI2C` / `BQ25887` 位址 | `main` 無 `J_BQI2C` 對接座；PDF 位址衝突（`0x6A` vs `0x6B`） | ✅ 決議（Q3）：Rev2 不跨板 I²C，`J_BQI2C` 保留為台架除錯座；電池電壓走 `J_VBAT_SENSE→CN4→ADC_IN` |
| **P1 重大** | 跨板 | BOM / 採購 | `E22-900M22S` vs `MM22S` | `E22-900MM22S` 為 20-pin 腳位完全不相容，易誤購貼錯 | ✅ `E22-900M22S.pdf` (v1.3) 已歸檔；採購鎖定 **22-pin (20×14 mm)** |
| **P2 次要** | `P-P2-01` | `power` | `U11/U14`, `L1/L2` | `1 µH (4.7 A)` 低壓滿載裕度緊、`5V_CAM` 超 `1 µH` 推薦表 | ✅ 已於原理圖修正：`L1/L2` 換 `FXL0420-1R5-M` (`C167205`, `1.5 µH, 5 A / Isat 6 A`) |
| **P2 次要** | `P-P2-02` | `power` | `U13/U16`, `Q1–Q4` | 低壓 `3.3 V` 時 `CSD16406Q3` 內阻升致 `OCD` 降至 ~`5.9 A` | **OPEN (`TBD-MEASURE`)**：實測 `3.0 V` 脈衝電流確認不誤跳 |
| **P2 次要** | `P-P2-03` | `power` | `U5.1 (PG#)`, `U5.6 (INT#)` | Open-drain 未用腳無測試點 | ✅ 已於原理圖修正：`R27/R28`=10 kΩ 上拉 `3V3`＋`TP_PG/TP_INT`（清除 NC） |
| **P2 次要** | `C-P2-01` | `Cam_Mos` | `U15` (`5V_CAM`) | 熱插拔長線無 TVS 保護 | ✅ 已於原理圖修正：補 `D3` `SMBJ5.0A R5G` (`C484018`) |
| **P2 次要** | `M-P2-01` | `main` | `U14/U25`, `C32/C53`, `USB1/2` | `C32/C53=1 µF` 偵測偏慢；12p USB-C 恐單面通訊 | ⚠ 部分修正：`C32/C53` 已換 `100 nF` (`FCC0603B104K500CT`)；**USB-C 正反插待實測** |
| **P2 次要** | `M-P2-02` | `main` | `U11`, `U26` | 原 `LESD5D5.0CT1G` `C_J max=20 pF`、`V_RWM=5 V` 緊 | ✅ 已於原理圖修正：改為 2× `USBLC6-2SC6` (`C7519`, `≤3.5 pF`, `5.25 V`) |
| **P2 次要** | `M-P2-03` | `main` | `U8.3` (`INT#/SQW`) | Open-drain 缺外部上拉電阻 | ✅ 已於原理圖修正：補 `R79` (`10 kΩ`, `0603WAF1002T5E`) 上拉至 `VCC_3V3` |
| **P2 次要** | `M-P2-04` | `main` | `WAT_SEN` (`U1.9 IO16`) | 外部接線無串聯限流保護 | ✅ 已於原理圖修正：串 `R80` (`330 Ω`, `0603WAF3300T5E`) |
| **P2 次要** | `M-P2-05` | `main` | `U5/U18.9` (`INT2/FSYNC`) | 不用 `FSYNC` 依 Table 9 應接地 | ✅ 已於原理圖修正：`U5.9`、`U18.9` 皆接 `GND` |
| **P2 次要** | `M-P2-06` | `main` | `U1.15 (IO3)`, `CN5` | Strapping 腳長線出板；單一 Key 共模控雙飛控 | ✅ 硬體已補：`Cam&Mos` `J_ARM_M/B` 雙獨立 Arming Key 斷開座；`main` `R84=100 kΩ` 下拉 `PWM_M`；**eFuse `EFUSE_STRAP_JTAG_SEL=0` 待確認** |
| **P2 次要** | `G-P2-01` | `Ground_Terminal` | `R2`, `R3` | `TXEN`/`RXEN` 下拉阻值不一致 | ✅ 已於原理圖修正：`R2` 換 `0603WAF1002T5E`（統一 `10 kΩ`） |
| **P2 次要** | 跨板 | `Cam_Mos` / `main` | `E22-900M22S` 手冊 | `v1.3` p.11 天線表誤植 433/490 MHz | **OPEN（採購）**：選用 915 MHz 天線（例 `TX915-*`） |
| **P3 資訊** | `P-P3-01` | `power` | `U5` (`BQ25887`) | TI 文件內部 `0x6A` / `0x6B` 衝突 | **OPEN (`TBD-MEASURE`)**：實板 I²C Scan 確認 |
| **P3 資訊** | `C-P3-01` | `Cam_Mos` | `U1/U2` `3V3` | 輸出腳留空屬正常 | 原理圖保留說明即可 |
| **P3 資訊** | `M-P3-01` | `main` | `U2` (`E22`), `RF2` | 確認僅走郵票孔不雙接 IPEX | ✅ PDF 已歸檔；待 PCB 佈線複核 |
| **P3 資訊** | `M-P3-02` | `main` | `D2`, `D8` (`1N5819HW`) | `SOD-123` 1 A 溫升 ~`101 °C`、高溫漏電較高 | **OPEN (`TBD-MEASURE`)**：實測溫度，必要時換 `SS14`/`SS24` |
| **P3 資訊** | `M-P3-03` | `main` | `U10` (`CR2032` 座) | `DS3231` 每 10 s 脈衝 `575–650 µA` | ✅ 結案：網表確認 `BS-0601-SK-4W` CR2032 座，ESR 10–20 Ω、`650 µA` 脈衝壓降 ~13 mV；僅留 BOM 實裝核對 |
| **P3 資訊** | `G-P3-01` | `Ground_Terminal` | `U1.5V`, `U2.8 (DIO2)` | 留空屬正常設計 | 原理圖保留說明即可 |
| **P3 資訊** | 跨板 | 第三方模組 | `ESP32-CAM` / `SuperMini` | 無本機原廠 PDF | **OPEN（實板）**：留存照片與腳位/LDO 紀錄 |
