# Validate mission configuration throughout the mission

Main and Backup independently validate their local Mission Configuration Revision at boot and before every ARM request. During flight they continue comparing peer Mission Configuration Attestation and include their own evidence in every v3 snapshot, so a reset or later configuration fault becomes observable safety evidence.
