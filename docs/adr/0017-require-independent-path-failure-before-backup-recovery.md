# Require independent path failure before Backup recovery

> Rev2 scope update: [ADR-0078](0078-independent-local-drogue-requests.md) supersedes the takeover prerequisite for the two independent drogue paths. Rev3 shared-resource arbitration remains open.

An unconfirmed recovery effect does not itself cause Backup to execute the corresponding channel. Backup may use its independent path only after independent Main-path failure evidence, confirmed Main failure, Backup recovery capability and granted Backup Recovery Authority are all present.
