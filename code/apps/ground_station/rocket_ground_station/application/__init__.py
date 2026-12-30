"""Pure application services for the rocket ground station.

This package deliberately has no GUI or serial-port dependencies.  Transport
code supplies byte chunks to :class:`TelemetryPipeline`; UI code consumes the
typed snapshots returned by it.
"""

from .command_v3_client import (
    ActiveChallenge,
    CommandV3Client,
    DualAckReport,
    convert_v3_bin_to_csv,
    decode_reject_bits,
    load_psk_bytes,
)
from .flight_state import (
    ErrorBit,
    FlightState,
    coerce_flight_state,
    decode_error,
    decode_state,
)
from .mission_clock import MissionClock
from .models import (
    DualFcV3Metadata,
    EspNowMaintReply,
    PeerEmbeddedSummary,
    PipelineDiagnostics,
    TelemetrySnapshot,
)
from .telemetry_pipeline import TelemetryPipeline

__all__ = [
    "ActiveChallenge",
    "CommandV3Client",
    "DualAckReport",
    "DualFcV3Metadata",
    "ErrorBit",
    "EspNowMaintReply",
    "FlightState",
    "MissionClock",
    "PeerEmbeddedSummary",
    "PipelineDiagnostics",
    "TelemetryPipeline",
    "TelemetrySnapshot",
    "coerce_flight_state",
    "convert_v3_bin_to_csv",
    "decode_error",
    "decode_reject_bits",
    "decode_state",
    "load_psk_bytes",
]
