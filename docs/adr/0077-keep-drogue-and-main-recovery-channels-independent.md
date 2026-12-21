# Keep Drogue and Main recovery channels independent

Drogue and Main may use the same recovery technology, but each channel retains independent recovery energy, driver/inhibit path and qualification evidence. This prevents common active recovery paths and evidence-by-analogy from being mistaken for independent qualification.

## Consequences

The Recovery Channel Selection Matrix evaluates the two channels separately. A critical failure of Competition Recovery Safety State compatibility or HIL feasibility eliminates only the affected channel candidate and records the evidence; an altered design becomes a new Candidate ID rather than overwriting that history. A result from one channel may be cited as background, but never substitutes for the other channel’s own measurement and qualification evidence.
