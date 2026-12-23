# Isolate the self-powered Additional Mission Payload

The 2027 Additional Mission Payload is finalized (parent-repo decisions dated 2026-11-23 through 2026-12-21) as a **tapered POF (plastic optical fiber) evanescent-wave intensity-modulation fin-vibration payload** (not FBG), using two `Broadcom AFBR-S10TR001Z` (650 nm) optical channels (measurement + reference), an external `TI ADS7253` (12-bit dual synchronous, 1 MSPS, SPI), its own `ICM-42688-P` for independent liftoff detection, an independent microSD card, an independent **1S2P 18650** battery pack, and a physical power switch (`C&K 7101K2ZBE`, replacing the earlier reed-switch plan).

Because the payload is fully **self-powered and self-triggered**, avionics provides **no power rail and no data/control connection** to the payload. The payload compartment is unsealed, with individual waterproof protection per unit (conformal-coated POF board using `MG Chemicals 419D` and `3M DP490` potting where required).

## Consequences

The payload cannot backfeed, reset, block or command either Flight Computer, Recovery Authority or any recovery path, and remains strictly `Payload-Out-of-Band` (ADR-0033) with zero in-flight RF transmission. Any future revision requesting avionics power or data coupling requires a new ADR and full isolation/fault-injection qualification.
