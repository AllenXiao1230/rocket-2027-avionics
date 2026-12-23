# Rocket Avionics

Rocket 2027 的雙飛控航電語彙。此文件只定義系統概念；硬體選型、門檻值與實作細節以 Architecture Baseline 與後續 ADR 為準。

## Flight computers

**Main Flight Computer**:
正常任務中持有 Recovery Authority 的獨立飛控 fault domain。它擁有自己的感測、記錄、RF、電源與 recovery path。
_Avoid_: 主板、primary MCU

**Backup Flight Computer**:
可獨立估測狀態、記錄、通訊與執行 recovery 的第二個飛控 fault domain；僅在合法 authority transfer 後能執行 recovery。
_Avoid_: 簡化備援板、secondary sensor node

**Local Recovery Decision**:
單一 Flight Computer 由自己的感測與狀態推導的 recovery 判定。Peer 資料只可作 cross-check，不能覆蓋它。
_Avoid_: 共識判定、peer override

**Flight Core**:
不依賴 Main 或 Backup 板件的 flight、recovery 與 protocol 純邏輯。它由兩個 deployable flight targets 共用，但不擁有硬體、校正或任務執行期狀態。
_Avoid_: shared flight computer、common runtime

**Deployable Flight Target**:
Main 或 Backup 的獨立可建置、可燒錄 firmware 與其 hardware adapter。它是獨立 fault domain 的軟體邊界，不是同一 binary 的模式旗標。
_Avoid_: build profile、backup mode

**Shared-Enclosure Dual-FC Assembly**:
同一密封航電艙內、由隔板分區的兩塊獨立 Flight Computer PCB 與各自獨立 Power Board 所構成的組件。它維持電氣與 recovery path 的分離，但 enclosure、機械、熱、進水與環境載荷仍是共同風險。
_Avoid_: single flight PCB、fully independent enclosure

**Flight-Intent Hardware Revision**:
從第一版 PCB 起即以最終飛行所需的功能、隔離與可驗證性為目標的硬體 revision。它仍可依測試結果修訂，但沒有與 flight configuration 無關的 bring-up-only 架構。
_Avoid_: disposable bring-up board、late flight integration

## Recovery

**Recovery Authority**:
在某次 mission 中被允許使 recovery command 穿過硬體 interlock 的唯一所有權。它由完整 authority state machine 表達，並可在 Backup takeover 後鎖定至 mission 結束。
_Avoid_: `backup_has_authority` boolean、active controller

**Arming Interlock**:
進入 `ARMED` 前同時要求實體 Safe/Arm 條件、已驗證 Ground Station ARM 請求、Pre-Arm Inhibit Consistency、Mission Configuration Match 與 Competition Recovery Safety State 的授權邊界。它不是 recovery driver 的直接控制訊號，任一條件不成立即保持 inhibit。
_Avoid_: arm GPIO、software-only arm、revision-mismatch arm、off-pad arming

**Competition Recovery Safety State**:
2027 台灣盃對實體 recovery energy device 的 `SAFE`／`ARMED` 操作邊界：安全狀態須保有該裝置類別規定的至少兩個獨立防護事件；僅在火箭位於發射位置並依發射許可審查指示，才可進入只差一個 flight trigger 即釋能的啟動狀態。它的最終構型必須可從箭外、距箭體 100 mm 以外確認，並以選定 device class 的正式要求驗證。
_Avoid_: controller-only arm、off-pad activation、unobservable armed state、generic-driver compliance claim

**Pre-Arm Inhibit Consistency**:
Main 與 Backup 的 Local Inhibit Readback 都存在、互不矛盾且與實體 Safe/Arm 接點一致的 pre-arm 條件。任何缺失、矛盾或不符都會拒絕 ARM 並保留 `READY`。
_Avoid_: Main-only inhibit approval、Ground Station override、warning-only mismatch

**Service Inhibit Consistency**:
執行 Wired-Only Safe GNSS Service 前，Keyed Safe/Arm Interface 的 recovery-energy 接點必須維持硬體 inhibit、狀態接點必須為實體安全，且 Main／Backup 的 Local Inhibit Readback 必須一致的維修安全條件。
_Avoid_: logical-SAFE-only service、single-controller service approval、inhibit-mismatch service

**Fresh Authorization After Inhibit Fault**:
發生 Pre-Arm Inhibit Consistency 不一致後，即使物理原因已排除，下一次 ARM 仍必須建立新的 Authorized Ground Command Session，並重新完成全部雙飛控 pre-arm 檢查的規則。
_Avoid_: retained ARM grant、automatic re-arm、inspection-only clearance

**Authority Latch**:
在合法 Backup takeover 後保持至 mission end 的獨立硬體 arbitration state。它只能由 Main-failure evidence、Backup recovery capability 與有效 ARM/interlock 條件共同促成，不能由 MCU reboot、單一 firmware 或 Ground Station 直接重置。
_Avoid_: GPIO enable、resettable software owner

**Independent Recovery Power Branch**:
由所屬 Main 或 Backup 2S pack 經自身保護與 driver 供應的 recovery 能源路徑。它不與另一飛控共用 battery 或 recovery branch。
_Avoid_: common recovery battery、flight-core rail

**Keyed Safe/Arm Interface**:
具兩條獨立接點的實體 Safe/Arm 介面：一條維持 recovery energy 的硬體 inhibit，另一條讓兩台 Flight Computer 讀取實體狀態。兩條接點可被交叉檢查。
_Avoid_: MCU-only arm、single logic switch

**Independent 2S Power Domain**:
Main 或 Backup 自己的 2S 18650 pack、charger with PowerPath、BMS、NTC、XT30 與下游 rails 所構成的能源 fault domain。
_Avoid_: shared battery pack、shared power rail

**Main Failure Model**:
以 state 與持續時間處理的多訊號評估，區分硬故障、強證據與輔助證據；只有已定義的組合才能啟動 authority transfer。單次 reset、單一 RF/SD 失效或單一 Flight Configuration Mismatch Evidence 都不構成 Main failure。
_Avoid_: equal N-of-M vote、heartbeat-only failure、mismatch-only takeover

**Independent Recovery-Path Failure**:
指向 Main recovery path 實際失效的獨立證據，而非單純未觀察到 deployment effectiveness。它與已確認 Main failure、Backup recovery capability 及 Backup Recovery Authority 共同構成 Backup 使用對應 channel 的必要條件。
_Avoid_: effect-not-confirmed retry、automatic duplicate command

**Ground Test Session**:
由獨立實體 Test key/jumper 與 Ground Station 明確授權共同建立的非飛行測試狀態。它不等同於 `ARMED`，且未建立時所有 test request 必須被拒絕。
_Avoid_: UI test toggle、armed test

**Authorized Ground Command Session**:
以 challenge-response、一次性 nonce、source identity、counter、版本與完整性保護建立的短暫 Ground Station command session，可經有線 service port 或 RF command path 送達。它可授權 ARM 或 Test 類狀態轉換，並會逾時及留下明確拒絕紀錄。
_Avoid_: fixed PIN、connected serial port、UI confirmation、telemetry bytes

**Dual Acceptance**:
Main 與 Backup 在限定時間內分別成功驗證同一 Ground command session、nonce 與命令，且各自 preflight/interlock 皆通過的共同接受規則。任何拒絕或逾時都保持 inhibit。
_Avoid_: Main-only acceptance、either-controller acceptance

**Ground Command Window**:
Ground command 只可在 `SAFE`、`READY` 或已建立的 Ground Test Session 接受的任務階段。`LAUNCH_CONFIRMED` 後所有 ARM、Test 與 disarm command 都必須拒絕。
_Avoid_: in-flight RF override、post-launch disarm

**Recovery-Capable**:
Flight Computer 具備足以安全處理 recovery 的本地感測、健康、channel、interlock 與本地 Mission Configuration Revision validity 條件。它是 Backup 取得 authority 的必要條件，不等同於已持有 authority。
_Avoid_: alive、online、revision-invalid backup

**GNSS-Optional Recovery Capability**:
Backup 在共享 GNSS 或其 power MUX 不可用時，仍可依自身 IMU、barometer 與 flight state 保持 Recovery-Capable 的性質。GNSS 失效須被記錄與下傳，但不能成為阻止合法 recovery 的條件。
_Avoid_: GNSS-gated recovery、position-required authority

**Armed GNSS Configuration Lock**:
共享 GNSS receiver configuration 只可在 `SAFE` 建立，進入 `ARMED` 後保持鎖定至 mission end 的規則。GNSS power 與 Main-priority／Backup-standby MUX 則維持硬體自動行為；這將 GNSS 視為非 recovery prerequisite，避免 in-flight switching 成為共同失效源。
_Avoid_: MCU GNSS enable、software MUX control、in-flight GNSS reset

**Safe-Only GNSS Service**:
只在 `SAFE` 且經明確 Wired-Only Safe GNSS Service 後，才可調整共享 GNSS receiver configuration 的規則。`READY` 僅可重新讀取與診斷，不能改變 configuration；GNSS power 與 MUX 不是 service control。
_Avoid_: READY auto-cycle、MCU power control、Backup MUX control、in-flight GNSS service

**Wired-Only Safe GNSS Service**:
以實體有線 service port、`SAFE` 狀態、authenticated service action 與 Service Inhibit Consistency 共同授權的共享 GNSS receiver configuration 維修邊界。service 只能將 receiver 設為既有 GNSS Expected Configuration Identifier；RF 與 Ground-Only Maintenance Link 都不得用於改變 receiver configuration，且任何 service action 都不得控制 GNSS power 或 MUX。
_Avoid_: RF GNSS service、wire-or-RF maintenance、service-updated expected identifier、MCU GNSS enable、software MUX control、unauthenticated jumper-only service

**Failed GNSS Service Transaction**:
任一 GNSS receiver 設定寫入或 Main verification 失敗時，整個 Wired-Only Safe GNSS Service 失效的狀態。系統必須保持 `SAFE`、捨棄先前 qualification 結果，並以新的 authenticated service session 重新開始；不得在 `READY` 自動重試或沿用部分結果。
_Avoid_: partial configuration acceptance、READY auto-retry、stale qualification

**Recovery Channel**:
一個可一次性執行的 Drogue 或 Main recovery command path，其 lifecycle 為 `INHIBITED → AVAILABLE → REQUESTED → COMMAND_EXECUTED → LOCKED_OUT`。每個 channel 都必須符合 Channel-Independent Recovery Path。
_Avoid_: output pin、deployment flag

**Recovery Manager**:
驗證 deployment request、authority、flight phase、channel、interlock 與 request age 的高優先級邊界；只有它可以向 recovery hardware driver 提出執行命令。
_Avoid_: general flight task、GPIO helper

**Physical Deployment Confirmation**:
由電氣回應與飛行動態推得的降落傘實體展開證據。它不同於 `COMMAND_EXECUTED`，後者只表示電氣命令已送出；任一結果缺失或互相矛盾都不能補推另一結果。
_Avoid_: deploy GPIO high、command success、command-only confirmation、effect-only command record

**Actuator-Neutral Recovery Interface**:
在未選定實體 release device 前，Recovery Channel 與未來 actuator 之間預留的受 inhibit 保護介面。它可包含 Provisionally Inhibited Recovery Driver，但不代表已有 flight-ready actuator 或獲准的 deployment configuration。
_Avoid_: dummy deployment output、selected actuator、live test connector

**Provisionally Inhibited Recovery Driver**:
已安裝於 Actuator-Neutral Recovery Interface、但由獨立硬體 inhibit 保持不可輸出且未接實體 actuator 的暫定 driver。它用於整合與可測性預留，不是 flight-ready deployment path。
_Avoid_: armed generic output、connected TBD actuator、flight-ready driver

**Non-Actuating Driver Bring-Up**:
在 actuator TBD 期間唯一允許的 recovery driver 開發範圍：僅針對 Provisionally Inhibited Recovery Driver 進行被動電氣完整性、hardware-inhibit readback 與 telemetry observability 的驗證。它不包含 fault injection、powered command、通用 driver topology 定案或任何實體 actuator。
_Avoid_: pre-selection driver injection、unloaded output command、live actuator test

**Actuator-Coupled Driver Fault Injection**:
只在 actuator 已選定、可安全代表最終 release path 的測試構型中執行的 Recovery Driver fault injection。actuator TBD 期間，Provisionally Inhibited Recovery Driver 不進行此類注入。
_Avoid_: actuator-free driver fault injection、unqualified release-path test

**Recovery Actuator Selection Criteria**:
在 Q67 仍為 TBD 時，用來評估任何候選 actuator 與 release mechanism 的技術中立準則：必須能符合 Competition Recovery Safety State、維持所需的可觀測安全／啟動狀態、支援代表性電氣回授／continuity，並能形成可進行 hardware-in-the-loop 與最終構型 fault injection 的 Flight-Ready Recovery Path。供應商可得性或成本不能取代這些門檻；本術語本身不指定任何 actuator 類別。
_Avoid_: vendor-first selection、cost-only actuator、generic-driver-as-selection-proof、premature device-class claim

**Recovery Channel Selection Matrix**:
受版本控制的候選比較紀錄，以完整 Recovery Channel 路徑作為每一列的評估單位，而非單一 actuator 或 driver。新候選至少須記錄完整路徑、權威規格／安全資料與所有未解決 TBD，但候選登錄本身不允許連接或啟用硬體。Drogue 與 Main channel 必須各自有候選列與證據，即使使用共通技術也不自動共享 qualification。候選可標為「評估中」，但每個未完成準則必須明示 TBD；一旦出現 Competition Recovery Safety State 或 HIL feasibility 的關鍵不符合，該 channel 候選必須標示「淘汰」並連結原因與證據。淘汰紀錄不可覆寫；重新設計必須以新 Candidate ID 重新評估。跨 channel 結果只能作背景引用，每個 channel 仍須有自己的量測與 qualification evidence。矩陣逐項連結 Recovery Actuator Selection Criteria 與可查核證據，並在所有必要 gate 完成前將 Q67 維持為 TBD；矩陣中的候選或評分不構成 Flight-Ready Recovery Path。
_Avoid_: component-only comparison、vendor-sheet-only decision、candidate-entry-as-hardware-authority、cross-channel assumed qualification、safety-failed candidate retention、overwritten elimination record、matrix-as-flight-approval、implicit-Q67 closure、hidden-evidence-gap

**Recovery HIL Entry Gate**:
允許某一 HIL Entry Candidate 從文件比較進入受控 hardware-in-the-loop 驗證的前置條件：完成對該候選的安全審查，並已定義具獨立 recovery energy、driver／inhibit path 的代表性 channel 測試構型。它不取代 Competition Recovery Safety State、Flight Configuration Release Gate 或 Flight-Ready Recovery Path，也不讓 Q67 在證據未完成前脫離 TBD。
_Avoid_: evaluation-stage HIL、shared-path HIL、HIL-as-flight-approval、unreviewed candidate test

**HIL Entry Candidate**:
由 Recovery Channel Selection Matrix 在初步比較後指定、且已通過 Recovery HIL Entry Gate 的 channel candidate。它只表示可進入受控 HIL，並非 Q67 的最終 actuator 選定、Flight-Ready Recovery Path 或 flight configuration。
_Avoid_: HIL-candidate-as-final-selection、HIL-candidate-as-flight-ready、implicit-Q67 closure

**HIL Session ID**:
每次受控 HIL 嘗試的不可重複識別碼，必須綁定 Candidate ID、channel、實際 HIL 組裝件與測試構型；後續重測一律建立新的 HIL Session ID，既有紀錄不可覆寫。
_Avoid_: reused-session-id、appended-attempt、overwritten-HIL-record

**Recovery HIL Pass**:
只有 `COMMAND_EXECUTED` 與 `PHYSICAL_DEPLOYMENT_CONFIRMED` 均獨立確認、完整證據與安全審查閉合、航電與回收安全兩個範圍分別簽核，且沒有 Competition Recovery Safety State 或 HIL feasibility 關鍵失敗時，HIL 紀錄才可標為通過；通過仍只是候選 qualification evidence。
_Avoid_: command-only-pass、physical-only-pass、incomplete-evidence-pass、single-scope-signoff、HIL-pass-as-flight-ready

**Recovery HIL Pass Revocation**:
已標為 HIL 通過的紀錄若發現證據缺失或矛盾，狀態固定改為 `REVOKED／DISPUTED`，必須立即撤銷通過並暫停所有依賴它的 gate 或 qualification 使用；原始紀錄保留且不可覆寫，沒有時間或發射日自動解除，恢復使用需完成新的受控審查與補充測試紀錄。
_Avoid_: pending-contradiction-pass、silent-revocation、overwritten-HIL-history、dependent-gate-reuse、revoked-as-pass、time-based-reinstatement

**Recovery HIL Requalification**:
撤銷 HIL 通過後，其不可跳過的狀態流為 `REVOKED／DISPUTED → Qualification Evidence Impact Assessment → Requalification → Qualified`；Requalification 以新的 HIL Session ID 建立受控紀錄，重新完成受影響測試、證據審查與航電／回收安全雙簽，原爭議紀錄不得透過補寫恢復通過。
_Avoid_: same-session-requalification、append-to-dispute、administrative-repass、revoked-to-qualified shortcut

**Independent Evidence Review**:
對自己產生的測試證據所需的額外審查，由非該證據產生者的合格角色執行並記錄無利益衝突；HIL 計畫須預先列出審查者或合格替代角色，替代者啟用前須重新記錄資格與無利益衝突。可由既有角色兼任，但不是任意團隊成員或必然外部人員；若沒有合格獨立審查者，HIL 資料可保存但不得 Qualified 或供 release 使用。審查者不同意 HIL 結論時，狀態維持未 Qualified，建立差異紀錄並依受控流程處理。
_Avoid_: self-review-only、unqualified-reviewer、external-review-by-default、late-reviewer-assignment、qualified-without-reviewer、unreviewed-substitute、majority-overrides-review

**Qualification Evidence Impact Assessment**:
針對撤銷、矛盾或更換所造成的 qualification evidence 變動，由受影響領域的 evidence owner 與 Release Gate Coordinator 共同判定受影響的候選、channel 與 release gate 範圍；同一人可兼任兩個角色但必須分別留存角色紀錄，且若審查自己產生的測試證據，必須有 Independent Evidence Review。它只界定重跑範圍，不允許單一測試人員或發射主管自行決定。影響範圍未明時，必須維持 `REVOKED／DISPUTED` 且不得使用該證據或放行。
_Avoid_: warning-only-impact、full-rerun-by-default、disputed-evidence-reuse、single-tester-assessment、single-lead-assessment、scope-unknown-release、self-review-without-independent-review

**HIL Assembly Replacement Evidence**:
實際 HIL 組裝件更換但完整 Recovery Channel 路徑未變更時，必須建立新的 HIL Session ID 與新組裝件證據；Candidate ID 僅在完整路徑確實不變時保留，既有 Flight Configuration Release Record 必須重新驗證。
_Avoid_: same-part-number-reuse、assembly-swap-without-retest、stale-release-record

**Recovery HIL Record**:
每次受控 HIL 的受版本控制證據紀錄，必須綁定 HIL Session ID、Candidate ID、channel、實際 HIL 組裝件身分、測試構型、安全審查、`COMMAND_EXECUTED` 結果、`PHYSICAL_DEPLOYMENT_CONFIRMED` 結果、航電簽核、回收安全簽核與完整證據。成功與失敗皆須保留；兩個結果不可互相推定，任一缺失都使紀錄不完整且不得通過。只有符合 Recovery HIL Pass 的紀錄才可標為通過；若已通過後發現證據缺失或矛盾，依 Recovery HIL Pass Revocation 立即撤銷並暫停依賴它的 gate 使用，後續恢復必須先依 Qualification Evidence Impact Assessment 界定範圍，再依 Recovery HIL Requalification 重新取證。後續測試不得自動重送命令，必須以新的 HIL Session ID 建立另一筆可追溯的受安全程序控制紀錄；既有紀錄不可覆寫。實際 HIL 組裝件更換時，即使完整路徑未變更，也必須重新取證；路徑未變更時候選回到「評估中」並只重跑受影響 gate，路徑變更則須使用新 Candidate ID。它是候選 qualification evidence，不是 Flight Configuration Release Record 或 flight-ready 宣告。
_Avoid_: result-summary-only、command-implies-deployment、deployment-implies-command、success-only HIL history、reused-session-id、unidentified HIL assembly、HIL-as-release-record

**Noncritical HIL Reversion**:
對未達 Competition Recovery Safety State 或 HIL feasibility 關鍵不符合的 HIL 失敗處置：候選回到「評估中」。若修正改變完整 Recovery Channel 路徑，必須建立新 Candidate ID 並重跑受影響 gate；未改變路徑時，仍須保留失敗紀錄並重跑受影響 gate。
_Avoid_: failed-HIL candidate retention、silent retest、same-ID changed-path、failure-note-as-pass

**Recovery HIL Failure Classification**:
HIL 結果的受控分類：Competition Recovery Safety State 不符合或 HIL feasibility 不成立為關鍵失敗，淘汰該 channel 候選；其他 HIL 失敗屬非關鍵失敗，仍不得視為通過，並依 Noncritical HIL Reversion 回到「評估中」。分類與依據必須寫入 Recovery HIL Record。
_Avoid_: operator-only severity、noncritical-as-pass、unrecorded classification、all-failures-equal

**Channel-Independent Recovery Path**:
即使 Drogue 與 Main 選用相同技術，兩者仍必須各自具有獨立的 recovery energy、driver／inhibit path 與 qualification evidence。任一共通技術的 qualification、故障或替換不能自動證明另一 channel 合格，也不得形成共用的 active recovery path。
_Avoid_: shared channel energy、shared driver inhibit、qualification-by-analogy、common active recovery path

## Mission integration

**Additional Mission Payload**:
Student 3K 額外任務酬載，是為完成競賽任務而配置、但不承擔定位、Flight Computer 或 recovery 職責的酬載系統。所有未加限定的 `Payload-*` 術語都只指此系統，不包含 Official GPS Tracker。
_Avoid_: tracker-as-mission-payload、payload-as-flight-safety-system、shared recovery payload

**Reserved Payload Envelope**:
為 Additional Mission Payload 預留且可被明確量化的結構、質量與實體隔離邊界（2027 基線為不整艙密封之酬載艙空間、自備獨立 1S2P 18650 電源且無航電電源／資料連線；ADR-0030）。它不能消耗 recovery、Recovery Authority 或 Flight Computer 的必要功能裕度。
_Avoid_: shared recovery budget、unbounded payload bay、payload-dependent recovery

**Avionics-Owned Payload Budget**:
Flight Computer 先鎖定 Student 3K mission 所需的結構、質量與整合裕度後，才將明確剩餘額度提供給任務酬載；在 2027 自備電池基線（ADR-0030）下，航電不提供酬載供電或資料額度。酬載不擁有調整飛行關鍵預算的權限。
_Avoid_: payload-first sizing、negotiated recovery margin

**Payload-Out-of-Band**:
不屬於 Avionics Telemetry v3 contract 的 Additional Mission Payload 資料與狀態，包含 presence、power、health 與原始內容。它不能改變 v3 frame、Common RF Packet Budget 或 Ground Station 對 flight-critical telemetry 的判讀，且 mission 中沒有 Additional Mission Payload RF communication。Official GPS Tracker 明確不屬於這個術語的範圍。
_Avoid_: hidden v3 extension、payload health in v3、mission-payload RF link、RF-budget exception、tracker-as-payload exception

**Payload-Owned Storage**:
由任務酬載自行擁有與管理、且不依賴 Main 或 Backup microSD 的資料保存路徑。它的故障或資料遺失不得改變任何 flight-critical 狀態或 recovery decision，並以 Removable Payload Storage 於任務後讀取。
_Avoid_: shared flight microSD、payload-dependent flight log、avionics storage fallback、Flight Computer data broker、external-powered retrieval connector

**Payload Isolation Boundary**:
將 Additional Mission Payload 與航電徹底隔離的安全邊界（2027 基線依 ADR-0030 為無任何電源線與資料／控制線相連，並維持 EMI、熱與機械隔離），確保酬載不會反灌、重置、阻塞或觸發 Flight Computer、Recovery Authority 或 recovery path。
_Avoid_: shared avionics rail、payload-to-recovery path、payload-triggered reset

**Official GPS Tracker**:
2027 Student 3K 強制採用、須於發射許可審查展示可回傳位置的公版 Rocket Beacon。它是與 Additional Mission Payload 分離的競賽定位系統，具專用電源、外部啟用界面、天線、固定、Tracker Ground Verification Record 與 RF coexistence 證據，且不得成為 Flight Computer、Recovery Authority 或 recovery path 的控制依賴，也不進入 Avionics Telemetry v3。
_Avoid_: tracker-as-v3-field、tracker-controlled recovery、tracker-as-mission-payload、shared tracker power rail、Flight-Computer-controlled tracker activation、tracker-authorized Arm

**Tracker Ground Verification Record**:
發射整備期間由地面人員透過追蹤器自身的地面接收／顯示設備，獨立確認 Official GPS Tracker 已回傳位置，並記錄時間與適用的 Mission Configuration Revision。它是 Flight Configuration Release Gate 的競賽證據；若在發射前失去位置回傳，此紀錄即失效，地面整備必須停止，直到排除問題並重建紀錄與放行證據。它不能輸入、核准、延遲或解除 Flight Computer 的 ARM、Recovery Authority 或 recovery decision。
_Avoid_: Flight-Computer tracker approval、Ground-Station auto-arm dependency、post-landing-only tracker check、unrecorded location demo、stale-tracker-record release

**Payload Self-Protecting Power Boundary**:
位於酬載自身獨立電源與前端保護側（2027 基線依 ADR-0030／ADR-0049 為獨立 1S2P 18650 電池組與保護電路，不接航電電源軌）的獨立硬體過流／過熱保護。它在異常消失後可自行恢復，且不提供 Flight Computer 或 Ground Station 對 Payload 電源的飛行中控制權。
_Avoid_: software-only payload protection、avionics-controlled power reset、unprotected payload rail

**Armed Payload Power Lock**:
payload 電源狀態只在 `SAFE`／`READY`（上架備便後、ARM 前）設定，進入 `ARMED` 後鎖定至 mission end，且其狀態不構成 flight-critical input。在 2027 自備電池基線（ADR-0030／ADR-0039）下，航電無酬載供電開關介面，此鎖定由完全電氣隔離與發射日 SOP（ARMED 後不操作酬載實體開關 `C&K 7101K2ZBE`）共同維持。
_Avoid_: in-flight payload reset、RF payload power command、payload-power authority

**Payload Autonomous Self-Restart**:
在 `ARMED` 後，Payload 可在自己的隔離邊界內依其本地狀態執行無次數與時間窗上限的自主重啟；它不得改變 Armed Payload Power Lock、要求 Flight Computer 或 Ground Station 介入，也不得影響任何 flight-critical 狀態。
_Avoid_: avionics-controlled payload reset、in-flight power reconfiguration、payload-triggered recovery action

**Payload Restart Record**:
Payload 對每次自主重啟及 Payload Self-Protecting Power Boundary 的 trip／recovery 在 Payload-Owned Storage 的循環紀錄中保存的類型、原因、時間與序號；容量為 N（TBD）時保留最新 N 筆，同時保留單調 total restart count 與 overflow flag。它是 Payload-Out-of-Band 的任務後診斷證據，不進入 Avionics Telemetry v3 或 flight-critical decision。
_Avoid_: restart health in v3、shared flight log、unrecorded protection event、silent record wrap

**Payload Storage Fault Containment**:
Payload-Owned Storage 無法寫入時，Payload 維持隔離自主運作，僅在本地儲存恢復可寫時補記 storage fault 的規則。storage fault 不影響 flight-critical logic、ARM、recovery 或 Avionics Telemetry v3。
_Avoid_: storage-fault arm gate、restart stop-on-log-failure、avionics storage-fault authority

**Payload Post-Flight Retrieval Only**:
Payload 在 mission 中不進行 RF transmission 或 reception，包含重啟紀錄在內的所有 Payload-Out-of-Band 資料僅能在 `LANDED` 後、Keyed Safe/Arm Interface 已回到實體安全／hardware-inhibit 狀態時，經 Removable Payload Storage 自 Payload-Owned Storage 取得的通訊邊界。
_Avoid_: payload downlink、payload uplink、pre-landing retrieval、in-flight payload radio、Flight Computer data broker、external-powered retrieval connector

**Removable Payload Storage**:
在 Payload Post-Flight Retrieval Only 條件成立後才可由機體取出的 Payload-Owned Storage 實體媒體。它在飛行中由 Captive Payload Storage Retention 固定；不使用資料讀取接頭、外部供電或 Flight Computer data path，且不能成為 recovery control path。
_Avoid_: powered retrieval connector、shared service port、Main-brokered payload download、pre-landing removal、friction-only retention

**Captive Payload Storage Retention**:
以正向機械固定與二次保持，使 Removable Payload Storage 在 flight vibration、shock 與 recovery 載荷中無法意外脫落，且僅能在 Payload Post-Flight Retrieval Only 條件下經刻意工具動作取出的機械邊界。它必須在最終 Shared-Enclosure Dual-FC Assembly 與實際 retention 構型完成 vibration、shock 與 recovery-load qualification；具體 mechanism 與驗證數值為 TBD。
_Avoid_: friction-only retention、tool-free in-flight removal、storage door without secondary retention、bench-pull-only evidence

**Armed Payload Storage Append-Only**:
Payload-Owned Storage 進入 `ARMED` 後禁止 erase、format 與設定變更，但仍允許 Payload Restart Record 的 append-only 寫入至 mission end 的規則。
_Avoid_: reset-triggered format、in-flight erase、read-only flight record

**Self-Validating Payload Record**:
Payload Restart Record 的固定長度、帶 sequence 與 checksum 的獨立可驗證紀錄。因重啟或寫入中斷而未完成或驗證失敗的紀錄一律忽略，不得被任務後分析誤判為有效事件。
_Avoid_: filesystem-trust-only record、partial record acceptance、last-count-only log

**GNSS Pre-Arm Qualification**:
進入 `ARMED` 前 Main GNSS 必須有效，且 Backup 必須完成對共享 GNSS 的 read-only qualification；任一 GNSS Configuration Attestation 缺失或不一致也必須拒絕 ARM。這是 launch-time navigation assurance，不改變 GNSS-Optional Recovery Capability。
_Avoid_: Main-only GNSS check、GNSS-warning arm、attestation-warning arm、GNSS-gated in-flight recovery

## Qualification

**Final-Configuration Fault-Injection Evidence**:
在最終 Shared-Enclosure Dual-FC Assembly 中，分別證明每個 Flight Computer 的完整功能，並以受控單點失效情境驗證其故障隔離與 authority 行為的證據。它包含 Main mismatch、Backup mismatch 與短暫 peer attestation interruption 的注入，以驗證 ARM rejection、Backup self-disqualification 與 stateful evidence 行為。它不能由正常端到端展示、單板測試或純軟體模擬替代。
_Avoid_: happy-path demo、bench-only independence、simulation-only qualification、preflight-only mismatch test

**Flight-Ready Recovery Path**:
唯一可作為正式飛行回收路徑的 actuator、driver、energy source 與 release mechanism 組合。它必須已完成 actuator 選型、Competition Acceptance Gate、Competition Recovery Safety State、代表性電氣回授／continuity、hardware-in-the-loop 驗證，以及最終構型的 fault injection；任一項未完成時，Provisionally Inhibited Recovery Driver 仍不可視為 flight-ready。
_Avoid_: selected-but-untested actuator、generic-driver flight claim、continuity-only qualification、unobservable armed state、gate-waived recovery path

**Flight Configuration Release Gate**:
放行某一 Mission Configuration Revision 作為飛行構型的明確整合門檻。它要求 2027 的每一項適用 LRR check 在 Flight Configuration Release Record 中正式關閉、Official GPS Tracker 的 Tracker Ground Verification Record 與 RF coexistence、RF 的 v3 airtime 與實測 link-budget 證據、Flight-Ready Recovery Path、Final-Configuration Fault-Injection Evidence、雙飛控電源／EMI isolation 證據及 Payload storage retention 證據全部完成；任何未解決 TBD 或缺少證據都不可放行。官方的部分項目資格門檻不構成內部飛行安全放寬。
_Avoid_: partial-gate release、16-of-25 shortcut、test-config-as-flight-config、unresolved-TBD waiver、single-discipline sign-off、tracker-gated Arm

**Flight Configuration Release Record**:
證明某一 Flight Configuration Release Gate 已完成的受控證據集合，明確綁定單一 Mission Configuration Revision、Flight Build Identity、適用 LRR 關閉紀錄、Tracker Ground Verification Record 的時間與 RF coexistence 證據，以及 Release Evidence Signatories。專案受版本控制的紀錄是唯一正本；Launch-Day Release Copy 只供當日查核，不可覆寫或取代正本。所有 flight-critical 設定、RF／天線／Official GPS Tracker 配置、Flight Computer 硬軟體版本、Flight-Ready Recovery Path 或 Shared-Enclosure Dual-FC Assembly 的相關變更，以及所引用 qualification evidence 的撤銷或矛盾，都會立即使該紀錄失效，Launch-Day Release Copy 同步標記不可用；由受影響領域 evidence owner 與 Release Gate Coordinator 先完成 Qualification Evidence Impact Assessment，再重跑受影響 gate 並重建整合紀錄。影響範圍未明時紀錄維持失效，任何 release 不得繼續。當 Competition Acceptance Gate 的官方規則、LRR 或 RF 條件在允許的最終更新窗口變更時，必須重新評估影響範圍；任何受影響證據同樣使紀錄失效並重跑對應 gate。紀錄有效至失效條件發生或本次任務結束；發射當日以 Launch-Day Release Validity Check 確認未失效，不因日期變更而自動要求完整重做。它不提供 Flight Computer 的自動 ARM／disarm 控制。
_Avoid_: generic checklist release、cross-revision evidence reuse、hardware-change waiver、release-record-controlled Arm、release-after-unreviewed-RF-change、stale-official-condition release

**Flight Build Identity**:
Flight Configuration Release Record 所綁定的實際飛行組裝件身分集合，至少包含 Main Flight Computer、Backup Flight Computer、Flight-Ready Recovery Path 與 Official GPS Tracker；每一單元均以唯一且可讀的 ID 識別並記入紀錄。即使替換件使用相同設計或版本，任何一個單元的替換都使原有放行紀錄失效，必須對新組裝件重新完成 Flight Configuration Release Gate。
_Avoid_: version-only build identity、same-model substitution waiver、unidentified flight unit、photo-only identity

**Launch-Day Release Validity Check**:
在發射當日確認 Flight Configuration Release Record 未失效的受控地面檢查，逐項核對 Flight Build Identity、Mission Configuration Revision、官方文件狀態、相關故障紀錄與 Official GPS Tracker 狀態，並留下時間戳結果。它不取代任何 gate 或自動驅動 Flight Computer 的 ARM／disarm；若發現失效條件，必須依既有規則重跑對應 gate。
_Avoid_: verbal-only confirmation、date-only expiry、automatic full rerun、release-check-controlled Arm

**Launch-Day Release Copy**:
從受版本控制的 Flight Configuration Release Record 產出的唯讀發射日副本，用於 Launch-Day Release Validity Check 與現場查核。它只呈現已核定的正本內容與證據引用，不能成為修改構型、補寫簽認或取代版本控制正本的途徑。
_Avoid_: editable field copy、paper-only source of truth、launch-day configuration change

**Release Gate Coordinator**:
負責協調 Qualification Evidence Impact Assessment、受影響 gate 重跑與整合 Release Record 重建的角色；它不取代任何 evidence owner、Release Evidence Signatory 或 Flight Computer 的 ARM／recovery authority。
_Avoid_: single-person release approval、coordinator-as-evidence-owner、coordinator-as-flight-authority

**Mission-End Release Renewal**:
取消或中止發射均結束本次任務，下一次任務必須建立新的 Flight Configuration Release Record。只要 Flight Build Identity、Mission Configuration Revision、Competition Acceptance Gate 與對應證據仍然有效，新紀錄可引用既有測試證據；仍須完成新的整合簽認與 Launch-Day Release Validity Check。
_Avoid_: aborted-mission release reuse、uncited historical evidence、mission-end waiver

**Release Evidence Signatories**:
Flight Configuration Release Record 中對其證據範圍負責的三個獨立簽認角色：航電、回收安全、RF／Official GPS Tracker。每個角色都以獨立清單、所屬證據引用與時間戳完成確認，三者皆完成後整合放行才成立；當構型或外部條件變更而重跑受影響 gate 後，三個角色都必須重新確認新的整合紀錄，即使由同一人兼任，也必須分別完成三個角色的確認。單一發射主管或單一領域的簽認不得取代任何缺少的範圍，也不取得 Flight Computer 的 ARM 或 recovery control。
_Avoid_: single-lead release、single-discipline approval、affected-scope-only re-release、one-signature-for-three-scopes、uncited role sign-off、signatory-as-flight-authority

**Local Inhibit Readback**:
Main 與 Backup 各自對本地 recovery-energy inhibit 的獨立讀取與 v3 記錄。它是可觀測的本地 safety evidence，不由 peer 狀態覆蓋。
_Avoid_: Main-only inhibit status、shared inhibit flag、LED-only evidence

**Payload Restart-Storm Qualification**:
以持續 Payload Autonomous Self-Restart 作為最壞可信 Payload 負載，驗證 Reserved Payload Envelope 的電源、熱與 EMI 隔離仍不會影響航電的資格證據。
_Avoid_: nominal-load-only test、finite-sample-only restart test、payload-driven avionics derating

## Ground telemetry

**Independent Ground Transport**:
由單一 RF receiver 與 host serial path 傳入 Ground Station 的 Main 或 Backup telemetry 來源。兩個來源維持分離，並在應用層而非 RF gateway 合併呈現。
_Avoid_: merged radio stream、shared RF gateway

**Avionics Telemetry v3**:
雙飛控的版本化 wire contract，明確表達 Flight Computer identity、boot session、authority 與 recovery evidence。它取代 v2 作為目標架構的 production contract，而 v2 僅保留歷史／相容讀取。
_Avoid_: extended v2、dual-source v2

**Common RF Packet Budget**:
Main 與 Backup 共用的 v3 frame 上限與 transmission rate，依較弱 RF link 的實測 link budget 定義。它不允許任何一方以裁切欄位改變 telemetry 語意。
_Avoid_: per-radio payload variant、best-effort payload

**Frequency-Diverse Backup RF**:
Backup 的 RF 使用與 Main RF candidate 不同的頻段，且在 Competition Acceptance Gate、NCC 適用規範、完整 telemetry v3 airtime、實測 link-budget 與 Official GPS Tracker coexistence gate 全數通過前，其型號及中心頻率維持 TBD。Main 的 920–925 MHz E22 candidate 覆蓋 Official GPS Tracker 的 923.75–924 MHz 運作範圍；它只可在 Main Operational Channel 已固定於此範圍外，且所有 gate 通過後成為飛行構型。它不預設採用 SX1278/433 MHz。
_Avoid_: unverified 433 fallback、same-band backup、tracker-overlap-as-approval、range-only Main configuration

**Main Operational Channel**:
Mission Configuration Revision 中唯一允許 Main RF 使用的離散頻點與相關 waveform／airtime 設定。當採用 920–925 MHz E22 candidate 時，它必須位於 Official GPS Tracker 的 923.75–924 MHz 運作範圍外，經主辦書面條件與 Official GPS Tracker Coexistence Gate 證明後才能凍結；實際頻點維持 TBD。
_Avoid_: full-module-band operation、dynamic frequency selection、tracker-overlap channel、unapproved centre frequency

**Official GPS Tracker Coexistence Gate**:
對 Official GPS Tracker、Main Operational Channel 與 Backup RF candidate 的最終構型驗證門檻。它要求在主辦／NCC 條件下，記錄頻率計畫、airtime、天線隔離、位置回傳、全部 v3 telemetry 與鏈路測試，並證明 tracker 不被本隊 RF 壓制、也不成為飛安控制依賴。
_Avoid_: band-label-only coexistence、tracker-only bench test、unmeasured shared-channel flight、overlap-channel waiver

**Competition Acceptance Gate**:
將某一年度台灣盃正式競賽規則、發射許可審查（LRR）要求與當年度書面 RF 條件，連同對應實測證據，轉化為可放行 flight configuration 的外部資格門檻。2027 基線為 2026-09-14 的 Version 1 規則、設計規範、LRR 與公版 GPS 文件；在規則允許的最終更新窗口內出現的每項變更，都必須重新評估其對 Flight Configuration Release Record 的影響，受影響時重跑對應 gate。它不是以前年度規則或自行推定的器材合規。
_Avoid_: historical-rule compliance、stale-2027-version compliance、assumed competition approval、unreviewed-official-update release

**Student 3K Mission Target**:
以學生 3K 組為設計的目標任務級別，用來設定高度、回收、RF、供電與驗證裕度；2027 Version 1 已要求公版 Pioneer-10K、Official GPS Tracker 與 Additional Mission Payload，但仍不代表已取得參賽或發射資格。
_Avoid_: approved 2027 class、fixed historical 3K requirements、tracker-optional 3K

**Ground-Only Maintenance Link**:
只在 `SAFE`、`READY` 或 Ground Test Session 使用的近距離維護通訊；在進入 `ARMED` 前必須關閉，且不承載 Recovery Authority、recovery command、ARM 或其他飛行關鍵功能。
_Avoid_: flight backup radio、recovery link、in-flight ESP-NOW

**Complete Status Snapshot**:
可獨立判讀的固定長度 v3 binary frame，包含目前的 Main/Backup 身分、各 Flight Computer 感測器最新一筆原始量測及其 timestamp/validity、衍生工程值、健康、flight、authority、channel、Mission Configuration Attestation、GNSS Configuration Attestation 與每類 recovery/fault 的最新結果及 sequence。它不攜帶 Payload-Out-of-Band、high-rate sample window、無界歷史、NMEA 或 register dump；完整歷史由連續 snapshot 在地端與機載儲存重建。
_Avoid_: event-only packet、unbounded history packet、payload telemetry frame

**Mission Configuration Attestation**:
每個 Complete Status Snapshot 所攜帶的固定長度 Mission Configuration Revision ID 與 configuration manifest fingerprint，表示發送端的本地 configuration evidence。它不取代 peer 的獨立驗證，也不攜帶完整 manifest。
_Avoid_: human-readable-version-only、full-manifest-per-packet、peer-trust-only attestation

**GNSS Configuration Attestation**:
每個 Complete Status Snapshot 所攜帶的固定長度 GNSS Expected Configuration Identifier，及 Main、Backup 各自 qualification result。`ARMED` 前的缺失或不一致拒絕 ARM；飛行中的缺失或不一致只記錄為 GNSS health fault，不觸發 GNSS power／MUX 變更，也不阻止合法 recovery。完整設定內容只在本地紀錄中保存。
_Avoid_: Main-only GNSS attestation、full configuration dump per packet、peer-reported-only qualification、pre-arm-only configuration evidence、in-flight MUX reset、GNSS-gated recovery

**GNSS Expected Configuration Identifier**:
由 Main 與 Backup 各自持有的相同 GNSS receiver 預期設定 version／fingerprint，且它是每個 mission-configuration revision 的不可變內容。變更它必須同時更新兩個 Deployable Flight Target 並重新 qualification。Main 在 Wired-Only Safe GNSS Service 後驗證 receiver configuration；Backup 只對可觀測 GNSS output 進行 read-only qualification，不能接收 Main 的結果作為自身證據，也不能寫入 GNSS。
_Avoid_: service-updated expected identifier、Main-provided backup proof、Backup GNSS TX、shared configuration authority

**Mission Configuration Revision**:
識別某次 mission 所用 immutable configuration 集合的版本。它涵蓋所有 flight-critical settings、Recovery policy、Avionics Telemetry contract／revision、GNSS Expected Configuration Identifier 與 Main／Backup Deployable Flight Target identity，但排除所有 Payload setting、Payload Restart Record 與 Payload health。Main 與 Backup 各自持有，更新它必須同步更新兩個 Deployable Flight Target。
_Avoid_: Main-only configuration revision、mutable in-flight configuration、GNSS-only revision、payload-inclusive revision

**Mission Configuration Match**:
Main 與 Backup 的 Mission Configuration Revision 必須完全相同，且各自 GNSS Expected Configuration Identifier 一致的 ARM precondition。任一不符都拒絕 ARM，不由任一 Flight Computer 或 Ground Station override。
_Avoid_: Main-authoritative revision、GNSS-only revision match、override mismatch

**Flight Configuration Mismatch Evidence**:
在 `ARMED` 後偵測到 Main／Backup Mission Configuration Revision 或其 GNSS Expected Configuration Identifier 不一致時產生的強 Main-failure evidence。若 Backup 的本地 Mission Configuration Attestation 無效，Backup 立即不再 Recovery-Capable；僅在 Backup 本地 attestation 有效而 Main mismatch 時，此 evidence 才可與其他 stateful Main Failure Model evidence 合併判定。它會成為 Configuration Mismatch Latch、記錄於每個 Complete Status Snapshot，不能單獨 transfer Recovery Authority。
_Avoid_: mismatch-only takeover、revision-invalid backup takeover、telemetry-only mismatch、in-flight configuration rewrite

**Mission Configuration Validation Cadence**:
Main 與 Backup 各自在開機與每次 ARM request 前驗證本地 Mission Configuration Revision 的規則；進入 flight 後仍持續比對 peer Mission Configuration Attestation，並在每個 Complete Status Snapshot 送出本地 evidence。
_Avoid_: arm-only validation、Ground-Station-only validation、static preflight evidence

**Configuration Mismatch Latch**:
第一次 Flight Configuration Mismatch Evidence 出現後維持至 mission end 的任務鎖定證據。後續 peer attestation 一致只構成額外觀測，不能清除此 latch 或移除既有 Main Failure Model evidence。
_Avoid_: auto-cleared mismatch、Ground-cleared mismatch、latest-sample-only evidence

**Peer Attestation Freshness**:
peer Mission Configuration Attestation 是否在既有 peer communication／liveness 預期內新鮮可用的狀態。stale 或 missing attestation 屬 communication／liveness evidence，由既有 Main Failure Model 處理；它不是 Flight Configuration Mismatch Evidence，且不影響 Backup 的本地 configuration validity。
_Avoid_: stale-equals-mismatch、ignored stale attestation、peer-staleness invalidates local backup
