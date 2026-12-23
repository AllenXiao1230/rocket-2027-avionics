# Lock payload power at ARMED

Payload power state may be configured only in `SAFE` and `READY` (before `ARMED`), then remains locked at `ARMED` until mission end. Neither Flight Computer nor Ground Station can switch payload power in flight, and payload power state never affects flight-critical logic.

Under the finalized 2027 self-powered POF payload baseline (ADR-0030), avionics provides no switched power rail or control line to the payload; this lock is enforced by complete electrical separation together with launch-day SOP (no actuation of the payload physical switch `C&K 7101K2ZBE` after `ARMED`). If any future revision reintroduces an avionics-supplied payload rail via a new ADR, the same `ARMED` lock applies.

## Consequences

Payload faults are isolated mission-data failures. Payload power policy does not provide an in-flight command or reset path around the Ground Command Window.
