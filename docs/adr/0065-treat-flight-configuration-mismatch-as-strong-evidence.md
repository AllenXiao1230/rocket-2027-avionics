# Treat flight configuration mismatch as strong evidence

An `ARMED`-state mismatch of Main and Backup Mission Configuration Revision or GNSS Expected Configuration Identifier is Flight Configuration Mismatch Evidence: a mission-latched strong input to the stateful Main Failure Model only when Backup's own Mission Configuration Attestation remains valid. A Backup with invalid local configuration is not Recovery-Capable; later matching peer evidence does not clear the mismatch. The evidence is recorded in v3 but cannot independently transfer Recovery Authority.
