# Require a fresh SAFE service session after GNSS failure

Any GNSS receiver write or Main verification failure invalidates the complete Wired-Only Safe GNSS Service transaction. The system remains `SAFE`, discards earlier qualification, and requires a new authenticated service session before attempting the complete configuration and qualification flow again.
