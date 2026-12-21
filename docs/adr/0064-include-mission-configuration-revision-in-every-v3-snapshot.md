# Include mission configuration revision in every v3 snapshot

Every Complete Status Snapshot includes Mission Configuration Attestation: the fixed-length Mission Configuration Revision ID and configuration manifest fingerprint, alongside GNSS Configuration Attestation. This preserves independent interpretation of each binary telemetry packet by exposing the flight-critical configuration context without adding Payload-Out-of-Band information or a complete manifest.
