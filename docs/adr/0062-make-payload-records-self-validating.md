# Make payload records self-validating

Each fixed-length Payload Restart Record includes a sequence and checksum so post-flight analysis ignores incomplete or corrupt writes caused by a restart or storage interruption. This preserves diagnostic usefulness without moving Payload-Out-of-Band evidence into Avionics Telemetry v3.
