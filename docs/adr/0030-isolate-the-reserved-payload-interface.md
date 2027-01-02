# Isolate the self-powered Additional Mission Payload

## 2027-01-02 update · [#45](https://github.com/AllenXiao1230/rocket-2027-avionics/issues/45)

Codex（蕭瑄叡）. The avionics lead confirmed a separate 1S2P payload pack with two 18650 cells.
Cell model and usable energy await inventory and measurement. The main payload board uses one optical source,
two receivers and the ADS8353IPW. It boots on connection without the earlier physical switch.
Ground ESP-NOW on channel 1 requires VP-26 qualification. Disable RF on local liftoff and keep it off across in-flight resets.
The target READY duty cycle is one second of acquisition every ten seconds. LAUNCH_READY samples continuously.
See the [power estimates](https://github.com/Jack6Zheng/rocafarocket/blob/main/航電暨酬載組/航電暨酬載組_POF電路板設計電源附件_20261123.md).
These decisions supersede the conflicting details below. Payload power and flight computer wiring remain separate.

## Original decision

The 2027 Additional Mission Payload is finalized (parent-repo decisions dated 2026-11-23 through 2026-12-21) as a **tapered POF (plastic optical fiber) evanescent-wave intensity-modulation fin-vibration payload** (not FBG), using two `Broadcom AFBR-S10TR001Z` (650 nm) optical channels (measurement + reference), an external `TI ADS7253` (12-bit dual synchronous, 1 MSPS, SPI), its own `ICM-42688-P` for independent liftoff detection, an independent microSD card, an independent **1S2P 18650** battery pack, and a physical power switch (`C&K 7101K2ZBE`, replacing the earlier reed-switch plan).

Because the payload is fully **self-powered and self-triggered**, avionics provides **no power rail and no data/control connection** to the payload. The payload compartment is unsealed, with individual waterproof protection per unit (conformal-coated POF board using `MG Chemicals 419D` and `3M DP490` potting where required).

## Consequences

The payload cannot backfeed, reset, block or command either Flight Computer, Recovery Authority or any recovery path, and remains strictly `Payload-Out-of-Band` (ADR-0033) with zero in-flight RF transmission. Any future revision requesting avionics power or data coupling requires a new ADR and full isolation/fault-injection qualification.
