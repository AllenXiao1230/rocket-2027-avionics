# Lock payload storage to append-only at ARMED

At `ARMED`, Payload-Owned Storage prohibits erase, format, and configuration changes until mission end, while allowing append-only Payload Restart Records. This preserves mission diagnostics through unrestricted Payload Autonomous Self-Restart without allowing a reset to remove earlier evidence.
