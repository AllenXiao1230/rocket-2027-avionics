# ADR-0078 每台飛控獨立判定自己的阻力傘通道

2027-01-02，Rev2 軟體決議。依據 [#29 隊長回覆](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/29#issuecomment-8239855234)、[#31](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/31) 與航電組長確認。Rev2 保持 ObserveOnly，限開發和地面驗證。

## 適用範圍

- Main 與 Backup 各自使用本機資料判定阻力傘條件。相同輸入可在同一控制週期提出請求，沒有跨機觸發、固定延遲或強制同步。單側故障不會授權另一側，也不會阻擋健康側自行判定。
- 本決議取代 ADR-0017 對這兩條獨立阻力傘通道的等待接管規則。保留 ADR-0010 的監控和單向接管狀態作診斷。v3 的 `kBackupCo2Standby` 只表示尚未接管，不能用來推論通道輸出。
- Rev3 若有需要互斥的共用資源，硬體鎖可用於仲裁該資源。具體清單及實作仍待隊長定案。Rev2 沒有新增硬體鎖。主傘獨立控制器不在變更範圍內。

## 互鎖與事件

1. Main 在 ARM 審核與提交時檢查電池。有效讀值須至少 6,600 mV。韌體每 100 ms 採樣，超過五個採樣週期（500 ms）視為過期。這是軟體保守值，待台架核實。Backup 審核時檢查新鮮的 Main 心跳與 `BatteryNotReady`。Command v3 不增欄位，電池拒絕使用 `FlightPhaseForbidden`，詳細原因見互鎖及電壓有效旗標。
2. 確認升空前保留電壓互鎖。確認升空後，Main 在自主飛行階段保留低電壓告警與資料有效性，飛控電壓不再阻擋獨立回收通道。ESP-NOW 由確認升空觸發關閉，等背景任務確認關閉才解除該互鎖。
3. 狀態機只發一次本機判定事件。下降階段、已確認升空的自主請求，若只受 ESP-NOW 或重新授權阻擋，控制器保留 `REQUESTED` 並逐週期重查。軟體仍須取得有效授權。地面測試和 ObserveOnly 均不排隊。
4. 實體 SAFE、失去 ARM、致命故障、失去本機資格、通道鎖定、離開下降階段或重啟都取消等待。命令一經接受即消耗該次機會，中途切斷也不補發。先寫 RTC checkpoint 再交給驅動，NVS 仍非同步寫入。重啟不恢復未接受的請求。
5. `DESCENT` 表示飛行階段，請求事件及相機標記只表示判定成立。`COMMAND_EXECUTED` 只表示軟體已接受命令。實體釋放仍需獨立證據。

## 驗證界線

在 `code/` 執行 `pio test -d firmware/flight_core -e native -e native_ground_test -e native_flight_live`。三個環境均為桌面測試。本機 MinGW i686 跑完整套件時，以行程環境變數 `PLATFORMIO_BUILD_FLAGS=-msse2 -mfpmath=sse` 固定浮點運算方式，避免舊版 x87 在既有四元數精度測試產生不同結果。ESP32-S3 建置不帶這個參數。兩份 ESP32-S3 只建置 `rev2_observe_only`。

雙路同時負載、實際釋放時間、電源裕度、斷電期間的 RTC 與 NVS 恢復、實際無線電關閉、雙通道 HIL 和 Rev3 排程尚待確認。桌面測試不能作為飛行放行依據。
