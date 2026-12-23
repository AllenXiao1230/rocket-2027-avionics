# Use a provisionally inhibited Recovery Driver until release paths are qualified

The team recovery baseline (parent-repo decisions dated 2026-11-17 through 2026-12-21) has selected candidate mechanisms for both stages:

- **Drogue (1.10 m diameter, ~1.0 s post-apogee)**: two `DSSERVO DS3218MG 270°` servos driving CO₂ release mechanisms via 40T:40T (`KHK DS1-40`) gears (0.48 s per stage, 0.96 s total). Servo supply is 4.8–6.8 V (stall 1.8 A @ 5 V / 2.2 A @ 6.8 V; stall >1 s risks overheating). The mechanism carries a remove-before-flight pin and is governed under Annex 3 §4.6 and §4.6.8 as both a mechanical device and a pressure vessel.
- **Main (300 m AGL target, dual-barometer-invalid timed fallback 125 s)**: two independent thermal-wire fuse-cutter trigger systems on a single retention cord (team-internal classification under Annex 3 §4.6.1 as non-energy-storage with no remove-before-flight pin; pending official review).

While final electrical integration, channel ownership, protection circuits and qualification evidence remain incomplete, the avionics design keeps any generic Recovery Driver and actuator terminal behind an independent hardware inhibit, with no flight-ready declaration.

## Consequences

Driver topology updates still required before moving past provisional inhibit include:

- Regulation from the 2S Li-Ion domain (6.0–8.4 V) down to ≤6.8 V with ≥2.2 A per servo for the drogue driver, plus stall timeout cutoff.
- Explicit mapping of Main/Backup flight computers to the two drogue CO₂ servos and confirmation of whether avionics monitors or actuates the independent main fuse-cutter boards.
- Preserving independent hardware inhibit and pre-arm readback until final HIL and fault-injection evidence satisfy `Flight-Ready Recovery Path` (ADR-0073) and channel independence (ADR-0077).

Until those gates pass, `Non-Actuating Driver Bring-Up` remains limited to passive electrical integrity, hardware-inhibit readback and telemetry observability; Ground Test Session authorization cannot bypass the physical inhibit.
