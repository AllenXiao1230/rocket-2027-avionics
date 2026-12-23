# Rocket 2027 — 航電、韌體與地面站

2027 台灣盃火箭競賽（Student 3K 組）之航電系統、飛行電腦韌體、地面接收器、相機端點、地面站軟體與通訊協定倉庫。

> **重要聲明**：本倉庫同時包含「現行軟體基線」、「已匯出硬體設計」與「2027 雙飛控目標架構規範」。**編譯通過、單元測試通過、CAD／BOM 產出或 ADR 文件，皆不等於飛行資格、實測驗證或發射許可。**

---

## 現況總覽

| 層級 | 狀態 | 目前實際內容 |
| --- | --- | --- |
| **軟體實作（`code/`）** | 現行基線 | 單飛控 ESP32-S3（**ObserveOnly**）、**Telemetry v2**（64 bytes、`A5 5A`、CRC-16）、LoRa **433 MHz**、PyQt 地面站、OV5640 相機 UART 端點。`generate_protocol.py --check` 與 `check_schema.py` 目前皆通過。 |
| **硬體資料（`PCB/`、`BOM/`、`Rocket_gerber/`）** | 已匯出（待複核） | 三塊板（`main` 4 層板、`power` 2 層板、`Cam&Mos` 2 層板）於 2026-10-06 匯出 Gerber／BOM／Pick & Place；`PCB/rocket_main_smd.eprj2` 於 2026-12-16 更新，另有 2026-12-21 的 `PCB/rocket_release.zip`。 |
| **目標架構（`CONTEXT.md`、`docs/adr/`）** | 規範中 | 雙獨立飛控 Fault Domain（Main／Backup）、各自獨立 2S 18650 電源域與回收支路、**Telemetry v3**、雙接點 Keyed Safe/Arm、硬體 Authority Latch、共享 GNSS 鎖定、隔離任務酬載與官方 GPS 追蹤器共存邊界（ADR-0001～0077，其中 0051 已由 0057 取代）。 |

---

## 目錄結構

```text
rocket-2027-avionics/
├── AGENTS.md                       # 倉庫協作規則（domain docs、issue tracker、triage labels）
├── CONTEXT.md                      # 雙飛控航電領域詞彙表
├── Document/                       # 2027 競賽官方文件、系統規格書、需求矩陣、LRR 台帳、MDR 大綱
├── docs/
│   ├── adr/                        # 架構決策紀錄（0001–0077）
│   ├── research/                   # RF 頻段比較、ESP-NOW 共存、ICM42688+LIS3MDL AHRS 研究
│   ├── agents/                     # Agent 工作規範設定
│   ├── ATTITUDE_ESTIMATION_PLAN.md # 九軸姿態解算 V1 規劃草案
│   └── recovery-channel-selection-matrix.md  # 回收通道選型與 HIL 資格矩陣
├── PCB/                            # EasyEDA 專案檔（.eprj2）、備份與歷史 Gerber
├── BOM/                            # 各板物料表（2026-10-05）
├── Rocket_gerber/                  # 三塊板製造檔（main / power / Cam&Mos，2026-10-06）
└── code/                           # 可建置之韌體、地面站、共用協定與測試（源自 Rocket 2026）
    ├── firmware/
    │   ├── flight_computer/        # ESP32-S3 飛行電腦韌體（ObserveOnly + native 測試）
    │   ├── ground_receiver/        # ESP32-S3 LoRa 純下行接收器（uart0 / usb-cdc）
    │   └── camera/                 # OV5640 / ESP32-CAM UART 端點（921600 baud）
    ├── apps/ground_station/        # PyQt5 地面站應用程式與測試
    ├── protocol/                   # Telemetry v2 JSON schema、產生器、C++/Python 函式庫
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

# 1. 協定 schema drift gate 與測試
python3 protocol/tools/generate_protocol.py --check
python3 protocol/tools/check_schema.py
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=protocol/python \
  python3 -m unittest discover -s protocol/tests -q

# 2. 地面站單元測試
PYTHONDONTWRITEBYTECODE=1 PYTHONPATH=apps/ground_station:protocol/python \
  python3 -m unittest discover -s apps/ground_station/tests -q

# 3. 飛行電腦 native 測試與三組韌體編譯
pio test -d firmware/flight_computer -e native
pio run -d firmware/flight_computer -e esp32-s3-devkitc-1-n16r8
pio run -d firmware/ground_receiver -e esp32-s3-ground-receiver-uart0
pio run -d firmware/ground_receiver -e esp32-s3-ground-receiver-usb-cdc
pio run -d firmware/camera
```

> 燒錄前請務必先以 `pio device list` 確認實際 serial port；`flight_computer` 與 `ground_receiver` 的遙測串流為 binary-only，請使用 Ground Station 或 typed tool 驗證。

---

## 安全邊界（現行 `code/`）

- **ObserveOnly 飛控**：`kInhibitObserveOnlyBuild` 永遠啟用且不可於執行期解除；`GPIO 16 / 5 / 6` 在 boot、reset 與 loop 期間維持 inactive，不會驅動伺服、相機觸發或任何火工輸出。
- **純下行接收器**：`ground_receiver` 不轉送任何上行指令；Ground Station 對未知或 receiver 連線 fail closed 為 downlink-only，僅明確選擇 direct flight UART 時允許 RTC sync，flight-state upload 維持停用。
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

其他主要工程缺口：
- **實測驗證**：三塊 PCB 功耗與續航（官方 ≥ 1.5 h／隊內目標 ≥ 5 h）實測、雙飛控故障注入（Final-Configuration Fault-Injection Evidence）、RF 實距（≥ 4 km）與公版 GPS 追蹤器（923.75–924 MHz）共存測試。
- **軟體演進**：阻力傘高度門檻（`drogue_min_relative_altitude_m`）與 fallback 順序定案、相機端點錄影存卡功能、Telemetry v3 schema 與雙 Deployable Flight Target 拆分、`AttitudeEstimator` 修正（含 gyro propagation 與磁力計融合）。
- **硬體／驅動對齊**：確認 `BMP580`／`BMP3XX`、`ADXL375`／`ICM-42688-P` 與 `SHT31`／落水偵測之最終取捨；將 RF 模組與驅動從 `E22-400M30S`（SX127x）遷移至合規頻段。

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
