# Rocket 2027 — 航電、韌體與地面站

Rev2 主備飛控的阻力傘判定與回歸測試見 [ADR-0078](docs/adr/0078-independent-local-drogue-requests.md)。硬體預設維持 ObserveOnly。

2027 台灣盃火箭競賽（Student 3K 組）之航電系統、飛行電腦韌體、地面接收器、相機端點、地面站軟體與通訊協定倉庫。

> **重要聲明**：本倉庫同時包含「現行軟體基線」、「已匯出硬體設計」與「2027 雙飛控目標架構規範」。**編譯通過、單元測試通過、CAD／BOM 產出或 ADR 文件，皆不等於飛行資格、實測驗證或發射許可。**

---

## 現況總覽

| 層級 | 狀態 | 目前實際內容 |
| --- | --- | --- |
| **軟體實作（`code/`）** | Phase 1–4 實作完成 | **Rev2 雙飛控 v3 全系統**：`flight_core`、`main_flight_computer`（U1）、`backup_flight_computer`（U15）、**Telemetry v3**（104 B、5 Hz、內嵌 16 B 對稱 Peer Summary）＋ **Command v3**（Challenge-Response / HMAC-SHA256 `MAC64` / Dual Acceptance）、`ground_receiver`（`921.5 MHz / 500 kHz / SF8` fail-closed 閘控半雙工）、PyQt5 雙機地面站、`camera`（SD MJPEG-AVI + `GPIO13` 事件同步脈衝）與完全隔離零 RF 之 POF `payload`（50 Hz / 4 kHz + 32 KB 預觸發 + CRC-32）。保留舊版 `flight_computer/` 與 Telemetry v2 供歷史相容／回歸。 |
| **硬體資料（`PCB/`、`BOM/`、`Rocket_gerber/`）** | 原理圖第三輪已同步；Power PCB 尚待修 DRC | 原版三塊板（`main` 4L、`power` 2L、`Cam&Mos` 2L）於 2026-10-06 匯出製造檔；`PCB/rocket_main_smd.eprj2` 保持原狀未動。`PCB/rocket_main_smd_Rev2.eprj2` 已於 2026-12-30 完成 4 塊板 P0 4 項與可落地 P1/P2 原理圖修正，並歸檔 33 份原廠 PDF 至 `PCB/datasheet/`；2026-12-31 已同步 Power PCB（102 件 / 60 網，DRC 尚有 64 筆間距與 73 筆連接性錯誤），並完成第三輪 `main`（215 件 / 145 網）與 `Cam&Mos`（36 件 / 24 網、A2 圖框與限制註記）原理圖修正同步（未更新 PCB）。交接細節見 [`docs/hardware/REV2_HARDWARE_HANDOFF.md`](docs/hardware/REV2_HARDWARE_HANDOFF.md)。 |
| **目標架構（`CONTEXT.md`、`docs/adr/`）** | 規範中 | 雙獨立飛控 Fault Domain（Main／Backup）、各自獨立 2S 18650 電源域與回收支路、雙接點 Keyed Safe/Arm、硬體 Authority Latch、共享 GNSS 鎖定、隔離任務酬載與官方 GPS 追蹤器共存邊界（ADR-0001～0078，其中 0051 已由 0057 取代）。現行 `main_Rev2` 單板雙 MCU 與 ADR-0025 分板差異列於 [`docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md`](docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md) §10。 |

---

## 目錄結構

```text
rocket-2027-avionics/
├── AGENTS.md                       # 倉庫協作規則（domain docs、issue tracker、triage labels）
├── CONTEXT.md                      # 雙飛控航電領域詞彙表
├── Document/                       # 2027 競賽官方文件、系統規格書、需求矩陣、LRR 台帳、MDR 大綱
├── docs/
│   ├── adr/                        # 架構決策紀錄（0001–0078）
│   ├── hardware/                   # Rev2 IC 設計總典、原理圖審查與硬體交接文件
│   ├── site/                       # 隊內工程手冊網站（五組資料在 site/data/，改法見 site/README.md）
│   ├── research/                   # RF 頻段比較、ESP-NOW 共存、ICM42688+LIS3MDL AHRS 研究
│   ├── agents/                     # Agent 工作規範設定
│   ├── ATTITUDE_ESTIMATION_PLAN.md # 九軸姿態解算 V1 規劃草案
│   ├── FIRMWARE_V3_ARCHITECTURE_PLAN.md # Rev2 / Telemetry v3 新韌體架構與分期規劃
│   └── recovery-channel-selection-matrix.md  # 回收通道選型與 HIL 資格矩陣
├── PCB/                            # EasyEDA 專案檔（原版 + Rev2）、備份與歷史 Gerber
├── BOM/                            # 各板物料表（2026-10-05）
├── website/                        # RAPTOR 對外官網（純靜態；與 docs/site 的隊內工程手冊分開）
├── Rocket_gerber/                  # 三塊板製造檔（main / power / Cam&Mos，2026-10-06）
└── code/                           # 可建置之韌體、地面站、共用協定與測試
    ├── firmware/
    │   ├── flight_core/            # 硬體無關 C++17 雙機飛行核心庫 + Unity native 測試
    │   ├── main_flight_computer/   # Main (U1) ESP32-S3-N16R2 韌體（三級安全隔離）
    │   ├── backup_flight_computer/ # Backup (U15) ESP32-S3-N16R2 韌體（交叉 Peer UART + 唯讀 GNSS）
    │   ├── ground_receiver/        # LoRa 半雙工閘控收發器（v3/v2 + Ground_Terminal_Rev2）
    │   ├── camera/                 # OV5640 / ESP32-CAM 自動分段錄影 + GPIO13 事件同步
    │   ├── payload/                # 獨立隔離零 RF POF 尾翼振動酬載韌體與解碼工具
    │   └── flight_computer/        # 舊版單飛控基線（保留供 v2 回歸門檻，待確認後封存）
    ├── apps/ground_station/        # PyQt5 雙機 v3 地面站、授權控制台與測試
    ├── protocol/                   # Telemetry v2/v3 & Command v3 JSON schema、產生器與函式庫
    ├── diagnostics/                # 診斷韌體與主機工具（不可被 production 依賴）
    ├── data/                       # 受控樣本與歷史紀錄
    ├── docs/                       # 軟體架構、安全契約與軟硬體規劃
    └── archive/                    # 歷史原型與已隔離之不安全程式碼（禁止部署）
```

---

## 快速驗證與建置

以下指令請在 **`code/` 目錄**執行（完整燒錄與環境說明見 [`code/README.md`](code/README.md)）：

```bash
cd code

# 1. 協定 schema drift gate 與測試（v2 / v3 / command_v3）
python3 protocol/tools/generate_protocol.py --check
python3 protocol/tools/check_schema.py
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=protocol/python \
  python3 -m unittest discover -s protocol/tests -q

# 2. 地面站與 POF 酬載解碼器單元測試
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=apps/ground_station:protocol/python \
  python3 -m unittest discover -s apps/ground_station/tests -q
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s firmware/payload/tests -q

# 3. 核心與舊版 native 測試
pio test -d firmware/flight_core -e native -e native_ground_test -e native_flight_live
pio test -d firmware/payload -e native
pio test -d firmware/flight_computer -e native

# 4. 全部 12 個 Rev2 / 既有韌體目標編譯
pio run -d firmware/main_flight_computer -e rev2_observe_only -e rev2_ground_test -e rev2_flight_live
pio run -d firmware/backup_flight_computer -e rev2_observe_only -e rev2_ground_test -e rev2_flight_live
pio run -d firmware/ground_receiver -e esp32-s3-ground-receiver-uart0 -e esp32-s3-ground-receiver-usb-cdc -e ground_terminal_rev2
pio run -d firmware/camera -e esp32cam_ov5640
pio run -d firmware/payload -e payload_ads7253 -e payload_bench_internal_adc
```

> 燒錄前請務必先以 `pio device list` 確認實際 serial port；`flight_computer` 與 `ground_receiver` 的遙測串流為 binary-only，請使用 Ground Station 或 typed tool 驗證。

---

## 安全邊界（現行 `code/`）

- **編譯期三級安全隔離（雙飛控 Rev2）**：`main_flight_computer` 與 `backup_flight_computer` 預設建置目標皆為 `rev2_observe_only`（`BUILD_SAFETY_OBSERVE_ONLY`，編譯期移除所有致動與 LEDC 輸出程式碼）；`rev2_flight_live` 僅得於硬體修復、台架連續測試與雙通道 HIL 雙簽後使用。
- **舊版 ObserveOnly 飛控**：`firmware/flight_computer/` 之 `kInhibitObserveOnlyBuild` 永遠啟用且不可於執行期解除；`GPIO 16 / 5 / 6` 維持 inactive。
- **Fail-Closed 地面接收器與鏈路權限**：`ground_receiver` 預設為純下行 RX，僅於最近 `2000 ms` 內收到合法發射架 v3 幀（`TEST`/`SAFE`/`READY`）時才放行 Command v3 上行；Ground Station 預設 `LORA_GROUND_RECEIVER`（downlink-only），`GNSS_CONFIG_WRITE` 嚴限實體 USB 直連且 `SAFE` 插銷插入，ESP-NOW 在 `ARMED` 期間保留診斷與已驗簽的 DISARM，確認升空後關閉。
- **隔離零 RF POF 酬載**：`firmware/payload/` 不引入 Wi-Fi/BLE 標頭並於開機呼叫 `btStop()`，與航電零電源線／零資料線連接。
- **不安全原型隔離**：舊版 `fuse_cutter` 隔離於 `code/archive/unsafe_actuation/`，禁止加入 workspace、build 或部署至已接能源的硬體。
- **公開倉庫守則**：請勿將個人身分證明、聯絡方式、金鑰或敏感財務文件提交至本倉庫。

---

## 重要文件索引

| 文件 | 用途 |
| --- | --- |
| [`Document/2027台灣盃火箭競賽_系統規格書.md`](Document/2027%E5%8F%B0%E7%81%A3%E7%9B%83%E7%81%AB%E7%AE%AD%E7%AB%B6%E8%B3%BD_%E7%B3%BB%E7%B5%B1%E8%A6%8F%E6%A0%BC%E6%9B%B8.md) | 整合競賽基線、硬體 BOM、軟體／協定、RF 共存與世代差異總表 |
| [`Document/2027台灣盃火箭競賽_Student3K需求矩陣.md`](Document/2027%E5%8F%B0%E7%81%A3%E7%9B%83%E7%81%AB%E7%AE%AD%E7%AB%B6%E8%B3%BD_Student3K%E9%9C%80%E6%B1%82%E7%9F%A9%E9%99%A3.md) | 可追溯之 Student 3K 工程需求與放行條件 |
| [`Document/2027台灣盃火箭競賽_發射許可工程檢查台帳.md`](Document/2027%E5%8F%B0%E7%81%A3%E7%9B%83%E7%81%AB%E7%AE%AD%E7%AB%B6%E8%B3%BD_%E7%99%BC%E5%B0%84%E8%A8%B1%E5%8F%AF%E5%B7%A5%E7%A8%8B%E6%AA%A2%E6%9F%A5%E5%8F%B0%E5%B8%B3.md) | 附件 08 發射許可審查 25 項工程檢查與停止條件 |
| [`CONTEXT.md`](CONTEXT.md) / [`docs/adr/`](docs/adr/) | 領域詞彙表與 77 份架構決策紀錄 |
| [`docs/ATTITUDE_ESTIMATION_PLAN.md`](docs/ATTITUDE_ESTIMATION_PLAN.md) | ICM-42688-P + LIS3MDLTR 九軸姿態解算 V1 規劃 |
| [`docs/hardware/REV2_HARDWARE_HANDOFF.md`](docs/hardware/REV2_HARDWARE_HANDOFF.md) | Rev2 原理圖修正後之 PCB 更新/拉線指南、BOM 差異表、未閉合風險與 Bring-Up 順序 |
| [`docs/hardware/REV2_SCHEMATIC_REVIEW.md`](docs/hardware/REV2_SCHEMATIC_REVIEW.md) | Rev2 四塊板原理圖審查報告、Power Tree、I²C 位址表與 P0–P3 修正狀態 |
| [`docs/hardware/IC_DESIGN_REFERENCE.md`](docs/hardware/IC_DESIGN_REFERENCE.md) | Rev2 全部核心 IC / 功率 / 保護元件官方 Datasheet 規則與公式總典 |
| [`docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md`](docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md) | Rev2 雙飛控、Telemetry/Command v3、相機與 POF 酬載全系統架構與分期規劃 |
| [`docs/recovery-channel-selection-matrix.md`](docs/recovery-channel-selection-matrix.md) | Drogue / Main 回收通道選型與 HIL 資格紀錄 |
| [`docs/research/rf-frequency-comparison.md`](docs/research/rf-frequency-comparison.md) | 台灣 NCC LP0002 與 RF 頻段比較研究 |
| [`code/docs/ARCHITECTURE.md`](code/docs/ARCHITECTURE.md) / [`code/docs/SAFETY.md`](code/docs/SAFETY.md) | 軟體依賴規則與 ObserveOnly 安全契約 |

---

## 目前尚未完成事項（追蹤中）

完整細節與討論請見 [GitHub Issues](https://github.com/AllenXiao1230/rocket-2027-avionics/issues)：

| Issue | 主題 |
| :---: | --- |
| [#1](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/1) | PCB 分板架構與 ADR-0025（雙飛控分板）、ADR-0021（920–925 MHz）不一致，待確認送廠板型 |
| [#2](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/2) | 回收候選機構已同步至 ADR-0026 與選型矩陣，仍待補齊 2S 降壓、堵轉逾時保護、通道對映與 HIL |
| [#3](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/3) | ADR-0022 已同步 2027 規則與 TASA 2026-12-14 時程更新（待審查關閉） |
| [#4](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/4) | `code/` 仍為單飛控／433 MHz／Telemetry v2，與 ADR-0002、0003、0005、0021 不一致 |
| [#5](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/5) | 補齊 LoRa 設計：Main 參數、v3 幀長與速率、Backup RF 選型、天線與落海回傳 |
| [#6](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/6) | 定義 `ARMED` 後取消發射回到 `SAFE` 的操作流程與安全條件 |
| [#7](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/7) | 主傘 `300 m`／`125 s`（僅高度無效時）／起飛 `100 ms` 與文件 D 段已同步；仍待阻力傘高度門檻、fallback 順序、遙測速率（≥ 3 Hz）與感測器定案 |

其他主要工程缺口（軟體 Phase 1–4 已完成，待硬體上板與 HIL）：
- **硬體／Bring-Up**（完整清單見 [`docs/hardware/REV2_HARDWARE_HANDOFF.md`](docs/hardware/REV2_HARDWARE_HANDOFF.md)）：先處理 Power 的布局與布線錯誤，另對 main、Cam&Mos、Ground Terminal 執行「從原理圖更新 PCB」。四板均須重拉異動網路（含 `U5.1 → SEN_3V3`、`BQ_REGN`、High-Side `Cam&Mos`、`C5→VCC_5V`、`SN74LVC1G125` 隔離與 `USBLC6-2SC6`）；第二輪已補 `Cam&Mos:J_ARM_M/B` 實體 Arming Key、`main:R84` 下拉、`power:J_VBAT_SENSE/R26/R27/R28/TP_PG/TP_INT`（Rev2 不跨板 `BQ25887` I²C）；首次上電確認 `J_VBAT_SENSE→CN4` 分壓（`3.2667×`）與 `I2C_A` 掃描（`0x69` vs `0x68`）、跨電源域單邊斷電倒灌電流（`≈0 mA`）、`U4` UBX 10 Hz 雙機同步接收、`Ground_Terminal_Rev2` `p1..p9` silkscreen 與板載 LDO 散熱、`rocket_payload` 最終腳位凍結與飛行用正式 PSK 金鑰替換。
- **實測驗證**：PCB 功耗與續航（官方 ≥ 1.5 h／隊內目標 ≥ 5 h）實測、雙飛控故障注入（Final-Configuration Fault-Injection Evidence）、RF 實距（≥ 4 km）與公版 GPS 追蹤器（923.75–924 MHz）共存測試。
- **後續架構演進**：現行 `main_Rev2` 單板雙 MCU 構型與 ADR-0025 分板／ADR-0010 硬體 Authority Latch 差異追蹤（已開立 [#29](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/29) 待 `@Jack6Zheng` 回覆），以及舊版 `firmware/flight_computer/` 封存時機確認。

---

## 2027 競賽關鍵時程（參考）

| 日期 | 節點 | 備註 |
| --- | --- | --- |
| 2027-01-21 – 01-31 | PDR 報告收件 | 上限 40 頁 |
| 2027-03-01 | 公布複審入圍／成員凍結 | 同日起至 03-08 繳報名費 |
| 2027-04-17 – 05-05 | CDR 報告收件 | 上限 60 頁 |
| 2027-05-09（暫定） | 3K 實體審查與安全集訓 | 含初級火箭發射執照測驗 |
| 2027-06-14 – 06-30 | FRR 報告收件 | 本文上限 20 頁差異報告 + ≤ 5 分鐘影片 |
| 2027-07-23 – 07-25（暫定） | 決賽 | 備援日一暫定 2027-07-30 – 08-01 |

> 時程仍以國家太空中心（TASA）最新官方公告為準。

---

## 協作與開發規則

- 修改本倉庫前請先閱讀 [`AGENTS.md`](AGENTS.md) 與 [`code/AGENTS.md`](code/AGENTS.md)。
- 領域概念用語請統一使用 [`CONTEXT.md`](CONTEXT.md)；若變更與既有 ADR 衝突，請於 PR／Issue 中明確標記並討論。
- 本倉庫作為父專案 submodule 引用時，請在本倉庫完成測試與 `push` 後，再於父倉庫更新 submodule 指標。
