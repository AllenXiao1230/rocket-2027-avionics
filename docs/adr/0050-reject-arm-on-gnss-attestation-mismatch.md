# Reject ARM on GNSS attestation mismatch

A missing or inconsistent GNSS Configuration Attestation between Main and Backup rejects ARM. If the condition arises in flight, it is recorded as a GNSS health fault only: no GNSS power or MUX action is taken, and GNSS-Optional Recovery Capability remains intact.
