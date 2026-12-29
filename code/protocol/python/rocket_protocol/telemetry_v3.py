"""Telemetry v3 (104-byte fixed frame with embedded symmetric Peer Summary)."""

from __future__ import annotations

from dataclasses import dataclass
import math
import struct

from .generated import V2_FRAME_LENGTH, V2_MESSAGE_TYPE_TELEMETRY, V2_SYNC, V2_VERSION
from .generated_v3 import *
from .telemetry import FrameDecodeError, TelemetryFrame, crc16_ccitt_false, decode_v2_frame, is_valid_v2_frame


_SQRT2 = math.sqrt(2.0)
_S3_SCALE = 32767.0 * _SQRT2

INVALID_I32 = -(1 << 31)
INVALID_I16 = -(1 << 15)
INVALID_U16 = (1 << 16) - 1
INVALID_U8 = (1 << 8) - 1

V3_SRC_ALT_SHIFT = 0
V3_SRC_HEADING_SHIFT = 2
V3_SRC_BUILD_MODE_SHIFT = 4
V3_SRC_QUAT_DROP_SHIFT = 6
V3_SRC_PEER_STALE_BIT = 1 << 8
V3_SRC_CFG_MISMATCH_LATCH_BIT = 1 << 9
V3_SRC_GNSS_LOCKED_BIT = 1 << 10
V3_SRC_RECOVERY_CAPABLE_BIT = 1 << 11
V3_SRC_ESPNOW_ACTIVE_BIT = 1 << 12
V3_PEER_FC_ID_SHIFT = 5


def encode_alt_dm_offset(altitude_m: float | None, valid: bool = True) -> int:
    if not valid or altitude_m is None or not math.isfinite(altitude_m):
        return INVALID_U16
    scaled = (altitude_m - V3_ALT_OFFSET_M) / V3_ALT_SCALE_M
    if scaled <= 0.0:
        return 0
    if scaled >= V3_ALT_MAX_RAW:
        return V3_ALT_MAX_RAW
    return int(math.floor(scaled + 0.5)) if scaled >= 0 else int(math.ceil(scaled - 0.5))


def decode_alt_dm_offset(raw: int) -> float | None:
    if raw == INVALID_U16:
        return None
    return V3_ALT_OFFSET_M + raw * V3_ALT_SCALE_M


def encode_press_2pa(pressure_pa: float | None, valid: bool = True) -> int:
    if not valid or pressure_pa is None or not math.isfinite(pressure_pa):
        return INVALID_U16
    scaled = pressure_pa / V3_PRESS_SCALE_PA
    if scaled <= 0.0:
        return 0
    if scaled >= V3_PRESS_MAX_RAW:
        return V3_PRESS_MAX_RAW
    return int(math.floor(scaled + 0.5))


def decode_press_2pa(raw: int) -> float | None:
    if raw == INVALID_U16:
        return None
    return raw * V3_PRESS_SCALE_PA


def encode_peer_age_20ms(age_ms: int | None, valid: bool = True) -> int:
    if not valid or age_ms is None or age_ms < 0:
        return V3_PEER_AGE_STALE_RAW
    steps = (age_ms + V3_PEER_AGE_SCALE_MS // 2) // V3_PEER_AGE_SCALE_MS
    if steps >= V3_PEER_AGE_STALE_RAW:
        return V3_PEER_AGE_STALE_RAW - 1
    return steps


def decode_peer_age_20ms(raw: int) -> int | None:
    if raw == V3_PEER_AGE_STALE_RAW:
        return None
    return raw * V3_PEER_AGE_SCALE_MS


def encode_smallest_three_quat(q: tuple[float, float, float, float]) -> tuple[tuple[int, int, int], int]:
    if not all(math.isfinite(c) for c in q):
        raise ValueError("non-finite quaternion component")
    norm_sq = sum(c * c for c in q)
    if norm_sq < 1e-8:
        raise ValueError("zero-length quaternion")
    inv_norm = 1.0 / math.sqrt(norm_sq)
    qn = [c * inv_norm for c in q]
    max_idx = max(range(4), key=lambda i: abs(qn[i]))
    if qn[max_idx] < 0.0:
        qn = [-c for c in qn]
    packed: list[int] = []
    for i in range(4):
        if i == max_idx:
            continue
        val = qn[i] * _S3_SCALE
        ival = int(math.floor(val + 0.5)) if val >= 0.0 else int(math.ceil(val - 0.5))
        ival = max(-32767, min(32767, ival))
        packed.append(ival)
    return (packed[0], packed[1], packed[2]), max_idx


def decode_smallest_three_quat(
    s3: tuple[int, int, int], dropped_idx: int
) -> tuple[float, float, float, float]:
    if not (0 <= dropped_idx <= 3):
        raise ValueError(f"invalid dropped_idx: {dropped_idx}")
    q = [0.0, 0.0, 0.0, 0.0]
    sum_sq = 0.0
    src = 0
    for i in range(4):
        if i == dropped_idx:
            continue
        v = s3[src] / _S3_SCALE
        q[i] = v
        sum_sq += v * v
        src += 1
    rem = 1.0 - sum_sq
    q[dropped_idx] = math.sqrt(rem) if rem > 0.0 else 0.0
    return (q[0], q[1], q[2], q[3])


@dataclass(frozen=True)
class TelemetryV3Frame:
    fc_id: int
    boot_session_id: int
    sequence: int
    uptime_ms: int
    utc_unix_s: int
    mission_cfg_rev: int
    manifest_hash16: int
    gnss_expected_cfg_id: int
    gnss_qual_flags: int
    authority_state: int
    flight_state: int
    drogue_ch_state: int
    main_ch_state: int
    local_inhibit_bits: int
    fault_flags: int
    last_event_code: int
    last_event_seq: int
    valid_flags: int
    src_heading_quat_flags: int
    accel_raw_mg: tuple[int, int, int]
    gyro_raw_ddeg_s: tuple[int, int, int]
    mag_raw_0p1uT: tuple[int, int, int]
    baro_press_2pa: int
    baro_temp_cdeg: int
    gps_lat_e7: int
    gps_lon_e7: int
    gps_alt_dm_off: int
    gps_vel_d_cms: int
    gps_speed_cms: int
    gps_sats_fix: int
    bq_and_aux_sense: int
    alt_agl_dm_off: int
    vel_z_cms: int
    q_nb_s3: tuple[int, int, int]
    battery_mv: int
    peer_flags: int
    peer_fc_id: int
    peer_authority_state: int
    peer_flight_state: int
    peer_drogue_ch_state: int
    peer_gnss_qual_flags: int
    peer_age_20ms: int
    peer_boot_id: int
    peer_seq_low12: int
    peer_inhibit_bits: int
    peer_cfg_rev: int
    peer_fault_flags: int
    peer_alt_agl_dm_off: int
    peer_vel_z_cms: int
    protocol_version: int = 3

    def valid(self, flag: int) -> bool:
        return bool(self.valid_flags & flag)

    @property
    def quat_dropped_idx(self) -> int:
        return (self.src_heading_quat_flags >> V3_SRC_QUAT_DROP_SHIFT) & 0x03

    @property
    def heading_source(self) -> int:
        return (self.src_heading_quat_flags >> V3_SRC_HEADING_SHIFT) & 0x03

    @property
    def build_safety_mode(self) -> int:
        return (self.src_heading_quat_flags >> V3_SRC_BUILD_MODE_SHIFT) & 0x03

    @property
    def quaternion_nb(self) -> tuple[float, float, float, float] | None:
        if not self.valid(V3_VALID_ATTITUDE):
            return None
        return decode_smallest_three_quat(self.q_nb_s3, self.quat_dropped_idx)

    @property
    def alt_agl_m(self) -> float | None:
        return decode_alt_dm_offset(self.alt_agl_dm_off) if self.valid(V3_VALID_ALT_AGL) else None

    @property
    def baro_press_pa(self) -> float | None:
        return decode_press_2pa(self.baro_press_2pa) if self.valid(V3_VALID_BARO) else None

    @property
    def gps_alt_m(self) -> float | None:
        return decode_alt_dm_offset(self.gps_alt_dm_off) if self.valid(V3_VALID_GPS_ALTITUDE) else None

    @property
    def peer_alt_agl_m(self) -> float | None:
        if not self.valid(V3_VALID_PEER_SUMMARY):
            return None
        return decode_alt_dm_offset(self.peer_alt_agl_dm_off)

    @property
    def peer_age_ms(self) -> int | None:
        if not self.valid(V3_VALID_PEER_SUMMARY):
            return None
        return decode_peer_age_20ms(self.peer_age_20ms)

    @property
    def peer_fresh(self) -> bool:
        return self.valid(V3_VALID_PEER_SUMMARY) and bool(self.peer_flags & V3_PEER_FRESH)


def _v(flags: int, bit: int, val: int, invalid: int) -> int:
    return val if flags & bit else invalid


def build_v3_frame(
    *,
    fc_id: int = V3_FC_ID_UNKNOWN,
    boot_session_id: int = 0,
    sequence: int = 0,
    uptime_ms: int = 0,
    utc_unix_s: int = 0,
    mission_cfg_rev: int = 0,
    manifest_hash16: int = 0,
    gnss_expected_cfg_id: int = 0,
    gnss_qual_flags: int = 0,
    authority_state: int = V3_AUTHORITY_STATE_NONE,
    flight_state: int = V3_FLIGHT_STATE_SAFE,
    drogue_ch_state: int = V3_CHANNEL_STATE_INHIBITED,
    main_ch_state: int = V3_CHANNEL_STATE_INHIBITED,
    local_inhibit_bits: int = 0,
    fault_flags: int = 0,
    last_event_code: int = 0,
    last_event_seq: int = 0,
    valid_flags: int = 0,
    src_heading_quat_flags: int = 0,
    accel_raw_mg: tuple[int, int, int] = (INVALID_I16, INVALID_I16, INVALID_I16),
    gyro_raw_ddeg_s: tuple[int, int, int] = (INVALID_I16, INVALID_I16, INVALID_I16),
    mag_raw_0p1uT: tuple[int, int, int] = (INVALID_I16, INVALID_I16, INVALID_I16),
    baro_press_2pa: int = INVALID_U16,
    baro_temp_cdeg: int = INVALID_I16,
    gps_lat_e7: int = INVALID_I32,
    gps_lon_e7: int = INVALID_I32,
    gps_alt_dm_off: int = INVALID_U16,
    gps_vel_d_cms: int = INVALID_I16,
    gps_speed_cms: int = INVALID_U16,
    gps_sats_fix: int = INVALID_U8,
    bq_and_aux_sense: int = 0,
    alt_agl_dm_off: int = INVALID_U16,
    vel_z_cms: int = INVALID_I16,
    q_nb_s3: tuple[int, int, int] = (INVALID_I16, INVALID_I16, INVALID_I16),
    battery_mv: int = INVALID_U16,
    peer_flags: int = 0,
    peer_fc_id: int = V3_FC_ID_UNKNOWN,
    peer_authority_state: int = V3_AUTHORITY_STATE_NONE,
    peer_flight_state: int = V3_FLIGHT_STATE_SAFE,
    peer_drogue_ch_state: int = V3_CHANNEL_STATE_INHIBITED,
    peer_gnss_qual_flags: int = 0,
    peer_age_20ms: int = V3_PEER_AGE_STALE_RAW,
    peer_boot_id: int = 0,
    peer_seq_low12: int = 0,
    peer_inhibit_bits: int = 0,
    peer_cfg_rev: int = 0,
    peer_fault_flags: int = 0,
    peer_alt_agl_dm_off: int = INVALID_U16,
    peer_vel_z_cms: int = INVALID_I16,
) -> bytes:
    frame = bytearray(V3_FRAME_LENGTH)
    frame[0:2] = V3_SYNC
    frame[2] = V3_VERSION
    frame[3] = V3_FRAME_LENGTH
    frame[4] = V3_MESSAGE_TYPE_TELEMETRY
    frame[5] = ((fc_id & 0x03) << 6) | (boot_session_id & 0x3F)
    struct.pack_into("<III", frame, 6, sequence & 0xFFFFFFFF, uptime_ms & 0xFFFFFFFF, utc_unix_s & 0xFFFFFFFF)
    struct.pack_into(
        "<HHBBBB",
        frame,
        18,
        mission_cfg_rev & 0xFFFF,
        manifest_hash16 & 0xFFFF,
        gnss_expected_cfg_id & 0xFF,
        gnss_qual_flags & 0xFF,
        ((authority_state & 0x0F) << 4) | (flight_state & 0x0F),
        ((main_ch_state & 0x0F) << 4) | (drogue_ch_state & 0x0F),
    )
    struct.pack_into(
        "<HHBBHH",
        frame,
        26,
        local_inhibit_bits & 0xFFFF,
        fault_flags & 0xFFFF,
        last_event_code & 0xFF,
        last_event_seq & 0xFF,
        valid_flags & 0xFFFF,
        src_heading_quat_flags & 0xFFFF,
    )
    acc = accel_raw_mg if valid_flags & V3_VALID_ACCEL else (INVALID_I16, INVALID_I16, INVALID_I16)
    gyr = gyro_raw_ddeg_s if valid_flags & V3_VALID_GYRO else (INVALID_I16, INVALID_I16, INVALID_I16)
    mag = mag_raw_0p1uT if valid_flags & V3_VALID_MAG else (INVALID_I16, INVALID_I16, INVALID_I16)
    struct.pack_into("<3h3h3h", frame, 36, *acc, *gyr, *mag)
    struct.pack_into(
        "<Hh",
        frame,
        54,
        _v(valid_flags, V3_VALID_BARO, baro_press_2pa, INVALID_U16),
        _v(valid_flags, V3_VALID_BARO, baro_temp_cdeg, INVALID_I16),
    )
    struct.pack_into(
        "<iiHhHBB",
        frame,
        58,
        _v(valid_flags, V3_VALID_GPS_POSITION, gps_lat_e7, INVALID_I32),
        _v(valid_flags, V3_VALID_GPS_POSITION, gps_lon_e7, INVALID_I32),
        _v(valid_flags, V3_VALID_GPS_ALTITUDE, gps_alt_dm_off, INVALID_U16),
        _v(valid_flags, V3_VALID_GPS_VELOCITY, gps_vel_d_cms, INVALID_I16),
        _v(valid_flags, V3_VALID_GPS_VELOCITY, gps_speed_cms, INVALID_U16),
        _v(valid_flags, V3_VALID_GPS_SATS, gps_sats_fix, INVALID_U8),
        bq_and_aux_sense & 0xFF if valid_flags & V3_VALID_AUX_SENSE else 0,
    )
    qvals = q_nb_s3 if valid_flags & V3_VALID_ATTITUDE else (INVALID_I16, INVALID_I16, INVALID_I16)
    struct.pack_into(
        "<Hh3hH",
        frame,
        74,
        _v(valid_flags, V3_VALID_ALT_AGL, alt_agl_dm_off, INVALID_U16),
        _v(valid_flags, V3_VALID_VEL_Z, vel_z_cms, INVALID_I16),
        *qvals,
        _v(valid_flags, V3_VALID_BATTERY, battery_mv, INVALID_U16),
    )
    if valid_flags & V3_VALID_PEER_SUMMARY:
        struct.pack_into(
            "<BBBBHHHHHh",
            frame,
            86,
            (peer_flags & 0x1F) | ((peer_fc_id & 0x07) << V3_PEER_FC_ID_SHIFT),
            ((peer_authority_state & 0x0F) << 4) | (peer_flight_state & 0x0F),
            ((peer_drogue_ch_state & 0x0F) << 4) | (peer_gnss_qual_flags & 0x0F),
            peer_age_20ms & 0xFF,
            ((peer_boot_id & 0x0F) << 12) | (peer_seq_low12 & 0x0FFF),
            peer_inhibit_bits & 0xFFFF,
            peer_cfg_rev & 0xFFFF,
            peer_fault_flags & 0xFFFF,
            peer_alt_agl_dm_off & 0xFFFF,
            peer_vel_z_cms,
        )
    else:
        struct.pack_into(
            "<BBBBHHHHHh",
            frame,
            86,
            0, 0, 0, V3_PEER_AGE_STALE_RAW, 0, 0, 0, 0, INVALID_U16, INVALID_I16,
        )
    struct.pack_into("<H", frame, 102, crc16_ccitt_false(frame[:102]))
    return bytes(frame)


def is_valid_v3_frame(frame: bytes | bytearray) -> bool:
    return (
        len(frame) == V3_FRAME_LENGTH
        and bytes(frame[0:2]) == V3_SYNC
        and frame[2] == V3_VERSION
        and frame[3] == V3_FRAME_LENGTH
        and frame[4] == V3_MESSAGE_TYPE_TELEMETRY
        and crc16_ccitt_false(frame[:102]) == struct.unpack_from("<H", frame, 102)[0]
    )


def decode_v3_frame(frame: bytes | bytearray) -> TelemetryV3Frame:
    if not is_valid_v3_frame(frame):
        raise FrameDecodeError("invalid telemetry v3 frame")
    fc_boot = frame[5]
    sequence, uptime_ms, utc_unix_s = struct.unpack_from("<III", frame, 6)
    (
        mission_cfg_rev,
        manifest_hash16,
        gnss_expected_cfg_id,
        gnss_qual_flags,
        auth_state,
        ch_states,
    ) = struct.unpack_from("<HHBBBB", frame, 18)
    (
        local_inhibit_bits,
        fault_flags,
        last_event_code,
        last_event_seq,
        valid_flags,
        src_heading_quat_flags,
    ) = struct.unpack_from("<HHBBHH", frame, 26)
    raw9 = struct.unpack_from("<3h3h3h", frame, 36)
    baro_press_2pa, baro_temp_cdeg = struct.unpack_from("<Hh", frame, 54)
    (
        gps_lat_e7,
        gps_lon_e7,
        gps_alt_dm_off,
        gps_vel_d_cms,
        gps_speed_cms,
        gps_sats_fix,
        bq_and_aux_sense,
    ) = struct.unpack_from("<iiHhHBB", frame, 58)
    alt_agl_dm_off, vel_z_cms, q0, q1, q2, battery_mv = struct.unpack_from("<Hh3hH", frame, 74)
    (
        pf,
        pa,
        pcg,
        peer_age_20ms,
        pbs,
        peer_inhibit_bits,
        peer_cfg_rev,
        peer_fault_flags,
        peer_alt_agl_dm_off,
        peer_vel_z_cms,
    ) = struct.unpack_from("<BBBBHHHHHh", frame, 86)

    return TelemetryV3Frame(
        fc_id=(fc_boot >> 6) & 0x03,
        boot_session_id=fc_boot & 0x3F,
        sequence=sequence,
        uptime_ms=uptime_ms,
        utc_unix_s=utc_unix_s,
        mission_cfg_rev=mission_cfg_rev,
        manifest_hash16=manifest_hash16,
        gnss_expected_cfg_id=gnss_expected_cfg_id,
        gnss_qual_flags=gnss_qual_flags,
        authority_state=(auth_state >> 4) & 0x0F,
        flight_state=auth_state & 0x0F,
        main_ch_state=(ch_states >> 4) & 0x0F,
        drogue_ch_state=ch_states & 0x0F,
        local_inhibit_bits=local_inhibit_bits,
        fault_flags=fault_flags,
        last_event_code=last_event_code,
        last_event_seq=last_event_seq,
        valid_flags=valid_flags,
        src_heading_quat_flags=src_heading_quat_flags,
        accel_raw_mg=(raw9[0], raw9[1], raw9[2]),
        gyro_raw_ddeg_s=(raw9[3], raw9[4], raw9[5]),
        mag_raw_0p1uT=(raw9[6], raw9[7], raw9[8]),
        baro_press_2pa=baro_press_2pa,
        baro_temp_cdeg=baro_temp_cdeg,
        gps_lat_e7=gps_lat_e7,
        gps_lon_e7=gps_lon_e7,
        gps_alt_dm_off=gps_alt_dm_off,
        gps_vel_d_cms=gps_vel_d_cms,
        gps_speed_cms=gps_speed_cms,
        gps_sats_fix=gps_sats_fix,
        bq_and_aux_sense=bq_and_aux_sense,
        alt_agl_dm_off=alt_agl_dm_off,
        vel_z_cms=vel_z_cms,
        q_nb_s3=(q0, q1, q2),
        battery_mv=battery_mv,
        peer_flags=pf & 0x1F,
        peer_fc_id=(pf >> V3_PEER_FC_ID_SHIFT) & 0x07,
        peer_authority_state=(pa >> 4) & 0x0F,
        peer_flight_state=pa & 0x0F,
        peer_drogue_ch_state=(pcg >> 4) & 0x0F,
        peer_gnss_qual_flags=pcg & 0x0F,
        peer_age_20ms=peer_age_20ms,
        peer_boot_id=(pbs >> 12) & 0x0F,
        peer_seq_low12=pbs & 0x0FFF,
        peer_inhibit_bits=peer_inhibit_bits,
        peer_cfg_rev=peer_cfg_rev,
        peer_fault_flags=peer_fault_flags,
        peer_alt_agl_dm_off=peer_alt_agl_dm_off,
        peer_vel_z_cms=peer_vel_z_cms,
    )


class MixedTelemetryStreamParser:
    """Auto-frames both Telemetry v2 (64 B) and Telemetry v3 (104 B) from one stream."""

    def __init__(self) -> None:
        self._buffer = bytearray()
        self.dropped_bytes = 0
        self.crc_failures = 0

    def feed(self, chunk: bytes) -> list[TelemetryFrame | TelemetryV3Frame]:
        self._buffer.extend(chunk)
        frames: list[TelemetryFrame | TelemetryV3Frame] = []
        while len(self._buffer) >= 5:
            idx = self._buffer.find(V3_SYNC)
            if idx < 0:
                keep = 1 if self._buffer and self._buffer[-1] == V3_SYNC[0] else 0
                drop = len(self._buffer) - keep
                if drop > 0:
                    self.dropped_bytes += drop
                    del self._buffer[:drop]
                break
            if idx > 0:
                self.dropped_bytes += idx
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
                    frames.append(decode_v3_frame(candidate))
                    del self._buffer[:V3_FRAME_LENGTH]
                else:
                    self.crc_failures += 1
                    self.dropped_bytes += 1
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
                    frames.append(decode_v2_frame(candidate))
                    del self._buffer[:V2_FRAME_LENGTH]
                else:
                    self.crc_failures += 1
                    self.dropped_bytes += 1
                    del self._buffer[:1]
            else:
                self.dropped_bytes += 1
                del self._buffer[:1]
        return frames
