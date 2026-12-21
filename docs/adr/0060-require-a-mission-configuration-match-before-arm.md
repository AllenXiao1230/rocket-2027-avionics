# Require a mission configuration match before ARM

Main and Backup must hold exactly the same Mission Configuration Revision, including matching GNSS Expected Configuration Identifier, before `ARMED`. Any mismatch rejects ARM and cannot be overridden by a Flight Computer or Ground Station, preventing the two independent fault domains from flying under different mission assumptions.
