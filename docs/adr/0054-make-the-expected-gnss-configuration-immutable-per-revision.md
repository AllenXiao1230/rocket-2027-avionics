# Make the expected GNSS configuration immutable per revision

The GNSS Expected Configuration Identifier is immutable for each mission-configuration revision. Changing it requires updating both Deployable Flight Targets and repeating Main and Backup qualification; Wired-Only Safe GNSS Service may configure the receiver to that identifier but cannot change the expected identifier itself.
