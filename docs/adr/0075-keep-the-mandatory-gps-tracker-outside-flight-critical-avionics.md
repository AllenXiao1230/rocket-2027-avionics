# Keep the mandatory GPS tracker outside flight-critical avionics

The 2027 Student 3K official GPS tracker must transmit location and be demonstrated during launch-permit review, while the Additional Mission Payload is intentionally RF-silent and Payload-Out-of-Band in flight. We therefore keep the tracker as a separately powered, externally activated, mounted and RF-qualified competition system rather than making it a v3 field or a dependency of Flight Computer, Recovery Authority or recovery. During launch preparation, ground personnel create its Tracker Ground Verification Record independently through the tracker’s own ground receiving/display equipment.

## Consequences

The tracker receives its own power, external activation interface, coexistence evidence with both flight radios, and independently recorded location demonstration. If its position return fails before launch, ground preparation stops until the fault is resolved and a new Tracker Ground Verification Record and Flight Configuration Release Record are completed. The tracker cannot command, vote on, power, authorize or delay ARM, or substitute for flight-critical avionics.
