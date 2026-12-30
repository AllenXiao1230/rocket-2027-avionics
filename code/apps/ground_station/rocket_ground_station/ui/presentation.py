"""Pure presentation helpers shared by Qt widgets and headless tests."""

from __future__ import annotations

import sys
from importlib.util import find_spec
from pathlib import Path

if find_spec("rocket_protocol") is None:
    for parent in Path(__file__).resolve().parents:
        candidate = parent / "protocol" / "python"
        if (candidate / "rocket_protocol").is_dir():
            sys.path.insert(0, str(candidate))
            break

from rocket_protocol import (
    V3_BUILD_SAFETY_MODE_FLIGHT_LIVE,
    V3_BUILD_SAFETY_MODE_GROUND_TEST,
    V3_BUILD_SAFETY_MODE_OBSERVE_ONLY,
    V3_CHANNEL_STATE_AVAILABLE,
    V3_CHANNEL_STATE_COMMAND_EXECUTED,
    V3_CHANNEL_STATE_INHIBITED,
    V3_CHANNEL_STATE_LOCKED_OUT,
    V3_CHANNEL_STATE_REQUESTED,
    V3_FAULT_BARO,
    V3_FAULT_BATTERY_LOW,
    V3_FAULT_BROWNOUT,
    V3_FAULT_CFG_MISMATCH_LATCH,
    V3_FAULT_FIFO_OVERRUN,
    V3_FAULT_GNSS,
    V3_FAULT_I2C_CONFLICT,
    V3_FAULT_IMU,
    V3_FAULT_INHIBIT_FAULT,
    V3_FAULT_IO_EXPANDER,
    V3_FAULT_LORA,
    V3_FAULT_MAG,
    V3_FAULT_PEER_STALE,
    V3_FAULT_SD,
    V3_FAULT_SENSOR_SATURATED,
    V3_FAULT_SERVO_STALL,
    V3_FLIGHT_STATE_ARMED,
    V3_FLIGHT_STATE_ASCENT,
    V3_GNSS_QUAL_BACKUP_QUALIFIED,
    V3_GNSS_QUAL_CFG_MISMATCH,
    V3_GNSS_QUAL_LOCKED,
    V3_GNSS_QUAL_MAIN_QUALIFIED,
    V3_HEADING_SOURCE_GNSS_COURSE,
    V3_HEADING_SOURCE_MAGNETIC,
    V3_HEADING_SOURCE_NONE,
    V3_HEADING_SOURCE_RELATIVE_YAW,
    V3_INHIBIT_BACKUP_NOT_CAPABLE,
    V3_INHIBIT_BATTERY_NOT_READY,
    V3_INHIBIT_CHANNEL_LOCKED_OUT,
    V3_INHIBIT_CONFIG_MISMATCH,
    V3_INHIBIT_CONTINUITY_UNKNOWN,
    V3_INHIBIT_ESPNOW_ACTIVE,
    V3_INHIBIT_FATAL_FAULT,
    V3_INHIBIT_FRESH_AUTH_REQUIRED,
    V3_INHIBIT_GNSS_UNQUALIFIED,
    V3_INHIBIT_GROUND_TEST_ONLY,
    V3_INHIBIT_OBSERVE_ONLY_BUILD,
    V3_INHIBIT_PEER_INHIBIT_MISMATCH,
    V3_INHIBIT_PHYSICAL_SAFE_ASSERTED,
    V3_INHIBIT_POST_LAUNCH_LOCKOUT,
    V3_INHIBIT_SOFTWARE_NOT_ARMED,
)

from rocket_ground_station.application.flight_state import (
    FlightState,
    coerce_flight_state,
)
from rocket_ground_station.application.models import TelemetrySnapshot

UNKNOWN_STATE_TEXT = "UNKNOWN"
UNAVAILABLE_TEXT = "---"

BADGE_STYLES: dict[str, str] = {
    "ok": (
        "background-color: #1e6b3a; color: #ffffff; "
        "padding: 2px 8px; border-radius: 4px; font-weight: bold;"
    ),
    "warn": (
        "background-color: #b26a00; color: #ffffff; "
        "padding: 2px 8px; border-radius: 4px; font-weight: bold;"
    ),
    "fault": (
        "background-color: #a61d24; color: #ffffff; "
        "padding: 2px 8px; border-radius: 4px; font-weight: bold;"
    ),
    "neutral": (
        "background-color: #455a64; color: #ffffff; "
        "padding: 2px 8px; border-radius: 4px; font-weight: bold;"
    ),
}

_V3_FAULT_LABELS = (
    (V3_FAULT_IMU, "IMU"),
    (V3_FAULT_BARO, "BARO"),
    (V3_FAULT_MAG, "MAG"),
    (V3_FAULT_GNSS, "GNSS"),
    (V3_FAULT_SD, "SD"),
    (V3_FAULT_LORA, "LORA"),
    (V3_FAULT_I2C_CONFLICT, "I2C_CONFLICT"),
    (V3_FAULT_PEER_STALE, "PEER_STALE"),
    (V3_FAULT_CFG_MISMATCH_LATCH, "CFG_MISMATCH"),
    (V3_FAULT_INHIBIT_FAULT, "INHIBIT_FAULT"),
    (V3_FAULT_BROWNOUT, "BROWNOUT"),
    (V3_FAULT_SERVO_STALL, "SERVO_STALL"),
    (V3_FAULT_IO_EXPANDER, "IOEXP"),
    (V3_FAULT_SENSOR_SATURATED, "SAT"),
    (V3_FAULT_FIFO_OVERRUN, "FIFO_OVR"),
    (V3_FAULT_BATTERY_LOW, "BATT_LOW"),
)

_V3_INHIBIT_LABELS = (
    (V3_INHIBIT_OBSERVE_ONLY_BUILD, "OBS_ONLY"),
    (V3_INHIBIT_SOFTWARE_NOT_ARMED, "NOT_ARMED"),
    (V3_INHIBIT_PHYSICAL_SAFE_ASSERTED, "PHYS_SAFE"),
    (V3_INHIBIT_PEER_INHIBIT_MISMATCH, "PEER_MISMATCH"),
    (V3_INHIBIT_CONFIG_MISMATCH, "CFG_MISMATCH"),
    (V3_INHIBIT_GNSS_UNQUALIFIED, "GNSS_UNQUAL"),
    (V3_INHIBIT_ESPNOW_ACTIVE, "ESPNOW_ON"),
    (V3_INHIBIT_FRESH_AUTH_REQUIRED, "FRESH_AUTH"),
    (V3_INHIBIT_FATAL_FAULT, "FATAL_FAULT"),
    (V3_INHIBIT_GROUND_TEST_ONLY, "GROUND_TEST"),
    (V3_INHIBIT_CHANNEL_LOCKED_OUT, "LOCKED_OUT"),
    (V3_INHIBIT_BATTERY_NOT_READY, "BATT_NOT_RDY"),
    (V3_INHIBIT_POST_LAUNCH_LOCKOUT, "POST_LAUNCH"),
    (V3_INHIBIT_BACKUP_NOT_CAPABLE, "BKP_UNCAP"),
    (V3_INHIBIT_CONTINUITY_UNKNOWN, "CONT_UNK"),
)

_BUILD_MODE_MAP = {
    V3_BUILD_SAFETY_MODE_OBSERVE_ONLY: ("OBSERVE_ONLY", "neutral"),
    V3_BUILD_SAFETY_MODE_GROUND_TEST: ("GROUND_TEST", "warn"),
    V3_BUILD_SAFETY_MODE_FLIGHT_LIVE: ("FLIGHT_LIVE", "fault"),
}

_CH_STATE_MAP = {
    V3_CHANNEL_STATE_INHIBITED: ("INHIBITED", "neutral"),
    V3_CHANNEL_STATE_AVAILABLE: ("AVAILABLE", "warn"),
    V3_CHANNEL_STATE_REQUESTED: ("REQUESTED", "warn"),
    V3_CHANNEL_STATE_COMMAND_EXECUTED: ("COMMAND_EXECUTED", "ok"),
    V3_CHANNEL_STATE_LOCKED_OUT: ("LOCKED_OUT", "ok"),
}

_HEADING_SOURCE_MAP = {
    V3_HEADING_SOURCE_NONE: ("NONE", "neutral"),
    V3_HEADING_SOURCE_RELATIVE_YAW: ("RELATIVE_YAW", "warn"),
    V3_HEADING_SOURCE_MAGNETIC: ("MAGNETIC", "ok"),
    V3_HEADING_SOURCE_GNSS_COURSE: ("GNSS_COURSE", "ok"),
}


def format_heading_source(value: int) -> tuple[str, str]:
    return _HEADING_SOURCE_MAP.get(value, (f"HDG({value})", "neutral"))


def badge_stylesheet(level: str) -> str:
    return BADGE_STYLES.get(level, BADGE_STYLES["neutral"])


def decode_v3_fault_flags(mask: int) -> str:
    if mask == 0:
        return "OK"
    labels = [name for bit, name in _V3_FAULT_LABELS if mask & bit]
    return " | ".join(labels) if labels else f"0x{mask:04X}"


def decode_v3_inhibit_bits(mask: int) -> str:
    if mask == 0:
        return "NONE"
    labels = [name for bit, name in _V3_INHIBIT_LABELS if mask & bit]
    return " | ".join(labels) if labels else f"0x{mask:04X}"


def _gnss_qual_badge(qual_flags: int) -> tuple[str, str]:
    main_ok = bool(qual_flags & V3_GNSS_QUAL_MAIN_QUALIFIED)
    bkp_ok = bool(qual_flags & V3_GNSS_QUAL_BACKUP_QUALIFIED)
    mismatch = bool(qual_flags & V3_GNSS_QUAL_CFG_MISMATCH)
    locked = bool(qual_flags & V3_GNSS_QUAL_LOCKED)
    lock_tag = " [LOCKED]" if locked else ""
    if mismatch:
        return (f"MISMATCH{lock_tag}", "fault")
    if main_ok and bkp_ok:
        return (f"MAIN+BKP OK{lock_tag}", "ok")
    if main_ok or bkp_ok:
        side = "MAIN" if main_ok else "BKP"
        return (f"{side} ONLY{lock_tag}", "warn")
    return (f"UNQUALIFIED{lock_tag}", "fault")


def evaluate_dual_fc_badges(snapshot: TelemetrySnapshot) -> dict[str, tuple[str, str]]:
    """Compute traffic-light (text, level) badges for a Dual-FC v3 snapshot."""

    v3 = snapshot.v3
    if v3 is None:
        return {}

    build_badge = _BUILD_MODE_MAP.get(
        v3.build_safety_mode, (f"MODE({v3.build_safety_mode})", "neutral")
    )
    main_drogue = _CH_STATE_MAP.get(
        v3.drogue_ch_state, (f"CH({v3.drogue_ch_state})", "neutral")
    )
    main_faults = (
        ("OK", "ok")
        if v3.fault_flags == 0
        else (decode_v3_fault_flags(v3.fault_flags), "fault")
    )
    gnss_qual = _gnss_qual_badge(v3.gnss_qual_flags)
    heading_src = format_heading_source(v3.heading_source)

    if v3.cfg_mismatch_latch:
        cfg_attest = (f"rev={v3.mission_cfg_rev} MISMATCH LATCH", "fault")
    elif v3.peer is not None and v3.peer.present and v3.peer.cfg_match:
        cfg_attest = (f"rev={v3.mission_cfg_rev} MATCH", "ok")
    else:
        cfg_attest = (f"rev={v3.mission_cfg_rev} UNVERIFIED", "warn")

    # Per 2026-12-30 avionics#25 decision: ESP-NOW stays active through ARMED
    # and MUST shut down at LAUNCH_CONFIRMED (>= ASCENT).
    if not v3.espnow_active:
        espnow_badge = ("OFF", "ok")
    elif v3.flight_state_raw >= V3_FLIGHT_STATE_ASCENT:
        espnow_badge = ("ON (FLIGHT VIOLATION)", "fault")
    elif v3.flight_state_raw == V3_FLIGHT_STATE_ARMED:
        espnow_badge = ("ON (PAD/ARMED)", "warn")
    else:
        espnow_badge = ("ON (PAD)", "warn")

    peer = v3.peer
    if peer is None or not peer.present:
        peer_link = ("ABSENT / STALE", "fault")
        peer_drogue = (UNAVAILABLE_TEXT, "neutral")
        peer_faults = (UNAVAILABLE_TEXT, "neutral")
        peer_cfg = (UNAVAILABLE_TEXT, "neutral")
        peer_gnss = (UNAVAILABLE_TEXT, "neutral")
    else:
        age_txt = "STALE" if peer.age_ms is None else f"{peer.age_ms} ms"
        peer_link = (f"FRESH ({age_txt})", "ok") if peer.fresh else (f"STALE ({age_txt})", "fault")
        peer_drogue = _CH_STATE_MAP.get(
            peer.drogue_ch_state, (f"CH({peer.drogue_ch_state})", "neutral")
        )
        peer_faults = (
            ("OK", "ok")
            if peer.fault_flags == 0
            else (decode_v3_fault_flags(peer.fault_flags), "fault")
        )
        peer_cfg = (
            (f"rev={peer.cfg_rev} MATCH", "ok")
            if peer.cfg_match
            else (f"rev={peer.cfg_rev} MISMATCH", "fault")
        )
        peer_gnss = (
            (f"0x{peer.gnss_qual_flags:02X} MATCH", "ok")
            if peer.gnss_match
            else (f"0x{peer.gnss_qual_flags:02X} MISMATCH", "warn")
        )

    return {
        "build_mode": build_badge,
        "main_drogue": main_drogue,
        "main_faults": main_faults,
        "gnss_qual": gnss_qual,
        "heading_src": heading_src,
        "cfg_attest": cfg_attest,
        "espnow": espnow_badge,
        "peer_link": peer_link,
        "peer_drogue": peer_drogue,
        "peer_faults": peer_faults,
        "peer_cfg": peer_cfg,
        "peer_gnss": peer_gnss,
    }


def normalized_flight_state(value: object) -> FlightState | None:
    """Return a known flight state; unknown or invalid values become ``None``."""

    return coerce_flight_state(value)


def flight_state_name(value: object) -> str:
    """Return the operator-facing enum name without inventing an initial state."""

    state = normalized_flight_state(value)
    return UNKNOWN_STATE_TEXT if state is None else state.name


def format_optional(value: object, format_string: str) -> str:
    """Format a measurement or render the common unavailable marker."""

    if value is None:
        return UNAVAILABLE_TEXT
    try:
        return format_string.format(value)
    except (TypeError, ValueError):
        return UNAVAILABLE_TEXT


def speed_altitude_texts(
    gps_speed: object,
    baro_speed: object,
    gps_altitude: object,
    baro_altitude: object,
) -> tuple[str, str, str, str]:
    """Build the four speed/altitude labels without fabricating zeroes."""

    return (
        format_optional(gps_speed, "{:.2f}"),
        format_optional(baro_speed, "{:.2f}"),
        format_optional(gps_altitude, "{:.1f}"),
        format_optional(baro_altitude, "{:.1f}"),
    )
