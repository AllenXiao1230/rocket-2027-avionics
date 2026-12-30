#!/usr/bin/env python3
"""Convert raw binary Telemetry v3 (104-byte) SD log files to CSV."""

from __future__ import annotations

import argparse
import csv
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "python"))

from rocket_protocol.generated_v3 import (  # noqa: E402
    V3_VALID_ACCEL,
    V3_VALID_AUX_SENSE,
    V3_VALID_BARO,
    V3_VALID_BATTERY,
    V3_VALID_CONFIG_ATTEST,
    V3_VALID_GPS_POSITION,
    V3_VALID_GPS_SATS,
    V3_VALID_GPS_VELOCITY,
    V3_VALID_GYRO,
    V3_VALID_MAG,
    V3_VALID_PEER_SUMMARY,
    V3_VALID_UTC_TIME,
    V3_VALID_VEL_Z,
)
from rocket_protocol.telemetry_v3 import (  # noqa: E402
    INVALID_I16,
    INVALID_I32,
    INVALID_U8,
    INVALID_U16,
    MixedTelemetryStreamParser,
    TelemetryV3Frame,
)

CSV_COLUMNS = [
    "fc_id",
    "boot_session_id",
    "sequence",
    "uptime_ms",
    "utc_unix_s",
    "mission_cfg_rev",
    "manifest_hash16",
    "gnss_expected_cfg_id",
    "gnss_qual_flags",
    "authority_state",
    "flight_state",
    "drogue_ch_state",
    "main_ch_state",
    "local_inhibit_bits",
    "fault_flags",
    "last_event_code",
    "last_event_seq",
    "valid_flags",
    "heading_source",
    "build_safety_mode",
    "ax_mg",
    "ay_mg",
    "az_mg",
    "gx_ddeg_s",
    "gy_ddeg_s",
    "gz_ddeg_s",
    "mx_0p1uT",
    "my_0p1uT",
    "mz_0p1uT",
    "baro_press_pa",
    "baro_temp_cdeg",
    "gps_lat_e7",
    "gps_lon_e7",
    "gps_alt_m",
    "gps_vel_d_cms",
    "gps_speed_cms",
    "gps_sats_fix",
    "bq_and_aux_sense",
    "alt_agl_m",
    "vel_z_cms",
    "qw",
    "qx",
    "qy",
    "qz",
    "battery_mv",
    "peer_flags",
    "peer_fc_id",
    "peer_authority_state",
    "peer_flight_state",
    "peer_drogue_ch_state",
    "peer_gnss_qual_flags",
    "peer_age_ms",
    "peer_boot_id",
    "peer_seq_low12",
    "peer_inhibit_bits",
    "peer_cfg_rev",
    "peer_fault_flags",
    "peer_alt_agl_m",
    "peer_vel_z_cms",
]


def frame_to_row(f: TelemetryV3Frame) -> list[object]:
    q = f.quaternion_nb
    has_utc = f.valid(V3_VALID_UTC_TIME)
    has_cfg = f.valid(V3_VALID_CONFIG_ATTEST)
    has_acc = f.valid(V3_VALID_ACCEL)
    has_gyr = f.valid(V3_VALID_GYRO)
    has_mag = f.valid(V3_VALID_MAG)
    has_baro = f.valid(V3_VALID_BARO)
    has_gpos = f.valid(V3_VALID_GPS_POSITION)
    has_gvel = f.valid(V3_VALID_GPS_VELOCITY)
    has_gsat = f.valid(V3_VALID_GPS_SATS)
    has_aux = f.valid(V3_VALID_AUX_SENSE)
    has_vz = f.valid(V3_VALID_VEL_Z)
    has_bat = f.valid(V3_VALID_BATTERY)
    has_peer = f.valid(V3_VALID_PEER_SUMMARY)

    def _i16(ok: bool, v: int) -> object:
        return v if (ok and v != INVALID_I16) else ""

    def _i32(ok: bool, v: int) -> object:
        return v if (ok and v != INVALID_I32) else ""

    def _u16(ok: bool, v: int) -> object:
        return v if (ok and v != INVALID_U16) else ""

    def _u8(ok: bool, v: int) -> object:
        return v if (ok and v != INVALID_U8) else ""

    return [
        f.fc_id,
        f.boot_session_id,
        f.sequence,
        f.uptime_ms,
        f.utc_unix_s if has_utc else "",
        f.mission_cfg_rev if has_cfg else "",
        f"0x{f.manifest_hash16:04X}" if has_cfg else "",
        f.gnss_expected_cfg_id if has_cfg else "",
        f"0x{f.gnss_qual_flags:02X}" if has_cfg else "",
        f.authority_state,
        f.flight_state,
        f.drogue_ch_state,
        f.main_ch_state,
        f"0x{f.local_inhibit_bits:04X}",
        f"0x{f.fault_flags:04X}",
        f.last_event_code,
        f.last_event_seq,
        f"0x{f.valid_flags:04X}",
        f.heading_source,
        f.build_safety_mode,
        *(_i16(has_acc, x) for x in f.accel_raw_mg),
        *(_i16(has_gyr, x) for x in f.gyro_raw_ddeg_s),
        *(_i16(has_mag, x) for x in f.mag_raw_0p1uT),
        "" if f.baro_press_pa is None else f"{f.baro_press_pa:.1f}",
        _i16(has_baro, f.baro_temp_cdeg),
        _i32(has_gpos, f.gps_lat_e7),
        _i32(has_gpos, f.gps_lon_e7),
        "" if f.gps_alt_m is None else f"{f.gps_alt_m:.1f}",
        _i16(has_gvel, f.gps_vel_d_cms),
        _u16(has_gvel, f.gps_speed_cms),
        _u8(has_gsat, f.gps_sats_fix),
        f"0x{f.bq_and_aux_sense:02X}" if has_aux else "",
        "" if f.alt_agl_m is None else f"{f.alt_agl_m:.1f}",
        _i16(has_vz, f.vel_z_cms),
        "" if q is None else f"{q[0]:.6f}",
        "" if q is None else f"{q[1]:.6f}",
        "" if q is None else f"{q[2]:.6f}",
        "" if q is None else f"{q[3]:.6f}",
        _u16(has_bat, f.battery_mv),
        f"0x{f.peer_flags:02X}" if has_peer else "",
        f.peer_fc_id if has_peer else "",
        f.peer_authority_state if has_peer else "",
        f.peer_flight_state if has_peer else "",
        f.peer_drogue_ch_state if has_peer else "",
        f"0x{f.peer_gnss_qual_flags:02X}" if has_peer else "",
        "" if f.peer_age_ms is None else f.peer_age_ms,
        f.peer_boot_id if has_peer else "",
        f.peer_seq_low12 if has_peer else "",
        f"0x{f.peer_inhibit_bits:04X}" if has_peer else "",
        f.peer_cfg_rev if has_peer else "",
        f"0x{f.peer_fault_flags:04X}" if has_peer else "",
        "" if f.peer_alt_agl_m is None else f"{f.peer_alt_agl_m:.1f}",
        _i16(has_peer, f.peer_vel_z_cms),
    ]


def convert_file(input_path: Path, output_path: Path) -> tuple[int, int, int]:
    parser = MixedTelemetryStreamParser()
    valid_count = 0
    with input_path.open("rb") as fin, output_path.open("w", newline="", encoding="utf-8") as fout:
        writer = csv.writer(fout)
        writer.writerow(CSV_COLUMNS)
        while True:
            chunk = fin.read(4096)
            if not chunk:
                break
            for frame in parser.feed(chunk):
                if isinstance(frame, TelemetryV3Frame):
                    writer.writerow(frame_to_row(frame))
                    valid_count += 1
    return valid_count, parser.dropped_bytes, parser.crc_failures


def main() -> int:
    ap = argparse.ArgumentParser(description="Convert Telemetry v3 binary SD log to CSV")
    ap.add_argument("input", type=Path)
    ap.add_argument("output", type=Path)
    args = ap.parse_args()
    valid, dropped, crc_fail = convert_file(args.input, args.output)
    print(f"converted {valid} v3 frames (dropped={dropped} bytes, crc_failures={crc_fail})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
