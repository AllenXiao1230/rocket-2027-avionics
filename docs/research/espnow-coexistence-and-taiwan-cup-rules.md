# ESP-NOW／SX1280 共存與 2027 台灣盃火箭競賽規範查核

查核日：2026-09-15。範圍為機上 ESP32-S3 的 ESP-NOW 與獨立 2.4 GHz radio，以及本專案新導入的 **2027 台灣盃火箭競賽 Version 1 官方文件**。本文不是 NCC 型式認證、飛行許可、射場核准或射程保證。

> **2027 設計基線**：`Document/官方文檔` 中的 2026-09-14 Version 1 競賽規則、火箭設計規範、發射許可審查表與 3K 公版 GPS 追蹤器資料，取代此前僅能使用的 2026 規劃基線。主辦方最晚可在決賽前一個月以公告調整規則與設計規範，因此 Flight Configuration Release Gate 前仍須核對最新版本。

## 結論

ESP-NOW 與 SX1280 同時運作仍有同一 2.4 GHz fault domain 的干擾風險，不能視為獨立備援。2027 規則要求本隊 RF 遵循 NCC 對應規範，並在決賽前完成不同頻道通訊測試。

更直接的 2027 約束是 Student 3K 的公版 GPS 追蹤器：其官方資料列出 LoRa 923.75–924 MHz、中心 923.875 MHz，且 LRR 要求現場展示位置回傳。既有 Main 920–925 MHz E22 candidate 覆蓋這個範圍，因此 Main 與 Backup 的最終頻點、調變、功率、天線與 airtime 都必須維持 TBD，直到完成主辦條件、NCC 適用性及最終構型共存測試。

公版 GPS 追蹤器是競賽強制定位系統，與 Additional Mission Payload 不同。Additional Mission Payload 仍維持飛行中無 RF、Payload-Out-of-Band 與不干預飛安的既定邊界；追蹤器不能變成 v3、Recovery Authority 或 recovery path 的控制依賴。

## 1. 2027 官方原始資料可驗證的無線與航電事實

| 原始資料 | 可驗證事實 | 對本隊設計的含義 |
| --- | --- | --- |
| 附件 03，4.1.4 | 使用業餘頻帶時須符合 NCC 業餘無線電規範及在設計審查提出對應執照；使用免執照物聯網頻帶時須符合 NCC 頻率分配與低功率射頻器材規範。 | 不以競賽參賽資格取代 NCC 判定。每條本隊 RF path 都需有適用規範與必要資格的證據。 |
| 附件 03，4.1.4.3 | 火箭航電無線系統必須在決賽前完成不同頻道通訊測試。 | Main、Backup、Official GPS Tracker 與任何 maintenance radio 必須有受控 frequency plan 與 final-configuration coexistence evidence。 |
| 附件 03，4.1.1–4.1.3 | 航電須證明設計功能、考慮衝擊／震動／感測器誤差，並為回收提供額外獨立或冗餘的啟動開關、感測器、電源或釋放裝置。 | 雙 Flight Computer 架構可保留，但必須以最終構型的環境、隔離與回收證據驗收。 |
| 附件 03，4.6 | recovery energy device 安全狀態需要至少兩個獨立事件；啟動僅可在火箭就位並遵照許可審查指示，且必須可從箭外確認。 | 既有 Arming Interlock 必須以選定的實體 actuator／energy device 符合 Competition Recovery Safety State；generic driver 不能單獨宣稱合規。 |
| 附件 03，4.7 | 電池需可支援火箭系統正常運作至少 1.5 小時，並固定以避免加速度或震動造成瞬斷。 | Main、Backup、tracker 與 Additional Mission Payload 的各自電源均需在最終構型取得續航與固定證據。 |
| 附件 03，5.1 與附件 08，B26 | Student 3K 必須使用公版 GPS 追蹤器，並在 LRR 現場展示正常位置回傳。 | 官方 tracker 是獨立的 launch-permit evidence item，不能以 Main／Backup shared GNSS 或任務酬載資料替代。 |
| 附件十八，公版 GPS 追蹤器資料 | tracker 的 LoRa 範圍為 923.75–924 MHz，中心 923.875 MHz。 | 920–925 MHz Main candidate 有明確頻段重疊，不能在未量測前凍結。 |
| 附件 08，B30 | 上架時航電必須上電正常，且儲能裝置已進入啟動狀態。 | 航電安全狀態與外部可確認方式需納入上架備便的可執行程序與證據。 |

## 2. ESP-NOW／2.4 GHz 共存邊界

ESP-NOW 是 ESP32-S3 的 2.4 GHz Wi-Fi vendor-specific action-frame 通訊；SX1280 是 2400–2500 MHz transceiver。因此兩者同時收／發時仍共享 common-band fault domain。不同 RF IC 不構成頻率隔離。[Espressif ESP-IDF：ESP32-S3 ESP-NOW](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_now.html)，[Semtech SX1280 product page](https://www.semtech.com/products/wireless-rf/lora-connect/sx1280)

ESP-NOW MAC 層送達成功不保證應用層收達；需要的可靠性必須另以 sequence、ack、timeout、retry 與應用層統計驗證。Semtech 也指出 SX1280 對 Wi-Fi 的抗擾會隨 SF、頻寬、Wi-Fi 波形與頻率偏移改變。[Espressif ESP-NOW reliability note](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_now.html)，[Semtech FAQ：SX1280 Wi-Fi immunity](https://www.semtech.com/design-support/faq/P60)

本文原先假設 ESP-NOW 在 `ARMED` 前關閉。依 [ADR-0078](../adr/0078-independent-local-drogue-requests.md)，Rev2 在 `ARMED` 期間保留診斷及已驗簽的 DISARM，確認升空後請求關閉。共存測試須涵蓋這段時間。ARM、回收命令與 GNSS 設定仍禁止使用此鏈路。

## 3. 最終 RF coexistence gate

下列每一項都以最終箭體、最終天線、最終電源與正式 Mission Configuration Revision 執行；任何一項失敗，該 radio path 不可放入 Flight Configuration Release Gate。

| Gate | 必要證據 |
| --- | --- |
| 法規與主辦條件 | 每條 RF path 的 NCC 適用規範、必要執照／資格、主辦頻率協調與正式條件。 |
| 固定配置 | Main、Backup、Official GPS Tracker 與 ESP-NOW 的頻率、channel、調變、頻寬、功率、airtime、天線與韌體版次。 |
| tracker 共存 | tracker 的位置回傳、Main／Backup 完整 v3 telemetry、兩者 RX/TX 壓力情境與頻譜／鏈路量測。 |
| 2.4 GHz 共存 | ESP-NOW 關閉基線、ESP-NOW TX + 2.4 GHz radio RX、反向、交錯 TX 與同時 RX；每格以代表性完整 telemetry 封包和預定重傳策略測試。 |
| 成功指標 | application-layer delivery ratio、PER、p95/p99 latency、連續遺失長度、RSSI/SNR（可得時）、reset 與 brownout。不得只採單次封包成功或 MAC callback。 |

## 4. 仍須取得主辦書面答案的事項

2027 Version 1 已建立規則邊界，但尚未指定本隊可用的 individual frequency、EIRP、airtime、天線數量／位置、頻率協調流程或不同頻道測試的量化通過門檻。因此以下問題在答覆前仍為放行阻擋項目：

1. Main 920–925 MHz candidate 與公版 tracker 923.75–924 MHz 的可用分離方案、現場頻率協調及可接受的共存測試方法。
2. Main／Backup 兩條遙測鏈路與任何 ESP-NOW maintenance link 的可用頻段、調變、功率、airtime、天線與操作階段限制。
3. 公版 tracker 的最終硬體／韌體版次、安裝、啟用與現場驗收條件。
4. 適用 2027 Version 1 以後更新的規則、LRR 與各階段報告寫作指引。

## 來源與證據界線

本文件的競賽結論僅來自專案內的原始官方附件：`附件03_2027_台灣盃火箭競賽_火箭設計規範.pdf`、`附件06_2027_台灣盃火箭競賽_競賽規則說明.pdf`、`附件08_2027_台灣盃火箭競賽_發射許可審查表.xlsx` 與 `附件18_3K組公版GPS追蹤器技術資料/附件十八：3K組公版GPS追蹤器技術資料.pdf`。原廠資料只用來規劃 ESP-NOW／SX1280 測試，不能取代最終箭體、射場與主辦方的實測／書面放行。
