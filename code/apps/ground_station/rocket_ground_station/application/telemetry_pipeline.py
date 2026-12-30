"""Byte-stream to typed-snapshot telemetry application pipeline (v2 + v3 + Command v3 replies)."""

from __future__ import annotations

import math
import struct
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
    CMD_V3_LEN_CHALLENGE_RESP,
    CMD_V3_LEN_DUAL_ACK,
    CMD_V3_MSG_CHALLENGE_RESP,
    CMD_V3_MSG_DUAL_ACK,
    INVALID_I16,
    INVALID_I32,
    INVALID_U8,
    INVALID_U16,
    V2_FRAME_LENGTH,
    V2_MESSAGE_TYPE_TELEMETRY,
    V2_SYNC,
    V2_VERSION,
    V3_FLIGHT_STATE_ABORT,
    V3_FLIGHT_STATE_APOGEE,
    V3_FLIGHT_STATE_ARMED,
    V3_FLIGHT_STATE_ASCENT,
    V3_FLIGHT_STATE_DESCENT,
    V3_FLIGHT_STATE_LANDED,
    V3_FLIGHT_STATE_READY,
    V3_FLIGHT_STATE_SAFE,
    V3_FLIGHT_STATE_TEST,
    V3_FRAME_LENGTH,
    V3_MESSAGE_TYPE_TELEMETRY,
    V3_PEER_CFG_MATCH,
    V3_PEER_DUAL_ACCEPT,
    V3_PEER_FRESH,
    V3_PEER_GNSS_MATCH,
    V3_PEER_PRESENT,
    V3_SRC_CFG_MISMATCH_LATCH_BIT,
    V3_SRC_ESPNOW_ACTIVE_BIT,
    V3_SRC_GNSS_LOCKED_BIT,
    V3_SRC_PEER_STALE_BIT,
    V3_SRC_RECOVERY_CAPABLE_BIT,
    V3_VALID_ACCEL,
    V3_VALID_AUX_SENSE,
    V3_VALID_BARO,
    V3_VALID_BATTERY,
    V3_VALID_GPS_POSITION,
    V3_VALID_GPS_SATS,
    V3_VALID_GPS_VELOCITY,
    V3_VALID_GYRO,
    V3_VALID_PEER_SUMMARY,
    V3_VALID_UTC_TIME,
    V3_VALID_VEL_Z,
    V3_VERSION,
    VALID_ACCELERATION,
    VALID_ATTITUDE,
    VALID_BARO_ALTITUDE,
    VALID_BATTERY,
    VALID_ERROR_CODE,
    VALID_FLIGHT_STATE,
    VALID_GPS_ALTITUDE,
    VALID_GPS_POSITION,
    VALID_GPS_SPEED,
    VALID_GYRO,
    VALID_HEADING,
    VALID_SATELLITE_COUNT,
    VALID_SERVO_ANGLE,
    VALID_SERVO_POWER,
    VALID_WATER,
    ChallengeRespV3,
    DualAckV3,
    FrameDecodeError,
    TelemetryFrame,
    TelemetryV3Frame,
    crc16_ccitt_false,
    decode_frame,
    decode_v3_frame,
    is_valid_v2_frame,
    is_valid_v3_frame,
)

from .mission_clock import MissionClock
from .models import (
    DualFcV3Metadata,
    EspNowMaintReply,
    PeerEmbeddedSummary,
    PipelineDiagnostics,
    TelemetrySnapshot,
)

_ESPNOW_MAINT_MSG_TYPE = 0xE0
_ESPNOW_MAINT_FRAME_LEN = 21  # magic(2)+ver(1)+len(1)+type(1)+fc(1)+state(1)+faults(2)+inhibit(2)+batt(2)+gnss(1)+cal(1)+uptime(4)+crc16(2)


_SEQUENCE_MODULUS = 1 << 32
_SEQUENCE_HALF_RANGE = 1 << 31

_V3_TO_LEGACY_STATE = {
    V3_FLIGHT_STATE_TEST: 0,
    V3_FLIGHT_STATE_SAFE: 1,
    V3_FLIGHT_STATE_READY: 2,
    V3_FLIGHT_STATE_ARMED: 2,
    V3_FLIGHT_STATE_ASCENT: 3,
    V3_FLIGHT_STATE_APOGEE: 4,
    V3_FLIGHT_STATE_DESCENT: 5,
    V3_FLIGHT_STATE_LANDED: 6,
    V3_FLIGHT_STATE_ABORT: 99,
}


def _field_valid(
    frame: TelemetryFrame, flag: int, raw_value: int, sentinel: int
) -> bool:
    return frame.valid(flag) and raw_value != sentinel


def _scaled(
    frame: TelemetryFrame,
    flag: int,
    raw_value: int,
    sentinel: int,
    divisor: float,
) -> float | None:
    if not _field_valid(frame, flag, raw_value, sentinel):
        return None
    return raw_value / divisor


def _integer(
    frame: TelemetryFrame,
    flag: int,
    raw_value: int,
    sentinel: int,
) -> int | None:
    if not _field_valid(frame, flag, raw_value, sentinel):
        return None
    return raw_value


def _error_bitmask(frame: TelemetryFrame) -> int | None:
    return frame.error_code if frame.valid(VALID_ERROR_CODE) else None


def _quat_to_euler_deg(q: tuple[float, float, float, float]) -> tuple[float, float, float]:
    w, x, y, z = q
    sinr_cosp = 2.0 * (w * x + y * z)
    cosr_cosp = 1.0 - 2.0 * (x * x + y * y)
    roll = math.degrees(math.atan2(sinr_cosp, cosr_cosp))

    sinp = 2.0 * (w * y - z * x)
    pitch = math.copysign(90.0, sinp) if abs(sinp) >= 1.0 else math.degrees(math.asin(sinp))

    siny_cosp = 2.0 * (w * z + x * y)
    cosy_cosp = 1.0 - 2.0 * (y * y + z * z)
    yaw = math.degrees(math.atan2(siny_cosp, cosy_cosp))
    if yaw < 0.0:
        yaw += 360.0
    return roll, pitch, yaw


class TelemetryPipeline:
    """Decode mixed v2 (64 B), v3 (104 B), and Command v3 reply frames."""

    def __init__(self) -> None:
        self._buffer = bytearray()
        self._mission_clock = MissionClock()
        self._command_replies: list[ChallengeRespV3 | DualAckV3] = []
        self._maint_replies: list[EspNowMaintReply] = []
        self.reset()

    def reset(self) -> None:
        self._buffer.clear()
        self._command_replies.clear()
        self._maint_replies.clear()
        self._mission_clock.reset()
        self._total_frames = 0
        self._v2_frames = 0
        self._v3_frames = 0
        self._decode_failures = 0
        self._boot_sessions = 0
        self._boot_changes = 0
        self._sequence_gaps = 0
        self._duplicate_sequences = 0
        self._out_of_order_sequences = 0
        self._parser_crc_failures = 0
        self._parser_resync_count = 0
        self._current_boot_id: int | None = None
        self._last_sequence: int | None = None
        self._stream_state: dict[int, tuple[int, int]] = {}

    @property
    def diagnostics(self) -> PipelineDiagnostics:
        return PipelineDiagnostics(
            total_frames=self._total_frames,
            v2_frames=self._v2_frames,
            v3_frames=self._v3_frames,
            decode_failures=self._decode_failures,
            boot_sessions=self._boot_sessions,
            boot_changes=self._boot_changes,
            sequence_gaps=self._sequence_gaps,
            duplicate_sequences=self._duplicate_sequences,
            out_of_order_sequences=self._out_of_order_sequences,
            parser_crc_failures=self._parser_crc_failures,
            parser_resync_count=self._parser_resync_count,
            current_boot_id=self._current_boot_id,
            last_sequence=self._last_sequence,
        )

    def drain_command_replies(self) -> list[ChallengeRespV3 | DualAckV3]:
        replies = list(self._command_replies)
        self._command_replies.clear()
        return replies

    def drain_maint_replies(self) -> list[EspNowMaintReply]:
        replies = list(self._maint_replies)
        self._maint_replies.clear()
        return replies

    def feed(self, data: bytes) -> list[TelemetrySnapshot]:
        """Consume any byte chunk and return zero or more complete snapshots."""

        if data:
            self._buffer.extend(data)
        snapshots: list[TelemetrySnapshot] = []

        while len(self._buffer) >= 5:
            idx = self._buffer.find(V2_SYNC)
            if idx < 0:
                keep = 1 if self._buffer and self._buffer[-1] == V2_SYNC[0] else 0
                drop = len(self._buffer) - keep
                if drop > 0:
                    self._parser_resync_count += drop
                    del self._buffer[:drop]
                break
            if idx > 0:
                self._parser_resync_count += idx
                del self._buffer[:idx]
            if len(self._buffer) < 5:
                break

            version = self._buffer[2]
            length = self._buffer[3]
            msg_type = self._buffer[4]

            if (
                version == V3_VERSION
                and length == V3_FRAME_LENGTH
                and msg_type == V3_MESSAGE_TYPE_TELEMETRY
            ):
                if len(self._buffer) < V3_FRAME_LENGTH:
                    break
                candidate = bytes(self._buffer[:V3_FRAME_LENGTH])
                if is_valid_v3_frame(candidate):
                    del self._buffer[:V3_FRAME_LENGTH]
                    try:
                        frame_v3 = decode_v3_frame(candidate)
                    except FrameDecodeError:
                        self._decode_failures += 1
                        continue
                    self._total_frames += 1
                    self._v3_frames += 1
                    boot_session, should_emit = self._observe_sequence(
                        frame_v3.boot_session_id,
                        frame_v3.sequence,
                        stream_key=frame_v3.fc_id,
                    )
                    if should_emit:
                        snapshots.append(self._snapshot_v3(frame_v3, boot_session))
                    continue
                else:
                    self._parser_crc_failures += 1
                    self._parser_resync_count += 1
                    del self._buffer[:1]
            elif (
                version == V2_VERSION
                and length == V2_FRAME_LENGTH
                and msg_type == V2_MESSAGE_TYPE_TELEMETRY
            ):
                if len(self._buffer) < V2_FRAME_LENGTH:
                    break
                candidate = bytes(self._buffer[:V2_FRAME_LENGTH])
                if is_valid_v2_frame(candidate):
                    del self._buffer[:V2_FRAME_LENGTH]
                    try:
                        frame_v2 = decode_frame(candidate)
                    except FrameDecodeError:
                        self._decode_failures += 1
                        continue
                    self._total_frames += 1
                    self._v2_frames += 1
                    boot_session, should_emit = self._observe_sequence(
                        frame_v2.boot_id, frame_v2.sequence, stream_key=0
                    )
                    if should_emit:
                        snapshots.append(self._snapshot_v2(frame_v2, boot_session))
                else:
                    self._parser_crc_failures += 1
                    self._parser_resync_count += 1
                    del self._buffer[:1]
            elif (
                version == V3_VERSION
                and length == CMD_V3_LEN_CHALLENGE_RESP
                and msg_type == CMD_V3_MSG_CHALLENGE_RESP
            ):
                if len(self._buffer) < CMD_V3_LEN_CHALLENGE_RESP:
                    break
                candidate = bytes(self._buffer[:CMD_V3_LEN_CHALLENGE_RESP])
                try:
                    reply = ChallengeRespV3.decode(candidate)
                except FrameDecodeError:
                    self._parser_crc_failures += 1
                    self._parser_resync_count += 1
                    del self._buffer[:1]
                    continue
                del self._buffer[:CMD_V3_LEN_CHALLENGE_RESP]
                self._command_replies.append(reply)
            elif (
                version == V3_VERSION
                and length == _ESPNOW_MAINT_FRAME_LEN
                and msg_type == _ESPNOW_MAINT_MSG_TYPE
            ):
                if len(self._buffer) < _ESPNOW_MAINT_FRAME_LEN:
                    break
                candidate = bytes(self._buffer[:_ESPNOW_MAINT_FRAME_LEN])
                expected_crc = crc16_ccitt_false(candidate[:19])
                (actual_crc,) = struct.unpack_from("<H", candidate, 19)
                if actual_crc != expected_crc:
                    self._parser_crc_failures += 1
                    self._parser_resync_count += 1
                    del self._buffer[:1]
                    continue
                del self._buffer[:_ESPNOW_MAINT_FRAME_LEN]
                (
                    _,
                    _,
                    _,
                    _,
                    _,
                    fc_id,
                    flight_state,
                    fault_flags,
                    inhibit_bits,
                    battery_mv,
                    gnss_qual_flags,
                    cal_status,
                    uptime_ms,
                    _,
                ) = struct.unpack("<BBBBBBBHHHBBIH", candidate)
                self._maint_replies.append(
                    EspNowMaintReply(
                        fc_id=fc_id,
                        flight_state=flight_state,
                        fault_flags=fault_flags,
                        inhibit_bits=inhibit_bits,
                        battery_mv=battery_mv,
                        gnss_qual_flags=gnss_qual_flags,
                        cal_status=cal_status,
                        uptime_ms=uptime_ms,
                    )
                )
            elif (
                version == V3_VERSION
                and length == CMD_V3_LEN_DUAL_ACK
                and msg_type == CMD_V3_MSG_DUAL_ACK
            ):
                if len(self._buffer) < CMD_V3_LEN_DUAL_ACK:
                    break
                candidate = bytes(self._buffer[:CMD_V3_LEN_DUAL_ACK])
                try:
                    ack = DualAckV3.decode(candidate)
                except FrameDecodeError:
                    self._parser_crc_failures += 1
                    self._parser_resync_count += 1
                    del self._buffer[:1]
                    continue
                del self._buffer[:CMD_V3_LEN_DUAL_ACK]
                self._command_replies.append(ack)
            else:
                self._parser_resync_count += 1
                del self._buffer[:1]

        return snapshots

    def _observe_sequence(
        self, boot_id: int, sequence: int, *, stream_key: int = 0
    ) -> tuple[int, bool]:
        prev = self._stream_state.get(stream_key)
        is_primary = stream_key in (0, 1)
        if prev is None or prev[0] != boot_id:
            if prev is not None:
                self._boot_changes += 1
            self._boot_sessions += 1
            self._stream_state[stream_key] = (boot_id, sequence)
            self._current_boot_id = boot_id
            self._last_sequence = sequence
            if is_primary:
                self._mission_clock.reset()
            return self._boot_sessions, True

        _, last_seq = prev
        delta = (sequence - last_seq) % _SEQUENCE_MODULUS
        if delta == 0:
            self._duplicate_sequences += 1
        elif delta < _SEQUENCE_HALF_RANGE:
            if delta > 1:
                self._sequence_gaps += delta - 1
            last_seq = sequence
            self._stream_state[stream_key] = (boot_id, last_seq)
        else:
            self._out_of_order_sequences += 1
        self._current_boot_id = boot_id
        self._last_sequence = last_seq
        if delta == 0 or delta >= _SEQUENCE_HALF_RANGE:
            return self._boot_sessions, False
        return self._boot_sessions, True

    def _snapshot_v2(
        self, frame: TelemetryFrame, boot_session: int
    ) -> TelemetrySnapshot:
        latitude_deg = _scaled(
            frame, VALID_GPS_POSITION, frame.lat_raw, INVALID_I32, 1e7
        )
        longitude_deg = _scaled(
            frame, VALID_GPS_POSITION, frame.lon_raw, INVALID_I32, 1e7
        )
        gps_altitude_m = _scaled(
            frame, VALID_GPS_ALTITUDE, frame.gps_alt_dm, INVALID_I16, 10.0
        )
        barometric_altitude_m = _scaled(
            frame,
            VALID_BARO_ALTITUDE,
            frame.baro_alt_dm,
            INVALID_I16,
            10.0,
        )
        flight_state = _integer(
            frame, VALID_FLIGHT_STATE, frame.flight_state, INVALID_U8
        )
        water_raw = _integer(
            frame, VALID_WATER, frame.water_detected, INVALID_U8
        )
        mission_time_s = self._mission_clock.update(
            flight_state, frame.uptime_ms / 1000.0
        )

        return TelemetrySnapshot(
            protocol_version=frame.protocol_version,
            source_flags=frame.source_flags,
            boot_id=frame.boot_id,
            sequence=frame.sequence,
            uptime_ms=frame.uptime_ms,
            valid_flags=frame.valid_flags,
            boot_session=boot_session,
            mission_time_s=mission_time_s,
            latitude_deg=latitude_deg,
            longitude_deg=longitude_deg,
            gps_altitude_m=gps_altitude_m,
            gps_speed_mps=_scaled(
                frame,
                VALID_GPS_SPEED,
                frame.gps_speed_dms,
                INVALID_I16,
                10.0,
            ),
            satellite_count=_integer(
                frame,
                VALID_SATELLITE_COUNT,
                frame.sat_count,
                INVALID_U8,
            ),
            roll_deg=_scaled(
                frame, VALID_ATTITUDE, frame.roll_cdeg, INVALID_I16, 100.0
            ),
            pitch_deg=_scaled(
                frame, VALID_ATTITUDE, frame.pitch_cdeg, INVALID_I16, 100.0
            ),
            heading_deg=_scaled(
                frame, VALID_HEADING, frame.yaw_ddeg, INVALID_U16, 10.0
            ),
            gyro_x_dps=_scaled(
                frame, VALID_GYRO, frame.gyro_x_ddeg_s, INVALID_I16, 10.0
            ),
            gyro_y_dps=_scaled(
                frame, VALID_GYRO, frame.gyro_y_ddeg_s, INVALID_I16, 10.0
            ),
            gyro_z_dps=_scaled(
                frame, VALID_GYRO, frame.gyro_z_ddeg_s, INVALID_I16, 10.0
            ),
            acceleration_x_g=_scaled(
                frame, VALID_ACCELERATION, frame.accx_cg, INVALID_I16, 100.0
            ),
            acceleration_y_g=_scaled(
                frame, VALID_ACCELERATION, frame.accy_cg, INVALID_I16, 100.0
            ),
            acceleration_z_g=_scaled(
                frame, VALID_ACCELERATION, frame.accz_cg, INVALID_I16, 100.0
            ),
            barometric_altitude_m=barometric_altitude_m,
            battery_v=_scaled(
                frame, VALID_BATTERY, frame.battery_mv, INVALID_U16, 1000.0
            ),
            servo_power_v=_scaled(
                frame,
                VALID_SERVO_POWER,
                frame.servo_power_mv,
                INVALID_U16,
                1000.0,
            ),
            servo_angle_deg=_scaled(
                frame,
                VALID_SERVO_ANGLE,
                frame.servo_angle_ddeg,
                INVALID_I16,
                10.0,
            ),
            flight_state=flight_state,
            error_code=_error_bitmask(frame),
            water_detected=None if water_raw is None else bool(water_raw),
            primary_altitude_m=(
                barometric_altitude_m
                if barometric_altitude_m is not None
                else gps_altitude_m
            ),
            v3=None,
        )

    def _snapshot_v3(
        self, frame: TelemetryV3Frame, boot_session: int
    ) -> TelemetrySnapshot:
        lat = (
            frame.gps_lat_e7 / 1e7
            if frame.valid(V3_VALID_GPS_POSITION) and frame.gps_lat_e7 != INVALID_I32
            else None
        )
        lon = (
            frame.gps_lon_e7 / 1e7
            if frame.valid(V3_VALID_GPS_POSITION) and frame.gps_lon_e7 != INVALID_I32
            else None
        )
        gps_alt = frame.gps_alt_m
        gps_speed = (
            frame.gps_speed_cms / 100.0
            if frame.valid(V3_VALID_GPS_VELOCITY) and frame.gps_speed_cms != INVALID_U16
            else None
        )
        sat_count = (
            (frame.gps_sats_fix & 0x3F)
            if frame.valid(V3_VALID_GPS_SATS) and frame.gps_sats_fix != INVALID_U8
            else None
        )

        quat = frame.quaternion_nb
        roll_deg: float | None
        pitch_deg: float | None
        heading_deg: float | None
        if quat is not None:
            roll_deg, pitch_deg, heading_deg = _quat_to_euler_deg(quat)
        else:
            roll_deg = pitch_deg = heading_deg = None

        accel_ok = frame.valid(V3_VALID_ACCEL)
        ax = frame.accel_raw_mg[0] / 1000.0 if accel_ok and frame.accel_raw_mg[0] != INVALID_I16 else None
        ay = frame.accel_raw_mg[1] / 1000.0 if accel_ok and frame.accel_raw_mg[1] != INVALID_I16 else None
        az = frame.accel_raw_mg[2] / 1000.0 if accel_ok and frame.accel_raw_mg[2] != INVALID_I16 else None

        gyro_ok = frame.valid(V3_VALID_GYRO)
        gx = frame.gyro_raw_ddeg_s[0] / 10.0 if gyro_ok and frame.gyro_raw_ddeg_s[0] != INVALID_I16 else None
        gy = frame.gyro_raw_ddeg_s[1] / 10.0 if gyro_ok and frame.gyro_raw_ddeg_s[1] != INVALID_I16 else None
        gz = frame.gyro_raw_ddeg_s[2] / 10.0 if gyro_ok and frame.gyro_raw_ddeg_s[2] != INVALID_I16 else None

        alt_agl = frame.alt_agl_m
        vel_z = (
            frame.vel_z_cms / 100.0
            if frame.valid(V3_VALID_VEL_Z) and frame.vel_z_cms != INVALID_I16
            else None
        )
        batt_v = (
            frame.battery_mv / 1000.0
            if frame.valid(V3_VALID_BATTERY) and frame.battery_mv != INVALID_U16
            else None
        )

        aux_valid = frame.valid(V3_VALID_AUX_SENSE)
        bq_present = bool(aux_valid and (frame.bq_and_aux_sense & 0x01))
        bq_chg = (frame.bq_and_aux_sense >> 1) & 0x07 if aux_valid else 0
        water = bool(frame.bq_and_aux_sense & 0x10) if aux_valid else None

        peer_obj: PeerEmbeddedSummary | None = None
        if frame.valid(V3_VALID_PEER_SUMMARY):
            peer_vel_z = (
                frame.peer_vel_z_cms / 100.0
                if frame.peer_vel_z_cms != INVALID_I16
                else None
            )
            peer_obj = PeerEmbeddedSummary(
                present=bool(frame.peer_flags & V3_PEER_PRESENT),
                fresh=bool(frame.peer_flags & V3_PEER_FRESH),
                cfg_match=bool(frame.peer_flags & V3_PEER_CFG_MATCH),
                gnss_match=bool(frame.peer_flags & V3_PEER_GNSS_MATCH),
                dual_accept=bool(frame.peer_flags & V3_PEER_DUAL_ACCEPT),
                peer_fc_id=frame.peer_fc_id,
                authority_state=frame.peer_authority_state,
                flight_state=frame.peer_flight_state,
                drogue_ch_state=frame.peer_drogue_ch_state,
                gnss_qual_flags=frame.peer_gnss_qual_flags,
                age_ms=frame.peer_age_ms,
                boot_id=frame.peer_boot_id,
                seq_low12=frame.peer_seq_low12,
                inhibit_bits=frame.peer_inhibit_bits,
                cfg_rev=frame.peer_cfg_rev,
                fault_flags=frame.peer_fault_flags,
                alt_agl_m=frame.peer_alt_agl_m,
                vel_z_mps=peer_vel_z,
            )

        legacy_state = _V3_TO_LEGACY_STATE.get(frame.flight_state)
        mission_time_s = self._mission_clock.update(
            legacy_state, frame.uptime_ms / 1000.0
        )

        src = frame.src_heading_quat_flags
        v3_meta = DualFcV3Metadata(
            fc_id=frame.fc_id,
            boot_session_id=frame.boot_session_id,
            utc_unix_s=frame.utc_unix_s if frame.valid(V3_VALID_UTC_TIME) else None,
            mission_cfg_rev=frame.mission_cfg_rev,
            manifest_hash16=frame.manifest_hash16,
            gnss_expected_cfg_id=frame.gnss_expected_cfg_id,
            gnss_qual_flags=frame.gnss_qual_flags,
            authority_state=frame.authority_state,
            flight_state_raw=frame.flight_state,
            drogue_ch_state=frame.drogue_ch_state,
            main_ch_state=frame.main_ch_state,
            local_inhibit_bits=frame.local_inhibit_bits,
            fault_flags=frame.fault_flags,
            last_event_code=frame.last_event_code,
            last_event_seq=frame.last_event_seq,
            heading_source=frame.heading_source,
            build_safety_mode=frame.build_safety_mode,
            peer_stale=bool(src & V3_SRC_PEER_STALE_BIT),
            cfg_mismatch_latch=bool(src & V3_SRC_CFG_MISMATCH_LATCH_BIT),
            gnss_locked=bool(src & V3_SRC_GNSS_LOCKED_BIT),
            recovery_capable=bool(src & V3_SRC_RECOVERY_CAPABLE_BIT),
            espnow_active=bool(src & V3_SRC_ESPNOW_ACTIVE_BIT),
            baro_press_pa=frame.baro_press_pa,
            baro_temp_c=(
                frame.baro_temp_cdeg / 100.0
                if frame.valid(V3_VALID_BARO) and frame.baro_temp_cdeg != INVALID_I16
                else None
            ),
            vel_z_mps=vel_z,
            quaternion_nb=quat,
            bq_present=bq_present,
            bq_chg_status=bq_chg,
            peer=peer_obj,
        )

        return TelemetrySnapshot(
            protocol_version=3,
            source_flags=src,
            boot_id=frame.boot_session_id,
            sequence=frame.sequence,
            uptime_ms=frame.uptime_ms,
            valid_flags=frame.valid_flags,
            boot_session=boot_session,
            mission_time_s=mission_time_s,
            latitude_deg=lat,
            longitude_deg=lon,
            gps_altitude_m=gps_alt,
            gps_speed_mps=gps_speed,
            satellite_count=sat_count,
            roll_deg=roll_deg,
            pitch_deg=pitch_deg,
            heading_deg=heading_deg,
            gyro_x_dps=gx,
            gyro_y_dps=gy,
            gyro_z_dps=gz,
            acceleration_x_g=ax,
            acceleration_y_g=ay,
            acceleration_z_g=az,
            barometric_altitude_m=alt_agl,
            battery_v=batt_v,
            servo_power_v=None,
            servo_angle_deg=None,
            flight_state=legacy_state,
            # Keep legacy 8-bit error_code strictly None for v3 (use v3.fault_flags).
            error_code=None,
            water_detected=water,
            primary_altitude_m=alt_agl if alt_agl is not None else gps_alt,
            v3=v3_meta,
        )
