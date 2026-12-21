# Lock the shared GNSS receiver configuration at ARMED

The shared GNSS receiver configuration may be established in `SAFE`, then locks when the mission enters `ARMED`; `READY` permits only diagnosis and rereading. GNSS power and the Main-priority/Backup-standby MUX remain automatic hardware behavior under Q70, so neither Flight Computer performs an in-flight GNSS reset, power change, or MUX change. Because Backup is GNSS-Optional Recovery-Capable, this avoids creating a shared in-flight switching fault without blocking lawful recovery.

## Consequences

GNSS degradation after `ARMED` is telemetry and recovery-search evidence, not an automatic control action. Pre-arm checks must reject an invalid intended receiver configuration while leaving recovery independence intact.
