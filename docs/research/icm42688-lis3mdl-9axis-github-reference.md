# ICM-42688-P + LIS3MDL(TR) 九軸姿態：GitHub 參考專案調查

日期：2026-09-15。範圍：為 Rocket 2027 的 ESP32-S3/Arduino Flight Computer 評估新增
`LIS3MDLTR` 後，將 ICM-42688-P（加速度計／陀螺儀）與外接磁力計融合為九軸姿態的
可參考開源實作。本文件是程式與元件調查，不是飛行核准、硬體驗證、磁場品質保證或
融合參數定案。

## 結論

- 找到兩個**原始碼可證實同時有 ICM-42688-P 與 LIS3MDL 驅動**的專案；沒有找到可不經
  改寫便直接置入目前 ESP32-S3/Arduino 飛控的完整九軸實作。
- 首選參考是 [richcreations/imud](https://github.com/richcreations/imud)：它有獨立的兩顆
  driver、校正流程與帶加速度／磁場拒絕的 MEKF。應擷取其「資料品質 gate、座標轉換、
  校正與健康狀態」設計，不應整個移植 Linux daemon。
- [PinkFluffyUnic0rn/stm32flight](https://github.com/PinkFluffyUnic0rn/stm32flight) 是實際
  嵌入式配對的驅動與排程參考：ICM 走 SPI、LIS3MDL 走 I2C，並把傾斜補償磁航向送入
  complementary filter。它是 GPL-3.0，且面向四軸機，不能把其程式直接複製到本專案。
- 因此，建議作法是：保留 `rocket_core` 的可測試邊界，新增 LIS3MDL driver／校正資料與
  九軸更新介面；在 `SAFE`／`READY`／`LANDED` 才接受磁場校正，在高推力、電流或異常場強
  時只做 gyro 預測、不讓磁力計改寫姿態。磁航向不是 recovery decision 的輸入。

## 元件與目前程式的事實邊界

- ICM-42688-P 是六軸元件；I2C、SPI、FIFO 與資料就緒中斷均由原廠規格定義。
  [TDK datasheet](https://invensense.tdk.com/wp-content/uploads/2021/06/DS-000347-ICM-42688-P-v1.5.pdf)
- ST 規格將 LIS3MDL 定義為三軸磁力計，列出 LGA-12 封裝與 I2C/SPI 操作。採購料號中的
  `TR` 不應被當成另一套暫存器介面；實機仍必須在開機時以 `WHO_AM_I == 0x3D` 和讀值範圍
  驗證，而不是只依料號名稱推定。 [ST LIS3MDL datasheet](https://www.st.com/resource/en/datasheet/lis3mdl.pdf)
- 目前目標是 `esp32-s3-devkitc-1-n16r8` + Arduino，已使用 `finani/ICM42688`，且 ICM 實例
  掛在 `Wire`／`Wire1` 的 `0x68` 或 `0x69`；現有 `AttitudeInputs` 只有 accel 與 gyro，
  `AttitudeEstimator` 也是六軸 Madgwick 路徑。
  [platformio.ini](../../code/firmware/flight_computer/platformio.ini)
  [main.cpp](../../code/firmware/flight_computer/src/main.cpp)
  [attitude types](../../code/firmware/flight_computer/lib/rocket_core/src/model/attitude_types.h)
  [attitude estimator](../../code/firmware/flight_computer/lib/rocket_core/src/navigation/attitude_estimator.cpp)

這表示「加一個 LIS3MDL library」不足以形成可靠九軸 AHRS：還需要共同 body frame、校正持久化、
每筆資料時間戳、磁力計有效性與遙測語意變更。ADR-0007 要求 v3 snapshot 保留原始感測資料與
validity，故磁力計若納入飛行構型，raw `mag_x/y/z`、timestamp 與 validity 也須被明確設計，
不得只傳已融合的 heading。 [ADR-0007](../adr/0007-include-raw-sensor-data-in-every-v3-snapshot.md)

## 經原始碼確認的候選

| 專案 | 兩感測器的直接證據 | bus／框架 | 校正與融合 | 對 Rocket 2027 的可用性與限制 |
| --- | --- | --- | --- | --- |
| [richcreations/imud](https://github.com/richcreations/imud)（MIT） | driver registry 同時登錄 [`icm42688p`](https://github.com/richcreations/imud/blob/main/src/drivers.c) 與 [`lis3mdl`](https://github.com/richcreations/imud/blob/main/src/drivers.c)；實作分別在 [`icm42688p.c`](https://github.com/richcreations/imud/blob/main/src/drivers/icm42688p.c) 與 [`lis3mdl.c`](https://github.com/richcreations/imud/blob/main/src/drivers/lis3mdl.c)。 | Linux daemon；兩者可各用 I2C 或 SPI、以 GPIO data-ready／FIFO 時間戳處理。其手冊把兩 driver 都標為 experimental，不能把「有 source」誤稱為飛行驗證。 [driver table](https://github.com/richcreations/imud/blob/main/docs/manual.md) | `fusion.c` 是 quaternion MEKF；每個 IMU sample predict、加速度 update、每個 mag sample update。它會做磁場強度／方向 gate，未校正磁場時只允許 heading-only 修正，並明確分離 hard/soft-iron 校正、mount rotation 與感測器健康。 [pipeline](https://github.com/richcreations/imud/blob/main/docs/math.md) [mag update](https://github.com/richcreations/imud/blob/main/src/fusion.c#L1438) | **演算法與安全策略的最佳參考。** 可移植純 C 數學與 gate 思路到 `rocket_core`，但不可移植 Linux threads、GPIO、I2C/SPI backend 或其海事 tuning。ESP32-S3 上先以較小的 Mahony/Madgwick 九軸實作達成資料品質 gate；若要採 MEKF，必須先量測 CPU、stack、最壞 tick 時間與 reset 行為。 |
| [PinkFluffyUnic0rn/stm32flight](https://github.com/PinkFluffyUnic0rn/stm32flight)（GPL-3.0） | [`icm42688.c`](https://github.com/PinkFluffyUnic0rn/stm32flight/blob/main/devices/icm42688.c) 讀取 ICM；[`lis3mdl.c`](https://github.com/PinkFluffyUnic0rn/stm32flight/blob/main/devices/lis3mdl.c) 以 `WHO_AM_I == 0x3D` 初始化 LIS3MDL；STM32H7 設定路徑可選兩者。 [pair initialization](https://github.com/PinkFluffyUnic0rn/stm32flight/blob/main/STM32H7xx/periphconf.c) | STM32 HAL；ICM 用 SPI DMA，LIS3MDL 用 I2C（該 driver 固定 `0x1C`）。 | 在 [`magupdate`](https://github.com/PinkFluffyUnic0rn/stm32flight/blob/main/main.c) 套每軸 offset／scale 與 throttle 補償；[`controlloop.c`](https://github.com/PinkFluffyUnic0rn/stm32flight/blob/main/controlloop.c) 將 tilt-compensated mag heading 與 gyro／accel 導入矩陣 complementary filter。 | **適合拿來核對 register bring-up、資料排程與全三軸都要同一座標系的介面。** 四軸機的 throttle-based mag 補償、固定 address、filter 係數與加速度採信條件不適用火箭；GPL-3.0 也排除直接複製。應以此為行為參考，重新實作。 |

## 篩除的表面候選

[shockwave199129/Teensy-fpv-flight-controller](https://github.com/shockwave199129/Teensy-fpv-flight-controller)
README 宣稱支援 ICM42688P 與 LIS3MDL，但 source audit 顯示 ICM42688P 和 LIS3MDL 只有以 I2C
address presence 判斷；沒有 ICM42688 driver，LIS3MDL detection 也只是一般 I2C ACK。其 Mahony
更新呼叫的是 IMU-only 函式，沒有將 mag vector 傳入。因此它**不是**這個感測器組合的九軸
融合參考，不應因 README 列名而採用。
[claimed support](https://github.com/shockwave199129/Teensy-fpv-flight-controller)
[source audit: detection/fusion](https://github.com/shockwave199129/Teensy-fpv-flight-controller/blob/main/firmware/fpv_drone_teensy/sensors.cpp)

## 建議的 Rocket 2027 落地順序（尚未實作）

1. **硬體 bring-up：** 每台 Flight Computer 各自安裝一顆 LIS3MDLTR，確認其 bus、address strap、
   `WHO_AM_I`、data-ready、ODR、量程與 ICM FIFO timestamp；不要讓 Main／Backup 共用磁力計。
   LIS3MDL 遠離電池、LoRa、SD、recovery driver 與大電流回路，位置／朝向固定後才校正。
2. **資料模型：** 以一個明確右手 body frame 描述 accel、gyro、mag；各 sensor 僅能經一個
   mount-rotation 轉換進入 fusion。輸入應含 `mag_valid`、sample time、未校正 raw vector，並把
   hard-iron offset 加完整 3x3 soft-iron matrix 視為與該物理組裝件綁定的校正資料。
3. **校正與 health：** `SAFE` 做 gyro stillness bias，地面六面 accel 校正，並在最終上箭、通電、
   安裝狀態下收集三維磁場樣本做 hard/soft-iron 擬合。要求場強、殘差、覆蓋度及 IMU/mag 軸一致性
   都合格；每次更換線束、radio、電源構型、機械位置或 PCB 均使磁校正失效。
4. **融合門控：** 每筆 ICM 資料皆保留 quaternion gyro prediction；只在加速度與重力相容時做
   accel correction。磁場 correction 必須另受場強、方向 innovation、飽和、資料新鮮度與飛行階段
   gate 管制。`ASCENT`／強電流／高振動時預設拒絕 mag correction，僅記錄健康與 raw 值；恢復條件
   必須由飛行資料驗證。這比「有磁力計就每筆強制九軸修正」安全。
5. **輸出語意：** 只有已校正、目前健康且正在融合的磁力計才可將 heading 標為 magnetic heading；
   否則保留現有相對 yaw 或 GPS course fallback，並透過 validity/source flag 區分。任何 heading 一律
   不得成為 Recovery Authority 或 Local Recovery Decision 的必要輸入。

## 下一個可驗證里程碑

建立一個不碰 recovery 的 bench-only 目標：在 Main 與 Backup 各自確認 LIS3MDLTR identity、raw
三軸、時間戳、body-frame mapping、校正資料讀寫，以及「磁場有效／無效」兩種九軸 filter 輸出。
接著用 final-power / LoRa / SD / recovery-driver representative load 做磁干擾與振動測試；只有完成
這些證據後，才討論讓磁航向取代目前相對 yaw 的遙測語意。

## 查證方法與限制

查證日期為 2026-09-15；上述候選均以其 GitHub 原始碼而非 README 文字為支援判定依據。GitHub
程式碼、資料表與 datasheet 都是設計參考，不構成對特定 LIS3MDLTR 批次、Rocket 2027 PCB、火箭
振動／EMI、真北航向精度或飛行安全的實測證明。
