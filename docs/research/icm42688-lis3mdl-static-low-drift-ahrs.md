# ICM-42688-P + LIS3MDLTR：靜止低飄移九軸姿態演算法決策

日期：2026-09-15。範圍：為 Rocket 2027 的 ICM-42688-P 與外接
LIS3MDLTR 制定可在 ESP32-S3 上實作、可測試的低飄移姿態方案。本文件不是實機
校正、飛行資格或對 heading 精度的保證。

## 決策

採用 **九軸四元數 complementary AHRS + 嚴格靜止 gyro-bias 更新**；具體實作優先
採用 MIT 授權的 [xioTechnologies/Fusion](https://github.com/xioTechnologies/Fusion)
演算法介面，或在 `rocket_core` 以相同行為重新實作，而不是移植完整 MEKF／PX4 EKF2。

此選擇由三個互相獨立的機制降低靜止時飄移：

1. 每一筆 ICM gyro 都以實測 `dt` 積分四元數，絕不因 accel/mag 被拒絕而停止 gyro
   propagation。
2. 只在確認靜止時估計 gyro bias（ZARU）：先做短期 trimmed-mean 初始值，再做非常慢的
   追蹤；`FusionBias` 的預設行為是在 gyro 低於 3 dps 持續 3 秒後，以 0.02 Hz 的低頻更新
   offset。 [Fusion bias source](https://github.com/xioTechnologies/Fusion/blob/main/Fusion/FusionBias.c)
3. LIS3MDL 校正後只在通過磁場品質 gate 時修正 heading；不可信時退回 gyro prediction，
   而不是用錯誤磁場強制鎖定 yaw。Fusion 的 AHRS 也提供磁場與加速度 rejection，且以實測
   sample period 補償時脈誤差。 [Fusion AHRS](https://github.com/xioTechnologies/Fusion)

Fusion 是修訂版 Madgwick-style AHRS，不是舊版的「固定 beta、每筆必信 accel/mag」實作；
其 feedback 形式適合嵌入式，並已有 bias、calibration、axis remap 與 rejection 的分離邊界。
完整 MEKF 雖可作為後續比較基準，但目前不應以更多狀態、矩陣運算與調參風險取代可測試的
quaternion filter。

## 初始資料流與參數（待 bench 調校）

```text
ICM FIFO / DRDY new sample ──> calibrated gyro + accel ──> FusionBias
       measured dt                                      │
                                                        ├─> AHRS quaternion
LIS3MDL new sample (不重複使用舊樣本) ─> hard/soft-iron ─┘
                                         + mount rotation
```

- ICM 的 gyro／accel 先以每筆 FIFO 或 data-ready sample 的時間戳求 `dt`；不可使用 loop
  平均週期。ICM-42688-P 有 2 KiB FIFO、FIFO 內的高解析 gyro/accel 格式與外部 clock 支援，
  都可用於減少讀取抖動造成的積分誤差。
  [TDK datasheet](https://invensense.tdk.com/wp-content/uploads/2020/04/ds-000347_icm-42688-p-datasheet.pdf)
- LIS3MDL 是獨立三軸磁力計，不可視為 ICM 的內建通道；其量程為 ±4/8/12/16 gauss，支援
  I2C/SPI 與 self-test。初次 bench 可從 continuous、80 Hz、ultra-high-performance、±4 gauss
  開始；若最終電源構型可能超過量程，才以量測結果提高 range。 [ST product page](https://www.st.com/en/mems-and-sensors/lis3mdl.html)
- AHRS 對每筆 ICM sample 更新；只有收到一筆**新的且通過品質 gate 的** LIS3MDL sample
  時才加入 magnetic feedback。不要以 500/1000 Hz 重複灌入一筆 80 Hz 的磁場資料。
- 所有 accel、gyro、mag 都必須先經各自唯一的 mount-rotation 轉到同一右手 body frame；
  hard-iron vector 和 3x3 soft-iron matrix 屬於實際組裝、線束與通電構型的校正資料，不是
  sensor 型號的固定常數。

## 靜止偵測與 correction gate

下列為保守的**起始測試門檻**，不是飛行定值；必須用最終電源、LoRa、SD、線束、結構與溫度
實測後才可凍結。

| Gate | 初始條件 | 允許行為 |
| --- | --- | --- |
| `STILL_CANDIDATE` | `max(abs(gyro)) < 1.5 dps`、`abs(norm(accel)-1 g) < 0.03 g`，且兩者的短窗變異量低 | 累積 5 秒後建立初始 gyro bias；不合格就重新計時。 |
| `STATIC_TRUSTED` | `STILL_CANDIDATE` 已持續、mag field norm 與該機已校正 reference 相符、mag direction innovation 未超標 | 允許 accel tilt 與 mag heading feedback，及非常慢的 bias refinement。 |
| `DYNAMIC_OR_MAG_SUSPECT` | 非靜止、加速度不近似重力、mag 過量程／過期／場強或 direction innovation 異常 | 保留 gyro quaternion prediction；拒絕對應 accel 或 mag feedback，並記錄 health reason。 |

此組合比只測 `|a| ≈ 1 g` 更嚴格；磁場錯誤或小幅晃動時都不會污染 bias。Fusion 預設 bias
threshold 是 3 dps／3 秒，故 1.5 dps／5 秒只是 Rocket 的保守起點，而非宣稱更準確的原廠值。

## 飛行階段 policy

| 階段 | gyro propagation | accel correction | mag correction / bias |
| --- | --- | --- | --- |
| `IDLE`、`PREFLIGHT` | 啟用 | 僅 `STATIC_TRUSTED` | 啟用；允許 initial/refinement bias |
| `ASCENT`、`APOGEE`、`DESCENT` | 永遠啟用 | 預設拒絕 | 預設拒絕；只記錄 raw mag 與 health |
| `LANDED` | 啟用 | 回到 `STATIC_TRUSTED` 後啟用 | 回到 `STATIC_TRUSTED` 後啟用 |

火箭在 powered ascent 與彈道段的 accelerometer 都不能單純當重力向量；大電流、radio 與回收
driver 也可能污染磁場。因此在飛行中預設使用 launch 前已對準的 quaternion 加 gyro prediction，
不讓 LIS3MDL 改寫姿態。後續飛行資料若證明某個區段磁場品質穩定，才可將該區段改為帶
innovation gate 的 heading-only correction。PX4 將 magnetic heading 與三軸磁場融合分開、並以
innovation gate 管理量測，正是可借鑑的失效策略。 [PX4 EKF2 documentation](https://github.com/PX4/PX4-Autopilot/blob/main/docs/en/advanced_config/tuning_the_ecl_ekf.md)

heading 只能在 `mag_calibrated && mag_healthy && mag_used` 時稱為 magnetic heading；其他時候是
relative yaw 或 GPS course fallback。它不得成為 Recovery Authority 或 deployment criteria 的輸入。

## 對目前 estimator 的必要介面變更

目前 `AttitudeInputs` 只有 accel/gyro，且現有 Madgwick 實作在 accel 為零或 correction gradient
為零時直接返回，造成 gyro propagation 也停止。這與彈道／free-fall 條件不相容。

實作時應新增但保持 hardware-independent 的欄位：

```text
mag_valid, body_mag_x/y/z_uT, mag_sample_timestamp
allow_gyro_bias_update, allow_accel_correction, allow_mag_correction
```

並將輸出區分為 `attitude_valid`、`relative_yaw_valid`、`magnetic_heading_valid` 與 health/rejection
reason。硬體 adapter 負責 LIS3MDL identity、timestamp、校正與 body-frame mapping；`rocket_core`
只接受 engineering-unit snapshot。此方式也能以 native tests 覆蓋「無 mag、受拒絕 mag、靜止
bias、磁場 heading、gyro-only propagation」五種情況。

## 實作前的驗證門檻

1. 在每台 Main/Backup 上，以最終上箭、通電構型確認 LIS3MDLTR `WHO_AM_I`、self-test、連續
   raw data、時間戳與 body-frame mapping。
2. 蒐集完整三維磁場覆蓋資料，擬合並保存 hard/soft-iron 校正；更換 PCB 位置、線束、radio、
   電源、結構件後校正失效。
3. 比較「現有六軸」與「bias + 九軸 gate」在至少 30 分鐘靜置的 roll/pitch/yaw 漂移；同步記錄
   gyro bias、mag norm、innovation、rejection reason 與溫度。結果必須量測，不預先聲稱誤差。
4. 在 vibration 與最大預期電流／RF／SD 寫入負載下驗證 gate 會拒絕受污染磁場，而 quaternion
   仍連續更新。

## 來源與限制

- [TDK ICM-42688-P datasheet](https://invensense.tdk.com/wp-content/uploads/2020/04/ds-000347_icm-42688-p-datasheet.pdf)
- [ST LIS3MDL datasheet](https://www.st.com/resource/en/datasheet/lis3mdl.pdf)
- [xioTechnologies/Fusion](https://github.com/xioTechnologies/Fusion)（MIT；AHRS、rejection、bias、calibration）
- [Betaflight Mahony implementation](https://github.com/betaflight/betaflight/blob/master/src/main/flight/imu.c)（accel health 與 heading feedback 的程式參考；其飛行器門檻不直接套用）
- [PX4 EKF2 magnetic fusion modes](https://github.com/PX4/PX4-Autopilot/blob/main/src/modules/ekf2/params_magnetometer.yaml)（innovation／health policy 的程式參考；完整 EKF2 不移植）

本文件是設計與測試規劃，不代表 LIS3MDLTR 已接線、已校正或已在實機驗證。
