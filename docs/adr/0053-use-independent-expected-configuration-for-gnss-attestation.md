# Use independent expected configuration for GNSS attestation

Main and Backup each hold the same GNSS Expected Configuration Identifier. Main verifies receiver configuration after wired SAFE service; Backup uses only read-only observation of GNSS output to qualify against that expected identifier, never accepting Main's result as its own evidence or gaining a GNSS write path.
