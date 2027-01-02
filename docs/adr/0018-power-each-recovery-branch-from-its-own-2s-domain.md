# Power each Recovery branch from its own 2S domain

> 2027-01-02　Rev2 供電改依 [ADR-0079](../adr/0079-rev2-power.md)。下文保留原版紀錄，舊網表與檢查結果不適用於本次修改。

Main and Backup recovery drivers will draw only from their respective protected 2S power domains. No shared recovery battery or flight-core rail is permitted; recovery voltage, branch protection and driver topology remain validation-gated TBDs.
