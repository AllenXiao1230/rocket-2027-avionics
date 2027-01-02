# Use independent 2S power domains

> 2027-01-02　Rev2 供電改依 [ADR-0079](../adr/0079-rev2-power.md)。下文保留原版紀錄，舊網表與檢查結果不適用於本次修改。

Main and Backup will each use an independent 2S 18650 pack with its own charger and PowerPath, BMS, NTC, XT30 and downstream rails. A shared battery pack or rail is excluded to preserve fault-domain independence and the target endurance model.
