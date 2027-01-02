# Latch Backup recovery authority in independent hardware

> Rev2 scope update: [ADR-0078](0078-independent-local-drogue-requests.md) supersedes the takeover prerequisite for the two independent drogue paths. Rev3 shared-resource arbitration remains open.

Backup recovery authority will be granted only through a mission-latched hardware arbitration state after confirmed Main failure, Backup recovery capability and valid ARM/interlock conditions. Main reboot, either firmware alone and Ground Station cannot reset or directly grant this authority.
