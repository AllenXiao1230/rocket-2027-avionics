# Limit shared GNSS receiver service to SAFE

Shared GNSS receiver configuration changes require an explicit authenticated service action in `SAFE`; service may configure the receiver only to the immutable GNSS Expected Configuration Identifier. `READY` permits diagnosis and rereading only. Under Q70, GNSS power and the Main-priority/Backup-standby MUX remain automatic hardware behavior and are not service-controlled. Backup remains read-only and `ARMED` retains the receiver-configuration lock.

## Consequences

An invalid GNSS qualification in `READY` blocks ARM rather than triggering automatic recovery action. A failed GNSS service transaction remains in `SAFE`, invalidates prior qualification, and requires a fresh authenticated service session; the operator must then repeat qualification.
