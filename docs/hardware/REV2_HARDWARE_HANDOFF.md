# Rocket 2027 Rev2 航電硬體交接文件（`rocket_main_smd_Rev2`）

## 接手摘要

**2027-01-02，Codex 補記。維持 ObserveOnly，未燒錄、未更新 PCB，未獲准送廠或關閉 Issue。** 交接範圍為航電組長與 AI 在本機討論的 Rev2 供電、雙飛控及環境。新指示若有變更，依 [協作規則](../../AGENTS.md) 更新此節並保留日期紀錄。

航電 `main` 已於 [adec8b8](https://github.com/AllenXiao1230/rocket-2027-avionics/commit/adec8b8) 合併 `codex/power-rev2-sync`。本次整理前的 `5020f64` 只另改網站。從主倉開啟時以 `git ls-tree HEAD rocket-2027-avionics` 查鎖定版本，再對照航電倉的 `git status -sb` 和 `git log -1`。不要用舊工作副本覆蓋 [Rev2 原始工程](../../PCB/rocket_main_smd_Rev2.eprj2)。

### 下一位接手者先看

Codex（蕭瑄叡）2027-01-02 更新。下表保留舊單作為追溯，未完成事項依 [#45 總表](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/45) 和 [#44 伺服](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/44) 追蹤。

| 追蹤 | 已完成 | 仍待處理 |
| --- | --- | --- |
| [#8 供電](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/8#issuecomment-8299042555) | 原理圖與網表已同步，詳見下節 | 先確認外接 BMS 型號、保護端和中點相容性及反灌風險，確認前禁止接電池充電。盤點電芯、確認電池板負責人、尺寸、重量和採購缺口。 |
| [#29 主備分工](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/29#issuecomment-8290119296) | Rev2 各自判定，接管狀態僅供診斷 | 等隊長確認 Rev3 共用資源是否需要硬體仲裁、打板與測試日期及 3 月用板。 |
| [#31 低壓與請求保留](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/31#issuecomment-8290118336) | 桌面回歸與兩份 ObserveOnly 建置通過 | 實測電壓讀值、雙路同時負載與時間差、斷電恢復、Safe/Arm 接點連動及雙通道 HIL。軟體接受命令不代表實體釋放成功。 |
| [#28 實板驗證](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/28) 與 [#19 跨組待辦](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/19) | 已列出原理圖與板件差異 | 複核料庫與封裝、USB 限流及溫度管理、相機錄影與光耦時序。量各板電池端平均與峰值電流，確認續航 ≥ 5 h，回填 PDR 4.5。 |

### 對話與決議沿革

- Codex（蕭瑄叡）2027-01-02，航電組長已確認 [#45](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/45) 的感測器與電池決議。
  Rev2 取消 ADXL375 和 SHT31，保留 Main 的 WAT_SEN。到貨日期待確認。
  [ADR-0030](../adr/0030-isolate-the-reserved-payload-interface.md) 保留兩顆 18650 組成 1S2P。
  在 13.384 Wh 可用能量假設下，目標 READY 估 1.13 至 1.50 W，約 8.90 至 11.86 h。
  已覆核估算。1/12 待盤點電芯，後續實測續航、落水偵測及 VP-25 衝擊耐受。此次只改文件。

- Codex（蕭瑄叡）2027-01-02 14:26，#45 本機完成 ADS8353 麵包板移植（主倉 POFADC2，16 位元，設定每通道 12,001.2 Hz，舊檔仍可解碼）。飛行酬載核對 CFR 0x3440、REFDAC_A 0x1FF8、REFDAC_B 0x2FF8，失敗停止採集並回報，壞框計數及標記。飛行版仍為 4 kS/s。兩倉原始碼比對隔離建置副本一致。台架、飛行與內建 ADC 三個環境編譯通過，酬載 native 6/6、Python 3/3、台架自測通過。待實板驗證 SPI、參考電壓、持續取樣及 SD 缺號。未改 PCB、未燒錄。

- **2026-12-30 至 12-31，環境與原理圖。** 本機曾啟動地面站及回收模擬器。EasyEDA 桌面來源 `https://client` 曾遭拒，使用者僅同意在 MCP 允許該來源並維持本機監聽。換機先確認連線及工程識別，不沿用舊分頁 ID。航電組長當時選擇保留 UART 隔離、加備援 PWM 100 kΩ 下拉，線束未定先註記供電限制。第三輪修正見 `5e01a36`，舊供電圖後由 ADR-0079 取代。
- **2027-01-01，環境複核。** 主倉事件記錄顯示已對齊 Antigravity 的 23 個一般技能與 8 個 CAD 技能，GemCAD MCP 初始化成功。離線原理圖 95 項和 PCB 21 項通過，僅代表當時工具測試。換機依 [技能清單](../agents/skills.md) 和 [地面站說明](../../code/apps/ground_station/README.md) 核對本機環境。
- **2027-01-02，飛控。** 航電組長同意依隊長決議修正。取消固定 800 ms 等待及接管前提。Main 解保讀值需 ≥ 6,600 mV 且資料年齡 ≤ 500 ms。確認升空後低壓只告警。自主下降時暫時互鎖可保留請求，SAFE、解除 ARM、失去資格或重啟等情況取消，已接受的命令不重放。詳見 [ADR-0078](../adr/0078-independent-local-drogue-requests.md)。
- **2027-01-02，驗證。** 先前重現的四項失敗已由 `6e33fb6` 修正。[軟體複驗 §6.5](../FIRMWARE_V3_ARCHITECTURE_PLAN.md) 記錄 Flight Core 171/171（MinGW i686、SSE2）、協定 17/17、地面站 Windows 58/58 及 Pyodide 6/6。後六項因 Windows 符號連結權限改在隔離環境執行。兩份主備韌體僅編譯，無實機或飛行驗證。
- **2027-01-02，供電。** 隊長 12/31 決定伺服與飛控分電池、同載板，取代 12/25 共用電池方案。航電組長選定主備各自 USB-C、保留中點、外接 BMS、不裝 NTC。TS 固定分壓無電芯測溫，未證實 PowerPath。伺服用 18350 仍是候選，若採用則兩組共 4 顆，主傘熔斷板另計。須驗證待命 4.57 h 後帶載表現及伺服端瞬態 ≤ 6.8 V。依 [ADR-0079](../adr/0079-rev2-power.md) 和 [原理圖審查](REV2_SCHEMATIC_REVIEW.md)，`5e9b14d` 的 Power 72 網、Cam & Mos 31 網均無接線差異，ERC 零錯誤，各留一組料庫警告。Power 以非空網名重算為 384 個已接腳位，取代早期口頭數字 370。
- **2027-01-02，跨機交接。** 主倉 `cd607f9` 鎖定航電 `adec8b8`，`2b2f327` 加入跨 AI 交接規則。使用者要求航電倉也能獨立接手，故在此補記。後續查 [主倉協作事件](https://github.com/Jack6Zheng/rocafarocket/blob/main/系統工程組/AI協作/系統工程組_協作事件_20261123.log) 與各 Issue 最新留言。

## 2027-01-02　#8 原理圖交接

已同步 EasyEDA 工作副本，原始檔 SHA-256 為 `C65012C1EA46F11987BAFC89117AD60A9DCD99DF7E92EE0CB70D40EE566DB86B`。
只變更兩張原理圖，五份 PCB 版本均未變更。既有 PCB 與製造檔不可用於此設計。

| 來源 | 去向 | 介面 |
| --- | --- | --- |
| USB1、USB2 | U5、U23 | 各自的 BQ25887，外接 BMS，無電芯測溫 |
| CN1、CN2 | U3、U22 | 各自 2S，依序為負、正、中點。U6、U12 各輸出 5 V |
| J20、J21 | U20、U21 | 兩組另外的受保護 2S，分別經 F20、F21 |
| J22、J23 | Cam & Mos CN1、CN3 | 1 為對應回流、2 為標稱 6 V。分別經 J_ARM_M、J_ARM_B 到 J3、J1 |
| 相機外部 5 V | Cam & Mos U15 | 1 為 CAM_GND、2 為 5V_CAM。OK1、OK2 隔離 GPIO13 同步 |

J_VBAT_B 是備用量測座，未新增飛控 ADC。兩個伺服回流經控制線接到飛控共地。光耦隔離只涵蓋相機同步。
充電、電池保護與台架放行條件見 [ADR-0079](../adr/0079-rev2-power.md)。

## 舊版交接紀錄


> **交接結論（BLUF）**：4 塊 Rev2 板（`power_Rev2`、`Cam&Mos_Rev2`、`main_Rev2`、`Ground_Terminal_Rev2`）的 **4 項 P0 必改缺陷與所有可落地 P1 / P2 項目已於原理圖全數修正完成**，EasyEDA DRC 與 `.enet` 網表驗證皆為 **0 error / 0 fatalError / 0 short / 0 dangling / 0 single-pin named net**；`main_rev2_pins.h` 分壓常數已對齊實板為 `kBatteryDividerScale = 3.2667f`（含 `power:J_VBAT_SENSE` 串聯 `R26 = 1 kΩ`）。**2026-12-30 第二輪（`/grill-me` Category A 決議）已再補：`Cam&Mos` 雙獨立 Arming Key 斷開座 `J_ARM_M/B`、`main` `PWM_M` 下拉 `R84`、`power` `J_VBAT_SENSE` 與 `PG#/INT#` 上拉＋測試點（見 §2.5）。**2026-12-31 已同步 Power PCB 網表。PCB DRC 尚有 137 筆錯誤，暫緩送板。台架、HIL 與飛行資格仍待驗證。**

---

## 1. 交接範圍與專案基線

| 項目 | 路徑／數值 | 備註 |
| --- | --- | --- |
| **已修正 EasyEDA 專案** | [rocket_main_smd_Rev2.eprj2](../../PCB/rocket_main_smd_Rev2.eprj2) | 4 張原理圖已修正。本次只更新 power PCB，布局與布線待完成 |
| **修改前本機備份** | `PCB/rocket_main_smd_Rev2_backup_20261230.eprj2`（第一輪前）<br>`PCB/rocket_main_smd_Rev2_backup_pre_catA.eprj2`（第二輪前） | 第一輪前 SHA-256 `777f8ab4b91fd9d6923a61321fa9bf25c8790e48219b61b95d10b51ed27b6fc8`（僅留本機不進 Git；Git 歷史點：`2c583e3` → `1704fe1` → `f263abd`） |
| **官方原廠 Datasheet** | [PCB/datasheet/](../../PCB/datasheet/)（**33 份 PDF**） | 含已歸檔 `E22-900M22S.pdf` v1.3 與 6 份新導入元件 PDF |
| **IC 設計規則總典** | [IC_DESIGN_REFERENCE.md](IC_DESIGN_REFERENCE.md) | 原廠接線規則、公式、位址真值表與陷阱 |
| **完整審查紀錄** | [REV2_SCHEMATIC_REVIEW.md](REV2_SCHEMATIC_REVIEW.md) | 分板 P0–P3、Power Tree、I²C 表與修正狀態 |
| **韌體分壓常數對齊** | [main_rev2_pins.h](../../code/firmware/main_flight_computer/src/board/main_rev2_pins.h) | `kBatteryDividerScale` 已由 `3.0f` 改為 **`3.2667f`**（`power:R26=1 kΩ` + `main:R13=33 kΩ / R18=15 kΩ` ⇒ `49/15`） |

### 1.1 四塊板原理圖修正後狀態

| 板別 | 元件數 | 網路數 | EasyEDA DRC 結果 | 單腳懸空命名網路 |
| --- | ---: | ---: | --- | ---: |
| `power_Rev2` | 102 | 60 | 0 error / 0 fatalError / 0 short / 4 warn (`ATTRMATCHCODE`) | 0 |
| `Cam&Mos_Rev2` | 36 | 24 | 0 error / 0 fatalError / 0 short / 2 warn（`ATTRMATCHCODE` 10、`CHECKFLOATPIN` 22；已擴 A2 消除 250 筆 `OBJECTOUTSIDESHEET`） | 0 |
| `main_Rev2` | 215 | 145 | 0 error / 0 fatalError / 0 short / warn 僅 `ATTRMATCHCODE` 11、`CHECKFLOATPIN` 30+8（已修 `U2.9`、`CARD1/2.1`、`C68`、`R87` 與重複 `SEN_3V3`） | 0 |
| `Ground_Terminal_Rev2` | 10 | 12 | 0 error / 0 short / 2 warn | 0 |

---

## 2. PCB 更新與手動拉線操作指南

在 EasyEDA Pro 對其餘三板（§2.2–2.4）執行「從原理圖更新 PCB」。Power 已匯入本輪變更，請從 §2.1 的布局與布線工作接手。

### 2.1 `power_Rev2`

**2026-12-31 同步紀錄｜暫緩送板**

以航電 `af58a68` 為基準，在 EasyEDA Pro 4.1.148 對 `power` PCB 匯入原理圖變更，保留既有設計規則。其餘三板的設計版本未變動，未重新匯出 Gerber。

| 檢查項目 | 同步結果 |
| --- | --- |
| 元件 | PCB 由 94 件增至 102 件，補入 `C42`、`C43`、`R26–R28`、`TP_PG`、`TP_INT`、`J_VBAT_SENSE`。原有 17 件料號差異已消除，其中 14 件更換封裝尺寸。 |
| 網表 | 分別匯出原理圖與 PCB 的 `.enet`，按位號和腳號核對。雙方 338 筆腳位紀錄相符，排除空網名後共 60 網。封裝、料號與 Value 欄位一致。 |
| PCB DRC | **64 筆間距錯誤、73 筆連接性錯誤**。其中貼片焊盤對導線有 37 筆間距錯誤，`GND` 有 21 筆連接性錯誤。§1.1 的零錯誤紀錄僅適用於原理圖。 |
| 待核料 | 匯入時原理圖檢查提示 `R3`、`R26` 的屬性與供應商編號不符。兩份網表的 `R3` Value 均空白，需依料號與 BOM 核對。 |

先擺放新增元件，檢查大封裝周圍的舊銅箔和過孔，再依下列清單重拉異動網路。重鋪銅後重跑 PCB DRC，重新匯出兩份網表逐腳比對。間距與連接性錯誤清零並複核前，不得將本版作為製造檔來源。

飛控備援由 `U10.2` 的 `BAT_1S+` 供電，經 `U11.10/11` 輸入、`U11.4/5` 輸出至 `5V_BACKUP` 和 `U12.2`。回收備援的 2S 電池另見 §6。

- **封裝變更（需確認周邊淨距與重拉銅箔）**：
  - `R7`：0603 → **`2512`**（`25121WF330JT4E` `33 Ω / 1 W`），`BQ25887` 平衡電阻散熱請留適當鋪銅。
  - `F1`：1206 → **`1812`**（`1812L260/16MR` `16 V / 2.6 A hold`）。
  - `L1` / `L2`：1008 → **`4.4×4.2 mm`**（`FXL0420-1R5-M` `1.5 µH / 5 A / Isat 6 A`），功率開關迴路盡量縮短加寬。
  - `C1, C2, C27–C30, C36–C39`：0603 → **`0805`**（`CL21A226MAQNNNE` `22 µF / 25 V X5R`）。
- **同尺寸換值（仍需核對焊盤連接）**：`R3`（`750 Ω` 0402）、`R10`/`R24`（`4.7 kΩ` 0603）。
- **新增元件**：`C42`、`C43`（0603 `100 nF`），**必須緊靠 `U11.1` / `U14.1 (VINA)` 與 `GND`** 擺放。
- **異動網路（需重拉飛線）**：
  - `BQ_REGN`：由 `U5.11` / `C14.2` 拉至 `R9.2`（`TS` 分壓頂端）。
  - `U5.24 (PSEL)`：脫離 `USB_5V`，改接 `GND`。
  - `U11.1` / `U14.1 (VINA)`：已斷開 `BAT_1S+` / `BAT_1S+_CAM`，僅接 `C42` / `C43` 至 `GND`（`EN` 與 `PS/SYNC` 仍保留接電池）。
  - **第二輪新增元件／網路**：另見 §2.5（`J_VBAT_SENSE`、`R26–R28`、`TP_PG`、`TP_INT`）。

### 2.2 `Cam&Mos_Rev2`

- **移除元件**：`Q2`、`Q4`。
- **替換與新增元件**：
  - `Q1`、`Q3`：改為 **`AOD4185`**（TO-252-3 P-MOSFET，`1=G, 2/Tab=D, 3=S`）。
  - `Q5`、`Q6`：新增 **`L8050QLT1G`**（SOT-23 NPN 前級驅動）。
  - `R7`、`R9`：新增 0603 `10 kΩ`（`G–S` 上拉至 `VIN+_M` / `VIN+_B`）。
  - `R2`、`R5`：同封裝換 `1 kΩ`（0603）；`R1`/`R4`（`1.8 kΩ`）與 `LED1`/`LED2` 改掛 `VOUT+_M` / `VOUT+_B` 側。
  - `D1`、`D2`：新增 **`B340A-13-F`**（SMA DO-214AC，**緊靠 `J3` / `J1` 連接器**，陰極 `K` 接 `VOUT+`、陽極 `A` 接 `GND`）。
  - `R8`、`R10`：新增 0603 `330 Ω`（串聯 `PWM_M` / `PWM_B`）。
  - `R11`、`R12`：新增 0603 `1 kΩ`（靠近 `CAM_1` / `CAM_2` 插座）。
  - `D3`：新增 **`SMBJ5.0A R5G`**（SMB TVS，靠近 `U15` `5V_CAM` 輸入）。
- **異動網路**：兩路切換全面改為 **High-Side**（`VIN+_M/B → Q1/Q3.S`、`Q1/Q3.D → VOUT+_M/B → J3/J1.1`、`J3/J1.2` 與 `CN1/CN3.1` 改永久直連 `GND`）；`PWM_M/B` 經 `R8/R10` 輸出至 `PWM_M/B_OUT → J3/J1.3`。
- **外觀清理（非電氣）**：舊 `D4184 N Channel Mosfet driver board` 內嵌參考圖已於第二輪（`sch_PrimitiveObject.delete`）刪除；第二輪新增之 `J_ARM_M/B` 另見 §2.5。

### 2.3 `main_Rev2`

- **移位與換值**：
  - `C5`（`100 µF` 固態鋁電容）：**由 `VCC_3V3` 改接 `VCC_5V`**（建議靠 `U3.3 VIN` 擺放）。
  - `VCC_3V3` / `VCC_3V3_B` 縮容（符合 `SGM2212-3.3` `COUT ≤ 10 µF`）：`C1, C6, C34, C39` → `2.2 µF`（0603）；`C11, C26, C29, C47, C50` → `1 µF`（0603）；`C2, C22, C28, C32, C53` → `100 nF`（0603）。
  - `R8`（GPS 主動天線 Bias-T 限流）：0402 → **`1206`**（`1206W4F100JT5E` `10 Ω / 0.25 W`）。
- **移除並取代**：移除 `U12, U13, U27, U28`；`U11`、`U26` 改為 **`SOT-23-6L` `USBLC6-2SC6`**（**緊靠 `USB1`/`USB2` 連接器**，`D+`/`D-` 等長差分穿過 `1↔6`、`3↔4`，`2=GND`、`5=VBUS`）。
- **新增元件**：
  - `U29, U30, U31`（**`SN74LVC1G125DBVR`** SOT-23-5）＋ `C65–C67`（`100 nF`）＋ `R81–R83`（`100 kΩ`）：注意各自供電域不同（`U29`/`U31` 吃 `VCC_3V3_B`，`U30` 吃 `VCC_3V3`）。
  - `C63`（`1 µF`）＋ `C64`（`100 nF`）：**緊靠 `U4.7/U4.8`**（`GPS_VDD_FILT` 節點）。
  - `Q6`（`AO3400A` SOT-23）＋ `R78`（`1 MΩ` 0603）：緩衝 `LED2` 與 `GPS_PPS`。
  - `R79`（`10 kΩ` 0603）：`DS3231_SQW` 上拉至 `VCC_3V3`。
  - `R80`（`330 Ω` 0603）：`WAT_SEN.1` 串聯限流。
- **異動網路**：
  - `TX → U29 → TX_ISO_B → U15.21`
  - `U15.22 → RX_B → U30 → RX → U1.6`
  - `GPS_TX → U31 → GPS_TX_ISO → R75 → GPS_TX_B → U15.25`
  - `U5.9`、`U18.9`（`ICM-42688-P` `INT2/FSYNC`）改接 `GND`；請同時確認先前的 **`U5.1 (AP_AD0) → SEN_3V3`** 飛線已完成鋪銅。
  - `U2 (E22-900M22S)` 佈線鐵律：**模組正下方禁止走任何高速／電源線**，僅使用郵票孔 `Pin 21 (ANT)` 至 `RF2`，嚴禁與 IPEX 雙接。
  - **第二輪新增元件**：另見 §2.5（`R84` `100 kΩ` 下拉 `PWM_M`）。

### 2.4 `Ground_Terminal_Rev2`

- `R2` 同封裝（0603）換為 `10 kΩ`（`0603WAF1002T5E`），統一與 `R3` 一致，無需重拉銅箔。

### 2.5 第二輪（Category A）異動 — 2026-12-30（commit `f263abd`）

| 板別 | 位號 | 操作 | 料號（LCSC） | 說明 |
| --- | --- | --- | --- | --- |
| `Cam&Mos` | `J_ARM_M`, `J_ARM_B` | 新增 (×2) | `XT30PW-M` (`C431092`) | 串於 `CN1.2→VIN+_M`、`CN3.2→VIN+_B`；網路 `VIN_RAW_M/B`（輸入側）→ `VIN+_M/B`（負載側） |
| `Cam&Mos` | 內嵌圖 | 刪除 | — | `D4184` 舊參考圖 |
| `main` | `R84` | 新增 | `0603WAF1003T5E` (`C25803`) | `PWM_M`(`U1.15 IO3`) → `GND` 100 kΩ 下拉 |
| `power` | `J_VBAT_SENSE` | 新增 | `BM02B-GHS-TBT(LF)(SN)` (`C161690`) | `1:GND, 2:VBAT_SENSE`，與 `main:CN4` 1-to-1 對接 |
| `power` | `R26` | 新增 | `0603WAF1001T5E` (`C21190`) | `BAT_2S+`→`J_VBAT_SENSE.2` 串聯 1 kΩ（線束短路限流 8.4 mA／70.6 mW） |
| `power` | `R27`, `R28` | 新增 | `RC0402FR-0710KL` (`C60490`) | `PG#`/`INT#` 10 kΩ 上拉至 `3V3` |
| `power` | `TP_PG`, `TP_INT` | 新增 | `Test-Point` (0.5 mm) | 測試點（已清除 `U5.1`/`U5.6` No-Connect 標記） |

> Power 已匯入上述元件，待手動擺放與拉線。Cam&Mos 及 main 仍須從原理圖更新 PCB。`J_ARM_M/B` 為高電流路徑（XT30，銅寬參考 `CN1/CN3`）。第二輪 DRC：4 張圖 0 error / 0 fatalError；`.enet` 斷言通過（`CN1.2=J_ARM_M.1`、`J_ARM_M.2=VIN+_M`、`CN3.2=J_ARM_B.1`、`J_ARM_B.2=VIN+_B`、`PWM_M={U1.15,CN2.3,R84.2}`、`BQ_PG_N={U5.1,R27.1,TP_PG.1}`、`BQ_INT_N={U5.6,R28.1,TP_INT.1}`）。
> **外觀／目視備註**：`Cam&Mos` 的 `J_ARM_M/B` 周圍標籤略擠、`power` 的 `R28` 位於 `M_Power` 框外（皆為純外觀問題，電氣連線已由網表確認）；`main:R84` 放大截圖未拍到正確區域，僅靠 `.enet` 網表驗證，建議開圖時順手目視確認。

---

### 2.6 第三輪原理圖修正與同步 — 2026-12-31（接手 Codex 中斷任務，未更新 PCB）

針對 `bc081cb` 逐網複核發現的問題，在 EasyEDA 副本（`PowerRev2-af58a68.eprj2`）完成修正後，已同步回 [rocket_main_smd_Rev2.eprj2](../../PCB/rocket_main_smd_Rev2.eprj2)（SHA-256：`FFC6275AD8F05755051494A673471BF9F0B39C7849E9E17F0808CA98D6892196`，`PRAGMA integrity_check = ok`；修正前備份位於 `Rev2-schematic-20261231/_備份/rocket_main_smd_Rev2_before原理圖修正_20261231.eprj2`，SHA-256：`56EEDCCE9DC2EF92C69EB7A7979CF9FF6D737694552F7B7585BCCA49178B110C`）。**本次未更新任何 PCB 文件**（SQLite `documents` 表完全一致，僅更新 Main 與 Cam&Mos 兩張原理圖縮圖與 `history_data` 紀錄 `544–552`）。

| 板別 | 位號／項目 | 操作 | 實際驗證結果（`.enet`） |
| --- | --- | --- | --- |
| `main` | `U2.9`, `C1.1`, `C2.1`, `C3.1`, `C4.2` | 補線接回主電源 | 由孤立網 `$1N50265` 接回 `VCC_3V3`；`VCC_3V3` 總去耦 `8.410 µF`（符合 `SGM2212-3.3` `1–10 µF`） |
| `main` | `CARD1.1`, `CARD2.1`, `R85`, `R86` | 清除 DAT2 No-Connect，新增 10 kΩ 上拉 | `R85` (`VCC_3V3`→`$1N50464`=`CARD1.1`)、`R86` (`VCC_3V3_B`→`$1N50465`=`CARD2.1`)，`ARG03FTC1002` |
| `main` | `R23, R32, R36, R51, R61, R62` | 統一 SD 上拉值 | 由 `4.7 kΩ` (`AR03FTDX4701A`) 改為 `10 kΩ` (`ARG03FTC1002`) |
| `main` | `C68` | 新增 GPS 穩壓器輸入旁路 | `1 µF` (`CGA0603X5R105K500JT`) 接 `$1N50462` (`L5.2`, `U24.1`, `U24.3`) 至 `GND` |
| `main` | `R87` | 新增備援 PWM 下拉 | `100 kΩ` (`0603WAF1003T5E`) 接 `PWM_B` (`U15.35`, `CN1.3`) 至 `GND` |
| `main` | `SEN_3V3` 重複標籤與註記 | 清理重複網名、補 4 則註記 | 重複 `SEN_3V3` ERC 警告消除；補註 `GPS_INT`、`UART1 115200`（已調位存檔）、`U29–U31`、`U14/U25` |
| `Cam&Mos` | 圖框與警告註記 | 保留供電架構，A4→A2，補 6 則註記 | 36 元件 / 130 腳位 / 24 網零電氣差異；消除 250 筆 `OBJECTOUTSIDESHEET`；標註 `ADR-0026` / `DS3218MG 4.8–6.8 V` / `2S 8.4 V` 限制與 `GPIO13` 確認 |

> **尚未完成**：`main` / `Cam&Mos` / `Ground_Terminal` 三板仍待由原理圖更新 PCB；`power` PCB 仍有 137 筆 DRC 錯誤；`UART` 單側斷電架構維持原樣待量測；`Cam&Mos` 致動器供電規格與線束待確認；實板電氣與 HIL 驗證未進行。同步前若於 EasyEDA 開啟新版，建議再目視複核 `main` 上 `GPS_INT` / `UART1` 註記位置及重新匯出一份 `main`/`cam` 網表。

---

## 3. BOM 變更差異總表

| 板別 | 位號 | 操作 | MPN（LCSC 編號） | 封裝 |
| --- | --- | --- | --- | --- |
| `power` | `R7` | 替換 | `25121WF330JT4E` (`C53728`) | R2512 |
| `power` | `R3` | 替換 | `0402WGF7500TCE` (`C25132`) | R0402 |
| `power` | `R10, R24` | 替換 | `AR03FTDX4701A` (`C2924150`) | R0603 |
| `power` | `F1` | 替換 | `1812L260/16MR` (`C207075`) | F1812 |
| `power` | `L1, L2` | 替換 | `FXL0420-1R5-M` (`C167205`) | SMD 4.4×4.2 |
| `power` | `C1,C2,C27–30,C36–39` | 替換 (×10) | `CL21A226MAQNNNE` (`C45783`) | C0805 |
| `power` | `C42, C43` | 新增 (×2) | `FCC0603B104K500CT` (`C5137636`) | C0603 |
| `Cam&Mos` | `Q2, Q4` | 移除 (×2) | 原 `AOD4184A` | TO-252 |
| `Cam&Mos` | `Q1, Q3` | 替換 (×2) | `AOD4185` (`C400894`) | TO-252-3 |
| `Cam&Mos` | `Q5, Q6` | 新增 (×2) | `L8050QLT1G` (`C49581`) | SOT-23-3 |
| `Cam&Mos` | `R2, R5, R11, R12` | 替換/新增 (×4) | `0603WAF1001T5E` (`C21190`) | R0603 |
| `Cam&Mos` | `R7, R9` | 新增 (×2) | `0603WAF1002T5E` (`C25804`) | R0603 |
| `Cam&Mos` | `R8, R10` | 新增 (×2) | `0603WAF3300T5E` (`C23138`) | R0603 |
| `Cam&Mos` | `D1, D2` | 新增 (×2) | `B340A-13-F` (`C85098`) | SMA (DO-214AC) |
| `Cam&Mos` | `D3` | 新增 | `SMBJ5.0A R5G` (`C484018`) | SMB |
| `main` | `C1,C6,C34,C39` | 替換 (×4) | `CGA0603X5R225K250JT` (`C6119859`) | C0603 |
| `main` | `C11,C26,C29,C47,C50,C63` | 替換/新增 (×6) | `CGA0603X5R105K500JT` (`C6119852`) | C0603 |
| `main` | `C2,C22,C28,C32,C53,C64–67` | 替換/新增 (×9) | `FCC0603B104K500CT` (`C5137636`) | C0603 |
| `main` | `R8` | 替換 | `1206W4F100JT5E` (`C17903`) | R1206 |
| `main` | `R78` | 新增 | `0603WAF1004T5E` (`C22935`) | R0603 |
| `main` | `R79, R81–83` | 新增 (×4) | `0603WAF1002T5E` / `0603WAF1003T5E` | R0603 |
| `main` | `R80` | 新增 | `0603WAF3300T5E` (`C23138`) | R0603 |
| `main` | `Q6` | 新增 | `AO3400A` (`C5379092`) | SOT-23-3 |
| `main` | `U29, U30, U31` | 新增 (×3) | `SN74LVC1G125DBVR` (`C23654`) | SOT-23-5 |
| `main` | `U12, U13, U27, U28` | 移除 (×4) | 原 `LESD5D5.0CT1G` | SOD-523 |
| `main` | `U11, U26` | 替換 (×2) | `USBLC6-2SC6` (`C7519`) | SOT-23-6L |
| `Ground_Terminal` | `R2` | 替換 | `0603WAF1002T5E` (`C25804`) | R0603 |
| `Cam&Mos`（第二輪） | `J_ARM_M, J_ARM_B` | 新增 (×2) | `XT30PW-M` (`C431092`) | CONN-TH_XT30PW-M |
| `main`（第二輪） | `R84` | 新增 | `0603WAF1003T5E` (`C25803`) | R0603 |
| `power`（第二輪） | `J_VBAT_SENSE` | 新增 | `BM02B-GHS-TBT(LF)(SN)` (`C161690`) | CONN-SMD_2P-P1.25 |
| `power`（第二輪） | `R26` | 新增 | `0603WAF1001T5E` (`C21190`) | R0603 |
| `power`（第二輪） | `R27, R28` | 新增 (×2) | `RC0402FR-0710KL` (`C60490`) | R0402 |
| `power`（第二輪） | `TP_PG, TP_INT` | 新增 (×2) | `Test-Point` | Test-Point-0.5mm |

> **採購防呆提醒**：LoRa 模組務必鎖定 **22-pin `E22-900M22S`（`C411293`, `20×14 mm`）**，嚴禁誤購 20-pin 不相容之 `E22-900MM22S`；天線須選 **915 MHz**（`E22-900M22S v1.3` p.11 原廠表誤植為 433/490 MHz）。

---

## 4. 尚有問題與未閉合風險總表（Open Issues & Risks）

### 4.1 架構／跨板未決項目

| ID | 嚴重度 | 板別／領域 | 問題描述與後續決議方向 |
| --- | --- | --- | --- |
| `power↔main` | **已決議** | `J_BQI2C` / `BQ25887` | **Rev2 不做跨板 I²C**：`power:J_BQI2C`（含 `R17/R18`）定調為純台架除錯座；電池電壓改由 `power:J_VBAT_SENSE` → `main:CN4` → `ADC_IN`（`3.2667×`）。`0x6A`/`0x6B` 衝突僅影響台架使用，實板 I²C Scan 後再定。 |
| `M-P2-06` | **硬體已補／待 PCB** | `Cam&Mos:J_ARM_M/B` / `main:R84` | 已加雙獨立 XT30 Arming Key 斷開座 `J_ARM_M`（`CN1→VIN+_M`）、`J_ARM_B`（`CN3→VIN+_B`），SAFE 時實體切斷回收能量（對齊 ADR-0019 / ADR-0018）；`PWM_M`(`IO3`) 補 `R84=100 kΩ` 下拉。**尚待**：eFuse `EFUSE_STRAP_JTAG_SEL=0` 確認、`main:CN5` 僅保留狀態回讀之文件化。 |
| `ADR-0025` / `ADR-0010` | **P1（待隊長回覆）** | 系統架構 | Rev2 維持單板雙 MCU、**不加硬體 Authority Latch**。已開立 [Issue #29](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/29)（指派 `@Jack6Zheng`）詢問「雙向互監 vs. 單向硬體 Authority Latch」及 Rev2/Rev3 分板規劃；追蹤見 [FIRMWARE_V3_ARCHITECTURE_PLAN.md](../FIRMWARE_V3_ARCHITECTURE_PLAN.md) §10。 |
| `P-P2-03` | **已修（原理圖）** | `power:U5` | `PG#`→`R27 10 kΩ`↑`3V3`＋`TP_PG`；`INT#`→`R28 10 kΩ`↑`3V3`＋`TP_INT`（已清除 `U5.1/U5.6` 的 No-Connect 標記）。 |
| `M-P3-03` | **已結案（文件）** | `main:U10` | 網表確認為 `BS-0601-SK-4W` **CR2032** 座（ESR ~10–20 Ω，`650 µA` 脈衝壓降 ~`13 mV`）符合需求；僅留 BOM 實裝核對。 |
| `BOM/外部` | **P3** | 第三方模組 | `ESP32-CAM` 與 `ESP32-S3 SuperMini` 無原廠 PDF，須留存採購批次實板照片與 LDO 型號紀錄。 |

### 4.2 上電台架必測項目（`TBD-MEASURE`）

| ID | 嚴重度 | 板別 | 量測項目與判定基準 |
| --- | --- | --- | --- |
| `P-P1-04` | **P1** | `power` | `MCP73831`（`R10/R24=4.7 kΩ` → ~`213 mA`）**無 Power-Path Load Sharing**；實測充電電流與 SOT-23-5 溫升（`Tj < 125 °C`），並明定須離線充電（避免系統負載造成永不截止）。 |
| `P-P2-02` | **P2** | `power` | `BAT_1S+` / `BAT_1S+_CAM` 於 `3.0 V` 低壓下實測最大脈衝負載，確認小於 `BQ29700` OCD 門檻（約 `~5.9 A`）並保留裕度。 |
| `P-P3-01` | **P3** | `power` | `BQ25887` I²C Scan（確認 `0x6A` vs `0x6B`）、`TS` 節點電壓（目標 **`45%–68%` of `V_REGN`**）、`R7` 平衡動作時溫升。 |
| `C-P1-02` | **P1** | `Cam&Mos` | 雙 `ESP32-CAM` 同時開機/錄影峰值電流與 `5V_CAM` 壓降（勿觸發 `TPS63020` `2 A` 限流）；實板確認 `ESP32-CAM` `GPIO13` 與 SD 卡配線無衝突；量測伺服動作時 `AOD4185` `V_GS`/`V_DS` 壓降。 |
| `M-P1-03` | **P1** | `main` | `LoRa 921.5 MHz @ 22 dBm` 連續發射時量測 `MAX-M10S` `C/N0` 退化量，決定是否須外加 GNSS SAW filter；另確認 `U4.7/U4.8` 上電斜率介於 **`25–35,000 µs/V`**。 |
| `M-P1-04` | **P1** | `main` | 萬用表實測 `ADC_IN` 分壓精度（韌體已改 `3.2667f`，含 `power:R26=1 kΩ`）；`J_VBAT_SENSE → CN4` 線束 Pin 對 Pin（`1:GND, 2:VBAT_SENSE`）；確認外部 `CN4` 輸入電壓 **`< 10 V`**。 |
| `M-P2-01` | **P2** | `main` | 實測 12-pin `USB1`/`USB2` **正反插**皆可穩定枚舉與通訊；驗證 `SGM2212-3.3` 負載階躍瞬態無振盪。 |
| `M-P1-02` | **P1** | `main` | 單邊斷電測試：`TX`/`RX`/`GPS_TX_B` 跨電源域倒灌電流（目標 **`≈ 0 mA`**）。 |
| `M-P3-02` | **P3** | `main` | `D2`/`D8`（`1N5819HW`）滿載 1 A 溫升與壓降（過熱則改 `SS14`/`SS24`）。 |
| `G-P1-01` | **P1** | `Ground_Terminal` | 實板核對 `SuperMini` `1..9` silkscreen；`22 dBm` 連續發射下量測 `3V3` 壓降與板載 LDO 溫度（必要時外加獨立 3.3 V / ≥500 mA）。 |

---

## 5. 建議 Bring-Up 驗證順序

1. **未上電檢查**：確認 `power` / `main` / `Cam&Mos` 各電源軌對地無短路、二極體極性（`D1/D2/D3`、`D2/D8`）與 `AOD4185` / `SN74LVC1G125` 方向正確。
2. **`power_Rev2` 獨立上電**：量測 `USB_5V` → `BQ_REGN`（typ `4.8 V`）→ `TS`（目標 `~50%` `V_REGN`）→ `5V_MAIN` / `3V3` → `5V_BACKUP` / `5V_CAM`（確認 `VINA` 僅接 `100 nF`）；執行 I²C Scan 確認 `BQ25887` 位址。
3. **`main_Rev2` 獨立上電（燒錄 `rev2_observe_only`）**：確認 `VCC_3V3` / `VCC_3V3_B` 紋波與瞬態、單邊斷電倒灌量測（`U29–U31`）、`I2C_A` (`0x69`/`0x46`/`0x68`/`0x1C`)、`I2C_EXT` (`0x20`)、`I2C_B` (`0x68`/`0x46`)、`ADC_IN` 校正、USB-C 正反插、`MAX-M10S` 10 Hz UBX 與 `LoRa` 共存。
4. **`Cam&Mos_Rev2` 帶載測試**：先接限流電源確認待機漏電與 `TRIG` 關閉時 `J3.1/J1.1 = 0 V`、`J3.2/J1.2 = GND`，再接伺服量測 `PWM` 無倒灌與峰值壓降。
5. **雙飛控 Final-Configuration Fault-Injection & HIL**：完成後始得評估 `rev2_ground_test` / `rev2_flight_live` 與飛行放行；**正式飛行前必以 NVS 或 `FLIGHT_PSK_HEX` 替換 `kBenchCommandPsk`**。

---

## 6. 電源拓樸圖（Power Topology — 依 2026-12-31 驗證網表）

### 6.1 全系統跨板電源總覽

```mermaid
flowchart LR
    BAT2S["2S Li-ion 電池組 (6.0-8.4 V)"] -->|"power:CN1"| PWR_2S["power_Rev2: M_Power (BAT_2S+)"]
    BAT1SB["1S 備援電池 (3.0-4.2 V)"] -->|"power:U10"| PWR_1SB["power_Rev2: B_Power (BAT_1S+)"]
    BAT1SC["1S 相機電池 (3.0-4.2 V)"] -->|"power:U1"| PWR_1SC["power_Rev2: CAM_Power (BAT_1S+_CAM)"]
    USBP["USB-C (power:USB1)"] -->|"F1 + U2 TVS"| PWR_USB["USB_5V"]

    PWR_USB --> PWR_2S
    PWR_USB --> PWR_1SB
    PWR_USB --> PWR_1SC

    PWR_2S -->|"power:U6 -> main:M_PWR1"| MAIN_M["main_Rev2: Main 電源域 (5V_MAIN)"]
    PWR_2S -->|"power:J_VBAT_SENSE (R26 1k) -> main:CN4"| MAIN_ADC["main_Rev2: ADC_IN (3.2667x)"]
    PWR_1SB -->|"power:U12 -> main:B_PWR1"| MAIN_B["main_Rev2: Backup 電源域 (5V_BACKUP)"]
    PWR_1SC -->|"power:U15 -> Cam_Mos:U15"| CAM_5V["Cam&Mos_Rev2: 5V_CAM"]

    REC_M["Main 回收 2S 電池"] -->|"Cam_Mos:CN1"| ARM_M["J_ARM_M (實體 Arming Key)"]
    ARM_M --> HS_M["VIN+_M -> Q1 AOD4185 -> VOUT+_M"]
    REC_B["Backup 回收 2S 電池"] -->|"Cam_Mos:CN3"| ARM_B["J_ARM_B (實體 Arming Key)"]
    ARM_B --> HS_B["VIN+_B -> Q3 AOD4185 -> VOUT+_B"]
```

### 6.2 `power_Rev2` 電源拓樸

```mermaid
flowchart LR
    USB1["USB1 (USB-C)"] --> F1["F1 1812L260/16MR (2.6 A)"]
    F1 --> U2["U2 SMBJ5.0A TVS -> GND"]
    F1 --> USB5V["USB_5V"]

    subgraph M_PWR["M_Power (2S 主電源域)"]
        direction LR
        CN1["CN1 (BAT_2S+ / 2S_MID / GND)"] --- BAT2S["BAT_2S+"]
        USB5V --> U5["U5 BQ25887RGER (PSEL=GND, TS->BQ_REGN)"]
        U5 -->|"U7 1uH + R7 33R 平衡"| BAT2S
        U5 -->|"U5.11"| REGN["BQ_REGN (~4.8 V)"]
        REGN --> R9["R9 10k / R8 10k -> TS"]
        BAT2S --> U3["U3 TPS62133RGTR + U4 2.2uH"]
        U3 --> M5V["5V_MAIN (U6 輸出)"]
        M5V --> U8["U8 SGM2212-3.3"]
        U8 --> P3V3["3V3 (供 R17/18, R27/28 上拉)"]
        BAT2S --> R26["R26 1 kOhm"] --> JVS["J_VBAT_SENSE (至 main:CN4)"]
    end

    subgraph B_PWR["B_Power (1S 備援電源域)"]
        direction LR
        USB5V --> U9["U9 MCP73831 (R10=4.7k, ~213 mA)"]
        U9 --> BAT1S["BAT_1S+ (U10)"]
        U13["U13 BQ29700 + Q1/Q2 CSD16406Q3"] --- BAT1S
        BAT1S --> U11["U11 TPS63020 + L1 1.5uH (VINA=C42 100nF)"]
        U11 --> B5V["5V_BACKUP (U12 輸出)"]
    end

    subgraph C_PWR["CAM_Power (1S 相機電源域)"]
        direction LR
        USB5V --> U17["U17 MCP73831 (R24=4.7k, ~213 mA)"]
        U17 --> BAT1SC["BAT_1S+_CAM (U1)"]
        U16["U16 BQ29700 + Q3/Q4 CSD16406Q3"] --- BAT1SC
        BAT1SC --> U14["U14 TPS63020 + L2 1.5uH (VINA=C43 100nF)"]
        U14 --> C5V["5V_CAM (U15 輸出)"]
    end
```

### 6.3 `main_Rev2` 電源拓樸

```mermaid
flowchart LR
    subgraph MAIN_DOM["Main 飛控電源域 (VCC_5V / VCC_3V3)"]
        direction LR
        MPWR["M_PWR1 (M_PWR_IN)"] --> D8["D8 1N5819HW"] --> V5M["VCC_5V (+ C5 100uF)"]
        USBM["USB1 (VBUS)"] --> D2["D2 1N5819HW"] --> V5M
        V5M --> U3["U3 SGM2212-3.3"] --> V3M["VCC_3V3"]
        V3M --> MCU_M["U1 ESP32-S3, U25 CP2102N, U23 MCP23017, U8 DS3231, U30 SN74LVC1G125"]
        V3M --> L3["L3 BLM18KG121"] --> SEN_M["SEN_3V3"]
        SEN_M --> SENS_M["U5 ICM-42688-P, U7 BMP580, U9 LIS3MDL"]
        V5M --> L5["L5 BLM18AG121"] --> U24["U24 TPS7A2033"]
        U24 --> L6["L6 BLM18AG121"] --> GVCC["GPS_VCC"]
        GVCC --> L2["L2 BLM18KG121"] --> GFILT["GPS_VDD_FILT (C63 1uF + C64 100nF)"]
        GFILT --> U4["U4 MAX-M10S-00B"]
        U10["U10 CR2032 座 (BS-0601-SK-4W)"] --> U8_BAT["U8.6 VBAT"]
        CN4["CN4 (來自 power:J_VBAT_SENSE)"] --> DIV["R13 33k / R18 15k"] --> ADC["U1.39 ADC_IN"]
    end

    subgraph BKUP_DOM["Backup 飛控電源域 (VCC_5V_B / VCC_3V3_B)"]
        direction LR
        BPWR["B_PWR1 (B_PWR_IN)"] --> D7["D7 1N5819HW"] --> V5B["VCC_5V_B"]
        USBB["USB2 (VBUS_B)"] --> D6["D6 1N5819HW"] --> V5B
        V5B --> U16["U16 SGM2212-3.3"] --> V3B["VCC_3V3_B"]
        V3B --> MCU_B["U15 ESP32-S3, U14 CP2102N, U29 & U31 SN74LVC1G125"]
        V3B --> L4["L4 BLM18KG121"] --> SEN_B["SEN_3V3_B"]
        SEN_B --> SENS_B["U18 ICM-42688-P, U22 BMP580"]
    end
```

### 6.4 `Cam&Mos_Rev2` 電源拓樸

```mermaid
flowchart LR
    subgraph CAM_M["Main 回收支路 (High-Side)"]
        direction LR
        CN1["CN1 (XT30)"] -->|"VIN_RAW_M"| JARMM["J_ARM_M (XT30 實體斷開)"]
        JARMM -->|"VIN+_M"| Q1["Q1 AOD4185 (P-MOS, Q5 L8050 驅動)"]
        Q1 -->|"VOUT+_M"| J3["J3.1 MR30 (負載+)"]
        J3 --- D1["D1 B340A-13-F 續流 -> GND"]
        Q1 --> LED1["R1 1.8k + LED1 -> GND"]
    end

    subgraph CAM_B["Backup 回收支路 (High-Side)"]
        direction LR
        CN3["CN3 (XT30)"] -->|"VIN_RAW_B"| JARMB["J_ARM_B (XT30 實體斷開)"]
        JARMB -->|"VIN+_B"| Q3["Q3 AOD4185 (P-MOS, Q6 L8050 驅動)"]
        Q3 -->|"VOUT+_B"| J1["J1.1 MR30 (負載+)"]
        J1 --- D2["D2 B340A-13-F 續流 -> GND"]
        Q3 --> LED2["R4 1.8k + LED2 -> GND"]
    end

    subgraph CAM_V["相機 5 V 域"]
        direction LR
        U15["U15 (5V_CAM 輸入)"] --> D3["D3 SMBJ5.0A TVS -> GND"]
        U15 --> ESPCAM["U1 & U2 (ESP32-CAM x2)"]
    end
```

### 6.5 `Ground_Terminal_Rev2` 電源拓樸

```mermaid
flowchart LR
    SM["U1 ESP32-S3 SuperMini (USB 供電)"] -->|"3V3 腳"| V3G["VCC_3V3 (+ C1 10uF, C2 1uF, C3 100nF, C4 10nF, C5 100uF)"]
    V3G --> U2G["U2 E22-900M22S (LoRa 22 dBm)"]
```
