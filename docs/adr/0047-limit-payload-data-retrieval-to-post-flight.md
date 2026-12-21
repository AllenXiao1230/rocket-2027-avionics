# Limit payload data retrieval to post-flight

Payload data, including Payload Restart Records, are retrieved only by removing Removable Payload Storage after `LANDED` and after the Keyed Safe/Arm Interface returns to physical safe/hardware-inhibit. The Payload has no in-flight RF transmission or reception, avoiding a new RF, airtime, interference, external power injection, Flight Computer data path, or command path while preserving the Payload-Out-of-Band boundary.
