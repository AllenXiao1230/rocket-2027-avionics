# Restrict SAFE GNSS service to the wired port

Shared GNSS receiver configuration changes require `SAFE`, an authenticated service action, the physical wired service port, and Service Inhibit Consistency. This deliberately excludes RF and the Ground-Only Maintenance Link from changing the sole shared avionics component; GNSS power and the Main-priority/Backup-standby MUX remain automatic hardware behavior under Q70.

## Consequences

`READY` remains diagnostic-only and `ARMED` remains receiver-configuration-locked. A field operator needing to configure the receiver to the immutable GNSS Expected Configuration Identifier must attach the wired port and return the system to `SAFE` before repeating GNSS Pre-Arm Qualification. A failed transaction requires a fresh service session and cannot be retried automatically in `READY`.
