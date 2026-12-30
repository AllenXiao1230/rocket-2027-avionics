#!/usr/bin/env python3
"""Simulated Telemetry v3 + Command v3 + 0xE0 ESP-NOW stream generator & GUI demo."""

from __future__ import annotations

import argparse
import math
import os
from pathlib import Path
import struct
import sys
import time

_APP_ROOT = Path(__file__).resolve().parents[1]
_REPO_ROOT = next(
    parent
    for parent in Path(__file__).resolve().parents
    if (parent / "protocol" / "python" / "rocket_protocol").is_dir()
)
sys.path.insert(0, str(_APP_ROOT))
sys.path.insert(0, str(_REPO_ROOT / "protocol" / "python"))

from rocket_protocol import (  # noqa: E402
    CMD_V3_ACK_STATUS_ACCEPTED,
    CMD_V3_CMD_CODE_ARM_REQUEST,
    V3_AUTHORITY_STATE_BACKUP_CO2_STANDBY,
    V3_AUTHORITY_STATE_BACKUP_TAKEOVER,
    V3_AUTHORITY_STATE_MAIN_PRIMARY,
    V3_CHANNEL_STATE_AVAILABLE,
    V3_CHANNEL_STATE_COMMAND_EXECUTED,
    V3_CHANNEL_STATE_INHIBITED,
    V3_CHANNEL_STATE_LOCKED_OUT,
    V3_FC_ID_BACKUP,
    V3_FC_ID_MAIN,
    V3_FLIGHT_STATE_APOGEE,
    V3_FLIGHT_STATE_ARMED,
    V3_FLIGHT_STATE_ASCENT,
    V3_FLIGHT_STATE_DESCENT,
    V3_FLIGHT_STATE_LANDED,
    V3_FLIGHT_STATE_READY,
    V3_FLIGHT_STATE_SAFE,
    V3_GNSS_QUAL_BACKUP_QUALIFIED,
    V3_GNSS_QUAL_LOCKED,
    V3_GNSS_QUAL_MAIN_QUALIFIED,
    V3_INHIBIT_OBSERVE_ONLY_BUILD,
    V3_INHIBIT_PHYSICAL_SAFE_ASSERTED,
    V3_PEER_CFG_MATCH,
    V3_PEER_FRESH,
    V3_PEER_GNSS_MATCH,
    V3_PEER_PRESENT,
    V3_SRC_GNSS_LOCKED_BIT,
    V3_SRC_PEER_STALE_BIT,
    V3_SRC_QUAT_DROP_SHIFT,
    V3_VALID_ACCEL,
    V3_VALID_ALT_AGL,
    V3_VALID_ATTITUDE,
    V3_VALID_AUX_SENSE,
    V3_VALID_BARO,
    V3_VALID_BATTERY,
    V3_VALID_GPS_ALTITUDE,
    V3_VALID_GPS_POSITION,
    V3_VALID_GPS_SATS,
    V3_VALID_PEER_SUMMARY,
    V3_VALID_VEL_Z,
    ChallengeRespV3,
    DualAckV3,
    build_v3_frame,
    crc16_ccitt_false,
    encode_alt_dm_offset,
    encode_peer_age_20ms,
    encode_press_2pa,
    encode_smallest_three_quat,
)


def _euler_to_quat(roll_deg: float, pitch_deg: float, yaw_deg: float) -> tuple[float, float, float, float]:
    r = math.radians(roll_deg) * 0.5
    p = math.radians(pitch_deg) * 0.5
    y = math.radians(yaw_deg) * 0.5
    cr, sr = math.cos(r), math.sin(r)
    cp, sp = math.cos(p), math.sin(p)
    cy, sy = math.cos(y), math.sin(y)
    return (
        cr * cp * cy + sr * sp * sy,
        sr * cp * cy - cr * sp * sy,
        cr * sp * cy + sr * cp * sy,
        cr * cp * sy - sr * sp * cy,
    )


def _build_maint_reply_0xe0(uptime_ms: int) -> bytes:
    header_and_body = struct.pack(
        "<BBBBBBBHHHBBI",
        0xA5, 0x5A, 0x03, 21, 0xE0,
        V3_FC_ID_MAIN,
        V3_FLIGHT_STATE_SAFE,
        0,
        V3_INHIBIT_OBSERVE_ONLY_BUILD | V3_INHIBIT_PHYSICAL_SAFE_ASSERTED,
        8240,
        V3_GNSS_QUAL_MAIN_QUALIFIED | V3_GNSS_QUAL_BACKUP_QUALIFIED,
        1,
        uptime_ms,
    )
    crc = crc16_ccitt_false(header_and_body)
    return header_and_body + struct.pack("<H", crc)


def generate_mission_stream(*, inject_peer_stale: bool = False) -> list[bytes]:
    """Generate a realistic 5 Hz Telemetry v3 mission stream (SAFE -> LANDED)."""

    frames: list[bytes] = []
    seq = 0
    dt_ms = 200
    valid_all = (
        V3_VALID_ACCEL
        | V3_VALID_BARO
        | V3_VALID_GPS_POSITION
        | V3_VALID_GPS_ALTITUDE
        | V3_VALID_GPS_SATS
        | V3_VALID_AUX_SENSE
        | V3_VALID_ALT_AGL
        | V3_VALID_VEL_Z
        | V3_VALID_ATTITUDE
        | V3_VALID_BATTERY
        | V3_VALID_PEER_SUMMARY
    )

    total_ticks = 120  # 24 s compressed mission demo at 5 Hz
    for tick in range(total_ticks):
        uptime_ms = tick * dt_ms
        seq += 1
        peer_stale = False
        peer_age_ms = 40
        inhibit = V3_INHIBIT_OBSERVE_ONLY_BUILD
        gnss_qual = V3_GNSS_QUAL_MAIN_QUALIFIED | V3_GNSS_QUAL_BACKUP_QUALIFIED
        main_auth = V3_AUTHORITY_STATE_MAIN_PRIMARY
        peer_auth = V3_AUTHORITY_STATE_BACKUP_CO2_STANDBY
        main_ch = V3_CHANNEL_STATE_INHIBITED
        peer_ch = V3_CHANNEL_STATE_INHIBITED
        pitch_deg = 88.0
        roll_deg = 0.0
        yaw_deg = 15.0

        if tick < 10:
            state = V3_FLIGHT_STATE_SAFE
            inhibit |= V3_INHIBIT_PHYSICAL_SAFE_ASSERTED
            alt_m, vel_z = 0.0, 0.0
            accel_z = -1000
        elif tick < 20:
            state = V3_FLIGHT_STATE_READY
            alt_m, vel_z = 0.0, 0.0
            accel_z = -1000
        elif tick < 30:
            state = V3_FLIGHT_STATE_ARMED
            gnss_qual |= V3_GNSS_QUAL_LOCKED
            main_ch = V3_CHANNEL_STATE_AVAILABLE
            peer_ch = V3_CHANNEL_STATE_AVAILABLE
            alt_m, vel_z = 0.0, 0.0
            accel_z = -1000
        elif tick < 65:
            state = V3_FLIGHT_STATE_ASCENT
            gnss_qual |= V3_GNSS_QUAL_LOCKED
            u = (tick - 30) / 35.0
            alt_m = 3020.0 * (1.0 - (1.0 - u) ** 2)
            vel_z = 172.0 * (1.0 - u)
            accel_z = -4500 if tick < 42 else -500
            pitch_deg = 88.0 - 6.0 * u
            roll_deg = 12.0 * math.sin(u * 6.0)
            if inject_peer_stale and 45 <= tick <= 55:
                peer_stale = True
                peer_age_ms = 600 + (tick - 45) * 100
                peer_auth = V3_AUTHORITY_STATE_BACKUP_TAKEOVER
        elif tick < 75:
            state = V3_FLIGHT_STATE_APOGEE
            gnss_qual |= V3_GNSS_QUAL_LOCKED
            alt_m = 3020.0 - 4.0 * (tick - 65)
            vel_z = -3.0
            accel_z = -100
            main_ch = V3_CHANNEL_STATE_COMMAND_EXECUTED
            peer_ch = V3_CHANNEL_STATE_LOCKED_OUT if tick >= 69 else V3_CHANNEL_STATE_AVAILABLE
            pitch_deg = 20.0
        elif tick < 110:
            state = V3_FLIGHT_STATE_DESCENT
            gnss_qual |= V3_GNSS_QUAL_LOCKED
            u = (tick - 75) / 35.0
            alt_m = max(0.0, 2980.0 * (1.0 - u))
            vel_z = -18.0
            accel_z = -980
            main_ch = V3_CHANNEL_STATE_LOCKED_OUT
            peer_ch = V3_CHANNEL_STATE_LOCKED_OUT
            pitch_deg = -75.0
        else:
            state = V3_FLIGHT_STATE_LANDED
            alt_m, vel_z = 0.0, 0.0
            accel_z = -1000
            main_ch = V3_CHANNEL_STATE_LOCKED_OUT
            peer_ch = V3_CHANNEL_STATE_LOCKED_OUT
            pitch_deg = 5.0

        bkp_alt_m = max(0.0, alt_m - 4.2 + 0.8 * math.sin(tick * 0.4))
        bkp_vel_z = vel_z - 0.5
        s3, drop_idx = encode_smallest_three_quat(_euler_to_quat(roll_deg, pitch_deg, yaw_deg))
        src_flags = drop_idx << V3_SRC_QUAT_DROP_SHIFT
        if gnss_qual & V3_GNSS_QUAL_LOCKED:
            src_flags |= V3_SRC_GNSS_LOCKED_BIT
        if peer_stale:
            src_flags |= V3_SRC_PEER_STALE_BIT

        peer_flags = V3_PEER_PRESENT | V3_PEER_CFG_MATCH | V3_PEER_GNSS_MATCH
        if not peer_stale:
            peer_flags |= V3_PEER_FRESH

        frames.append(
            build_v3_frame(
                fc_id=V3_FC_ID_MAIN,
                boot_session_id=1,
                sequence=seq,
                uptime_ms=uptime_ms,
                mission_cfg_rev=1,
                manifest_hash16=0x3237,
                gnss_expected_cfg_id=1,
                gnss_qual_flags=gnss_qual,
                authority_state=main_auth,
                flight_state=state,
                drogue_ch_state=main_ch,
                main_ch_state=V3_CHANNEL_STATE_INHIBITED,
                local_inhibit_bits=inhibit,
                fault_flags=(1 << 7) if peer_stale else 0,
                valid_flags=valid_all,
                src_heading_quat_flags=src_flags,
                accel_raw_mg=(0, 0, accel_z),
                baro_press_2pa=encode_press_2pa(101325.0 * (1.0 - alt_m / 44330.0) ** 5.255, True),
                baro_temp_cdeg=2500 - int(alt_m * 0.65),
                gps_lat_e7=int((22.256 + 0.00001 * tick) * 1e7),
                gps_lon_e7=int((120.896 + 0.000005 * tick) * 1e7),
                gps_alt_dm_off=encode_alt_dm_offset(alt_m + 12.0, True),
                gps_sats_fix=(3 << 6) | 12,
                bq_and_aux_sense=0x01 | (1 << 1),
                alt_agl_dm_off=encode_alt_dm_offset(alt_m, True),
                vel_z_cms=int(vel_z * 100),
                q_nb_s3=s3,
                battery_mv=8240 - tick,
                peer_flags=peer_flags,
                peer_fc_id=V3_FC_ID_BACKUP,
                peer_authority_state=peer_auth,
                peer_flight_state=state,
                peer_drogue_ch_state=peer_ch,
                peer_gnss_qual_flags=gnss_qual,
                peer_age_20ms=encode_peer_age_20ms(peer_age_ms, not peer_stale),
                peer_boot_id=1,
                peer_seq_low12=seq & 0x0FFF,
                peer_inhibit_bits=inhibit,
                peer_cfg_rev=1,
                peer_fault_flags=0,
                peer_alt_agl_dm_off=encode_alt_dm_offset(bkp_alt_m, not peer_stale),
                peer_vel_z_cms=int(bkp_vel_z * 100),
            )
        )

        # Interleave realistic 0xE0 maint reply and Command v3 handshake frames.
        if tick == 4:
            frames.append(_build_maint_reply_0xe0(uptime_ms))
        elif tick == 19:
            frames.append(
                ChallengeRespV3(
                    source_id=1,
                    status=CMD_V3_ACK_STATUS_ACCEPTED,
                    cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
                    session_id=1,
                    main_nonce=b"\x11" * 8,
                    backup_nonce=b"\x22" * 8,
                    session_counter=1,
                    ttl_ms=10000,
                ).encode()
            )
            frames.append(
                DualAckV3(
                    source_id=1,
                    cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
                    overall_status=CMD_V3_ACK_STATUS_ACCEPTED,
                    session_id=1,
                    main_status=CMD_V3_ACK_STATUS_ACCEPTED,
                    backup_status=CMD_V3_ACK_STATUS_ACCEPTED,
                    main_reject_bits=0,
                    backup_reject_bits=0,
                    main_state=V3_FLIGHT_STATE_ARMED,
                    backup_state=V3_FLIGHT_STATE_ARMED,
                ).encode()
            )
    return frames


def _run_pty(frames: list[bytes]) -> int:
    import pty

    master_fd, slave_fd = pty.openpty()
    slave_name = os.ttyname(slave_fd)
    print(f"Streaming {len(frames)} frames at 5 Hz to PTY: {slave_name}", flush=True)
    try:
        while True:
            for pkt in frames:
                os.write(master_fd, pkt)
                time.sleep(0.2)
    except KeyboardInterrupt:
        pass
    finally:
        os.close(master_fd)
        os.close(slave_fd)
    return 0


def _run_gui(frames: list[bytes]) -> int:
    from rocket_ground_station.ui.qt_bootstrap import ensure_qt_plugin_path

    ensure_qt_plugin_path()

    from PyQt5.QtCore import QTimer
    from PyQt5.QtWidgets import QApplication
    from rocket_ground_station.ui.main_window import MainWindow

    app = QApplication(sys.argv)
    win = MainWindow()
    win.show()

    idx = {"i": 0}

    def tick() -> None:
        win._on_serial_data(frames[idx["i"]])
        idx["i"] = (idx["i"] + 1) % len(frames)

    timer = QTimer(win)
    timer.timeout.connect(tick)
    timer.start(200)
    return app.exec_()


def main() -> int:
    parser = argparse.ArgumentParser(description="Telemetry v3 Mission Stream Simulator")
    parser.add_argument("--to-file", type=Path, help="Write raw stream to a .bin file")
    parser.add_argument("--pty", action="store_true", help="Stream at 5 Hz over a POSIX PTY")
    parser.add_argument("--gui", action="store_true", help="Launch MainWindow with live simulated stream")
    parser.add_argument("--inject-peer-stale", action="store_true", help="Inject PEER_STALE fault during ascent")
    args = parser.parse_args()

    frames = generate_mission_stream(inject_peer_stale=args.inject_peer_stale)
    if args.to_file:
        args.to_file.write_bytes(b"".join(frames))
        print(f"Wrote {len(frames)} frames -> {args.to_file}")
        return 0
    if args.pty:
        return _run_pty(frames)
    if args.gui:
        return _run_gui(frames)

    print(f"Generated {len(frames)} frames ({sum(len(f) for f in frames)} bytes). Pass --gui, --pty, or --to-file.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
