"""Pure Python Command v3 Challenge-Response client and v3 SD log converter helper."""

from __future__ import annotations

import csv
import struct
import sys
from dataclasses import dataclass
from importlib.util import find_spec
from pathlib import Path

if find_spec("rocket_protocol") is None:
    for parent in Path(__file__).resolve().parents:
        candidate = parent / "protocol" / "python"
        if (candidate / "rocket_protocol").is_dir():
            sys.path.insert(0, str(candidate))
            break

from rocket_protocol import (
    CMD_V3_ACK_STATUS_ACCEPTED,
    CMD_V3_ACK_STATUS_PENDING,
    CMD_V3_ACK_STATUS_REJECTED,
    CMD_V3_ACK_STATUS_TIMEOUT,
    CMD_V3_CMD_CODE_ARM_REQUEST,
    CMD_V3_CMD_CODE_CAL_READ,
    CMD_V3_CMD_CODE_DISARM_REQUEST,
    CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE,
    CMD_V3_CMD_CODE_MAINT_DIAG_PEEK,
    CMD_V3_REJECT_BAD_CRC,
    CMD_V3_REJECT_BAD_MAC,
    CMD_V3_REJECT_BAD_SESSION,
    CMD_V3_REJECT_CONFIG_MISMATCH,
    CMD_V3_REJECT_ESPNOW_ACTIVE,
    CMD_V3_REJECT_EXPIRED_TTL,
    CMD_V3_REJECT_FLIGHT_PHASE_FORBIDDEN,
    CMD_V3_REJECT_FRESH_AUTH_REQUIRED,
    CMD_V3_REJECT_GNSS_UNQUALIFIED,
    CMD_V3_REJECT_INVALID_PARAM,
    CMD_V3_REJECT_PEER_TIMEOUT,
    CMD_V3_REJECT_PHYSICAL_INHIBIT_MISMATCH,
    CMD_V3_REJECT_POST_LAUNCH_LOCKED,
    CMD_V3_REJECT_REPLAY_COUNTER,
    CMD_V3_REJECT_SAFETY_BUILD_LOCKED,
    CMD_V3_REJECT_TRANSPORT_FORBIDDEN,
    CMD_V3_TRANSPORT_ESPNOW_MAINT,
    CMD_V3_TRANSPORT_LORA_PAD,
    CMD_V3_TRANSPORT_USB_UART,
    V3_FLIGHT_STATE_ARMED,
    V3_FLIGHT_STATE_ASCENT,
    V3_FLIGHT_STATE_READY,
    V3_FLIGHT_STATE_SAFE,
    V3_FLIGHT_STATE_TEST,
    V3_FRAME_LENGTH,
    V3_VALID_BATTERY,
    V3_VALID_PEER_SUMMARY,
    V3_VALID_VEL_Z,
    ChallengeReqV3,
    ChallengeRespV3,
    DualAckV3,
    SignedCmdV3,
    compute_command_mac64,
    decode_v3_frame,
    is_valid_v3_frame,
)

from .commands import CommandRejected, ConnectionMode, policy_for

_REJECT_LABELS = (
    (CMD_V3_REJECT_BAD_CRC, "BAD_CRC"),
    (CMD_V3_REJECT_BAD_MAC, "BAD_MAC"),
    (CMD_V3_REJECT_BAD_SESSION, "BAD_SESSION"),
    (CMD_V3_REJECT_EXPIRED_TTL, "EXPIRED_TTL"),
    (CMD_V3_REJECT_REPLAY_COUNTER, "REPLAY_COUNTER"),
    (CMD_V3_REJECT_TRANSPORT_FORBIDDEN, "TRANSPORT_FORBIDDEN"),
    (CMD_V3_REJECT_FLIGHT_PHASE_FORBIDDEN, "FLIGHT_PHASE_FORBIDDEN"),
    (CMD_V3_REJECT_POST_LAUNCH_LOCKED, "POST_LAUNCH_LOCKED"),
    (CMD_V3_REJECT_PHYSICAL_INHIBIT_MISMATCH, "PHYSICAL_INHIBIT_MISMATCH"),
    (CMD_V3_REJECT_CONFIG_MISMATCH, "CONFIG_MISMATCH"),
    (CMD_V3_REJECT_GNSS_UNQUALIFIED, "GNSS_UNQUALIFIED"),
    (CMD_V3_REJECT_ESPNOW_ACTIVE, "ESPNOW_ACTIVE"),
    (CMD_V3_REJECT_FRESH_AUTH_REQUIRED, "FRESH_AUTH_REQUIRED"),
    (CMD_V3_REJECT_PEER_TIMEOUT, "PEER_TIMEOUT"),
    (CMD_V3_REJECT_SAFETY_BUILD_LOCKED, "SAFETY_BUILD_LOCKED"),
    (CMD_V3_REJECT_INVALID_PARAM, "INVALID_PARAM"),
)

_ACK_NAMES = {
    CMD_V3_ACK_STATUS_ACCEPTED: "ACCEPTED",
    CMD_V3_ACK_STATUS_REJECTED: "REJECTED",
    CMD_V3_ACK_STATUS_TIMEOUT: "TIMEOUT",
    CMD_V3_ACK_STATUS_PENDING: "PENDING",
}

_MAINT_READ_ONLY_CODES = frozenset(
    {CMD_V3_CMD_CODE_MAINT_DIAG_PEEK, CMD_V3_CMD_CODE_CAL_READ}
)

_PAD_STATES = frozenset(
    {V3_FLIGHT_STATE_TEST, V3_FLIGHT_STATE_SAFE, V3_FLIGHT_STATE_READY}
)


def decode_reject_bits(mask: int) -> str:
    if mask == 0:
        return "OK"
    names = [label for bit, label in _REJECT_LABELS if mask & bit]
    return " | ".join(names) if names else f"0x{mask:04X}"


def _wire_transport_for(mode: ConnectionMode) -> int:
    if mode == ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART:
        return CMD_V3_TRANSPORT_USB_UART
    if mode == ConnectionMode.LORA_PAD_HALF_DUPLEX:
        return CMD_V3_TRANSPORT_LORA_PAD
    if mode == ConnectionMode.ESPNOW_MAINTENANCE:
        return CMD_V3_TRANSPORT_ESPNOW_MAINT
    return 0


@dataclass(frozen=True)
class ActiveChallenge:
    session_id: int
    cmd_code: int
    main_nonce: bytes
    backup_nonce: bytes
    session_counter: int
    expires_at_s: float


@dataclass(frozen=True)
class DualAckReport:
    session_id: int
    cmd_code: int
    overall_accepted: bool
    overall_status_name: str
    main_status_name: str
    backup_status_name: str
    main_reject_text: str
    backup_reject_text: str
    main_state: int
    backup_state: int


def load_psk_bytes(raw_bytes: bytes) -> bytes:
    """Parse a PSK from either ASCII hex text or raw binary bytes (>= 16 bytes)."""

    if not isinstance(raw_bytes, (bytes, bytearray, memoryview)):
        raise ValueError("PSK input must be bytes-like")
    data = bytes(raw_bytes)
    try:
        text = data.decode("ascii").strip()
    except UnicodeDecodeError:
        text = ""
    if text:
        compact = "".join(text.split())
        if compact.lower().startswith("0x"):
            compact = compact[2:]
        if compact and len(compact) % 2 == 0 and all(c in "0123456789abcdefABCDEF" for c in compact):
            decoded = bytes.fromhex(compact)
            if len(decoded) < 16:
                raise ValueError("PSK must be at least 16 bytes")
            return decoded
    if len(data) < 16:
        raise ValueError("PSK must be at least 16 bytes")
    return data


class CommandV3Client:
    """Two-step Challenge-Response Command v3 builder enforcing transport & phase gates."""

    def __init__(self, psk: bytes, source_id: int = 1) -> None:
        if not isinstance(psk, (bytes, bytearray, memoryview)) or len(psk) < 16:
            raise ValueError("PSK must be at least 16 bytes")
        self._psk = bytes(psk)
        self._source_id = source_id & 0xFF
        self._client_seq = 0
        self._active: ActiveChallenge | None = None

    def set_psk(self, psk: bytes) -> None:
        if not isinstance(psk, (bytes, bytearray, memoryview)) or len(psk) < 16:
            raise ValueError("PSK must be at least 16 bytes")
        self._psk = bytes(psk)
        # Invalidate any in-flight challenge when switching keys.
        self._active = None

    @property
    def active_challenge(self) -> ActiveChallenge | None:
        return self._active

    def clear_challenge(self) -> None:
        self._active = None

    def build_challenge_request(
        self,
        mode: ConnectionMode | str,
        cmd_code: int,
        *,
        target_fc: int = 1,
        flight_state: int | None = None,
        physical_safe_asserted: bool = False,
    ) -> bytes:
        conn_mode = ConnectionMode(mode)
        policy = policy_for(conn_mode)

        if conn_mode == ConnectionMode.LORA_GROUND_RECEIVER:
            raise CommandRejected(conn_mode, "command_v3", policy.rejection_reason)

        if conn_mode == ConnectionMode.ESPNOW_MAINTENANCE:
            if cmd_code in _MAINT_READ_ONLY_CODES:
                return self.build_espnow_maint_request(cmd_code)
            if cmd_code != CMD_V3_CMD_CODE_DISARM_REQUEST:
                raise CommandRejected(conn_mode, f"cmd={cmd_code}", policy.rejection_reason)

        if flight_state is not None and flight_state >= V3_FLIGHT_STATE_ASCENT:
            raise CommandRejected(
                conn_mode,
                f"cmd={cmd_code}",
                "uplink hard-locked after liftoff (ADR-0016)",
            )

        if cmd_code == CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE:
            if not policy.gnss_write_allowed:
                raise CommandRejected(
                    conn_mode,
                    "GNSS_CONFIG_WRITE",
                    "requires direct wired USB-UART connection (ADR-0041)",
                )
            if flight_state != V3_FLIGHT_STATE_SAFE or not physical_safe_asserted:
                raise CommandRejected(
                    conn_mode,
                    "GNSS_CONFIG_WRITE",
                    "requires flight_state == SAFE and physical safety key inserted",
                )

        if (
            cmd_code == CMD_V3_CMD_CODE_ARM_REQUEST
            and flight_state != V3_FLIGHT_STATE_READY
        ):
            raise CommandRejected(
                conn_mode,
                "ARM_REQUEST",
                "ARM permitted only from confirmed pad READY state",
            )

        self._client_seq = (self._client_seq + 1) & 0xFFFFFFFF
        req = ChallengeReqV3(
            source_id=self._source_id,
            target_fc=target_fc & 0xFF,
            cmd_code=cmd_code & 0xFF,
            client_seq=self._client_seq,
        )
        return req.encode()

    def on_challenge_response(
        self, resp: ChallengeRespV3, *, now_s: float
    ) -> ActiveChallenge:
        if resp.status != CMD_V3_ACK_STATUS_ACCEPTED:
            self._active = None
            raise PermissionError(f"challenge rejected by FC (status={resp.status})")
        challenge = ActiveChallenge(
            session_id=resp.session_id,
            cmd_code=resp.cmd_code,
            main_nonce=resp.main_nonce,
            backup_nonce=resp.backup_nonce,
            session_counter=resp.session_counter,
            expires_at_s=now_s + resp.ttl_ms / 1000.0,
        )
        self._active = challenge
        return challenge

    def build_signed_command(
        self,
        mode: ConnectionMode | str,
        *,
        param0: int = 0,
        param1: int = 0,
        now_s: float,
    ) -> bytes:
        conn_mode = ConnectionMode(mode)
        policy = policy_for(conn_mode)
        ch = self._active
        if ch is None:
            raise PermissionError("no active challenge session; request a challenge first")
        if (
            conn_mode == ConnectionMode.ESPNOW_MAINTENANCE
            and ch.cmd_code != CMD_V3_CMD_CODE_DISARM_REQUEST
        ):
            self._active = None
            raise CommandRejected(conn_mode, "signed_cmd", policy.rejection_reason)
        if not policy.uplink_allowed and conn_mode != ConnectionMode.ESPNOW_MAINTENANCE:
            self._active = None
            raise CommandRejected(conn_mode, "signed_cmd", policy.rejection_reason)
        # Consume one-time session immediately regardless of expiry check.
        self._active = None
        if now_s > ch.expires_at_s:
            raise PermissionError("active challenge expired; request a new challenge")

        mac64 = compute_command_mac64(
            self._psk,
            session_id=ch.session_id,
            main_nonce=ch.main_nonce,
            backup_nonce=ch.backup_nonce,
            session_counter=ch.session_counter,
            source_id=self._source_id,
            cmd_code=ch.cmd_code,
            param0=param0,
            param1=param1,
        )
        cmd = SignedCmdV3(
            source_id=self._source_id,
            transport=_wire_transport_for(conn_mode),
            cmd_code=ch.cmd_code,
            session_id=ch.session_id,
            session_counter=ch.session_counter,
            param0=param0 & 0xFFFFFFFF,
            param1=param1 & 0xFFFFFFFF,
            mac64=mac64,
        )
        return cmd.encode()

    @staticmethod
    def on_dual_ack(ack: DualAckV3) -> DualAckReport:
        return DualAckReport(
            session_id=ack.session_id,
            cmd_code=ack.cmd_code,
            overall_accepted=(ack.overall_status == CMD_V3_ACK_STATUS_ACCEPTED),
            overall_status_name=_ACK_NAMES.get(ack.overall_status, f"UNKNOWN({ack.overall_status})"),
            main_status_name=_ACK_NAMES.get(ack.main_status, f"UNKNOWN({ack.main_status})"),
            backup_status_name=_ACK_NAMES.get(ack.backup_status, f"UNKNOWN({ack.backup_status})"),
            main_reject_text=decode_reject_bits(ack.main_reject_bits),
            backup_reject_text=decode_reject_bits(ack.backup_reject_bits),
            main_state=ack.main_state,
            backup_state=ack.backup_state,
        )

    @staticmethod
    def build_espnow_maint_request(cmd_code: int) -> bytes:
        if cmd_code not in _MAINT_READ_ONLY_CODES:
            raise CommandRejected(
                ConnectionMode.ESPNOW_MAINTENANCE,
                f"cmd={cmd_code}",
                "only MAINT_DIAG_PEEK and CAL_READ are allowed over ESP-NOW",
            )
        return struct.pack("<BBBB", 0xA5, 0x5A, 0x03, cmd_code & 0xFF)


def convert_v3_bin_to_csv(bin_path: Path, csv_path: Path) -> int:
    """Convert a 50 Hz binary Telemetry v3 SD log into a headered CSV file."""

    data = Path(bin_path).read_bytes()
    rows = 0
    pos = 0
    with Path(csv_path).open("w", newline="", encoding="utf-8") as fp:
        writer = csv.writer(fp)
        writer.writerow(
            [
                "fc_id",
                "boot_session_id",
                "sequence",
                "uptime_ms",
                "authority_state",
                "flight_state",
                "drogue_ch_state",
                "local_inhibit_bits",
                "fault_flags",
                "alt_agl_m",
                "vel_z_mps",
                "battery_mv",
                "peer_fresh",
                "peer_age_ms",
                "peer_flight_state",
                "peer_cfg_rev",
                "peer_alt_agl_m",
                "peer_fault_flags",
            ]
        )
        while pos + V3_FRAME_LENGTH <= len(data):
            chunk = data[pos : pos + V3_FRAME_LENGTH]
            if is_valid_v3_frame(chunk):
                f = decode_v3_frame(chunk)
                has_peer = f.valid(V3_VALID_PEER_SUMMARY)
                writer.writerow(
                    [
                        f.fc_id,
                        f.boot_session_id,
                        f.sequence,
                        f.uptime_ms,
                        f.authority_state,
                        f.flight_state,
                        f.drogue_ch_state,
                        f"0x{f.local_inhibit_bits:04X}",
                        f"0x{f.fault_flags:04X}",
                        "" if f.alt_agl_m is None else f"{f.alt_agl_m:.1f}",
                        "" if (not f.valid(V3_VALID_VEL_Z) or f.vel_z_cms == -32768) else f"{f.vel_z_cms / 100.0:.2f}",
                        "" if (not f.valid(V3_VALID_BATTERY) or f.battery_mv == 65535) else f.battery_mv,
                        int(f.peer_fresh) if has_peer else "",
                        "" if f.peer_age_ms is None else f.peer_age_ms,
                        f.peer_flight_state if has_peer else "",
                        f.peer_cfg_rev if has_peer else "",
                        "" if f.peer_alt_agl_m is None else f"{f.peer_alt_agl_m:.1f}",
                        f"0x{f.peer_fault_flags:04X}" if has_peer else "",
                    ]
                )
                rows += 1
                pos += V3_FRAME_LENGTH
            else:
                pos += 1
    return rows


# Keep exported constant names clean for tests
__all__ = [
    "ActiveChallenge",
    "CommandV3Client",
    "DualAckReport",
    "convert_v3_bin_to_csv",
    "decode_reject_bits",
    "load_psk_bytes",
    "V3_FLIGHT_STATE_ARMED",
    "V3_FLIGHT_STATE_READY",
    "V3_FLIGHT_STATE_SAFE",
]
