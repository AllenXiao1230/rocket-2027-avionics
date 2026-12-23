# Recovery Channel 選型矩陣

此文件是 Q67 的受版本控制候選比較正本。每一個候選都必須以完整的 Recovery Channel 路徑評估，而非單獨評估 actuator、driver、energy source 或 release mechanism。Drogue 與 Main channel 必須各自保有候選列、recovery energy、driver／inhibit path 與證據；共通技術不自動共享 qualification。

## 目前狀態

- Q67：`評估中`（父倉庫已選定候選機構，尚未完成電氣保護整合、HIL 與放行門檻）
- 選定 Flight-Ready Recovery Path：`TBD`（尚未通過 HIL 與最終構型 fault injection）
- 本文件中的任何候選在完成所有資格門檻前都不是 flight-ready，也不授權未經保護與審查的 powered command 或實體飛行部署。

## 比較準則

| 準則 | 每個候選所需證據 | 結論 |
| --- | --- | --- |
| Competition Recovery Safety State 相容性 | 選定 device class 的正式要求與符合性分析 | TBD |
| 可觀測的安全／啟動狀態 | 箭外狀態確認方式與代表性驗證計畫 | TBD |
| Recovery Channel 完整路徑 | actuator、driver、energy source、release mechanism 的受控構型描述 | TBD |
| Channel 獨立性 | 與另一 channel 分離的 recovery energy、driver／inhibit path 與 qualification evidence | TBD |
| 代表性電氣回授／continuity | 可量測回授邊界與驗證計畫 | TBD |
| HIL 可行性 | 代表性測試構型與安全驗證計畫 | TBD |
| 最終構型 fault injection | 受控注入範圍與所需證據計畫 | TBD |
| Flight Configuration Release Gate 影響 | 必要 LRR、競賽、RF／EMI 與整合證據 | TBD |

## 候選紀錄

新候選至少須包含完整 Recovery Channel 路徑、權威規格／安全資料與所有缺口的 `TBD`；登錄本身不授權連接或啟用硬體。候選可標為「評估中」，但每個缺少的構型、證據或準則結果都必須明示 `TBD`。完成初步比較、安全審查與代表性受 inhibit 測試構型定義後，可標為「HIL 入場候選」並進入受控 HIL；此狀態不是 Q67 最終選定，也不代表 flight-ready。Competition Recovery Safety State 或 HIL 可行性出現關鍵不符合時，必須標示「淘汰」並記錄原因與證據；淘汰紀錄不可覆寫，重新設計必須使用新的 Candidate ID。跨 channel 的結果只能列為背景引用，不能取代該 channel 自己的量測與 qualification evidence。只有所有適用準則完成後，才可提出「已選定」；此狀態仍不代表 flight-ready。

| Channel | Candidate ID | 完整 Recovery Channel 路徑 | 權威規格／安全資料 | 本 channel 證據引用 | 背景引用（非資格） | 準則結果 | 淘汰原因／證據 | 狀態 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Drogue | `DRG-CO2-DS3218-01` | 1.10 m 阻力傘；`DSSERVO DS3218MG 270°` × 2 + 40T:40T (`KHK DS1-40`) CO₂ 釋放機構（單段 0.48 s／兩段 0.96 s，飛行前移除插銷）；2S→≤6.8 V 降壓（≥2.2 A/顆）與堵轉逾時保護 `TBD` | 附件 03 §4.6 / §4.6.8（機械裝置＋壓力容器雙重規範）；ADR-0026 | `TBD`（待 HIL 與電氣實測） | `TBD` | 評估中（缺降壓／逾時切斷／inhibit 映射／HIL） | 無 | 評估中 |
| Main | `MAIN-FUSE-DUAL-01` | 300 m AGL 主傘；兩套獨立電熱熔斷器觸發系統（一繩兩系統、各自氣壓計／電池；雙氣壓計皆失效才啟動 125 s 計時備援） | 附件 03 §4.2.2 / §4.6.1（隊內先判非儲能、無插銷，待大會審查）；ADR-0026 | `TBD`（待 HIL 與雙板互知失效方案） | `TBD` | 評估中（缺雙氣壓計失效互知設計與大會確認） | 無 | 評估中 |

## HIL 進場門檻

每個 channel 必須先有「HIL 入場候選」、完成安全審查，並定義具獨立 recovery energy、driver／inhibit path 的代表性受 inhibit 測試構型，才可進入受控 HIL。此門檻不等同 Q67 最終選定或 flight-ready，亦不取代 Competition Recovery Safety State 或 Flight Configuration Release Gate。

## HIL 紀錄

每次 HIL 都必須建立具唯一 HIL Session ID 的受版本控制紀錄；成功與失敗均不可省略，既有紀錄不可覆寫。HIL 計畫須預先指定 Independent Evidence Review 的審查者或合格替代角色；若沒有合格審查者，資料可保存但不得 Qualified 或供 release 使用。`COMMAND_EXECUTED` 與 `PHYSICAL_DEPLOYMENT_CONFIRMED` 必須分別記錄，任一缺失或矛盾都使紀錄不完整且不得通過。只有兩項結果均獨立確認、完整證據與安全審查閉合、航電與回收安全兩個範圍分別簽核，且無 Competition Recovery Safety State 或 HIL feasibility 關鍵失敗時，才可標為 HIL 通過；這不等同 flight-ready。已通過紀錄若發現證據缺失或矛盾，狀態固定為 `REVOKED／DISPUTED`，必須立即撤銷通過並暫停依賴它的 gate 或 qualification 使用，原紀錄保留且不可覆寫，且沒有時間或發射日自動解除。狀態流不可跳過：`REVOKED／DISPUTED → Qualification Evidence Impact Assessment → Requalification → Qualified`。恢復 qualification 必須由受影響領域 evidence owner 與 Release Gate Coordinator 先完成 Assessment；同一人兼任時保留分別角色紀錄，審查自己產生的測試證據須由非產生者的合格角色進行 Independent Evidence Review，再以新的 HIL Session ID 重新測試、審查與雙簽。影響範圍未明時維持 `REVOKED／DISPUTED`，不得放行或使用該證據。後續測試不得自動重送命令。實際 HIL 組裝件更換時，即使完整路徑未變更，也須重新取證；此時 Candidate ID 可保留，但既有 Flight Configuration Release Record 必須重新驗證。路徑未變更時，非關鍵失敗使候選回到「評估中」並只重跑受影響 gate；若修正改變完整 Recovery Channel 路徑，必須使用新 Candidate ID 並重跑受影響 gate。

| HIL Session ID | Candidate ID | Channel | 實際 HIL 組裝件身分 | 測試構型 | 安全審查引用 | `COMMAND_EXECUTED` | `PHYSICAL_DEPLOYMENT_CONFIRMED` | 航電簽核 | 回收安全簽核 | HIL 結論 | 紀錄狀態 | 完整證據引用 | 失敗分類／後續狀態 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` | `TBD` |

## 選定條件

只有當一個候選完成所有適用準則、能形成 Flight-Ready Recovery Path，並通過 Flight Configuration Release Gate，才可將 Q67 由 `TBD` 變更為已選定。供應商可得性或成本不得單獨決定選型。
