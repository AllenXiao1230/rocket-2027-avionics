# Keep payload restart records in a circular log

Payload Restart Records are retained in a Payload-Owned Storage circular log: the newest N fixed-length self-validating records are preserved, while a monotonic total restart count and overflow flag retain evidence of events older than the finite log. Incomplete or invalid records are ignored. N remains TBD, so unrestricted Payload Autonomous Self-Restart does not require impossible unbounded storage.
