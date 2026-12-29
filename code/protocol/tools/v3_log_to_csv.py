#!/usr/bin/env python3
"""Convert raw binary Telemetry v3 (104-byte) SD log files to CSV."""

from __future__ import annotations

import argparse
import csv
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "python"))

from rocket_protocol.telemetry_v3 import (  # noqa: E402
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
    return [
        f.fc_id,
        f.boot_session_id,
        f.sequence,
        f.uptime_ms,
        f.utc_unix_s,
        f.mission_cfg_rev,
        f"0x{f.manifest_hash16:04X}",
        f.gnss_expected_cfg_id,
        f"0x{f.gnss_qual_flags:02X}",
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
        *f.accel_raw_mg,
        *f.gyro_raw_ddeg_s,
        *f.mag_raw_0p1uT,
        "" if f.baro_press_pa is None else f"{f.baro_press_pa:.1f}",
        f.baro_temp_cdeg,
        f.gps_lat_e7,
        f.gps_lon_e7,
        "" if f.gps_alt_m is None else f"{f.gps_alt_m:.1f}",
        f.gps_vel_d_cms,
        f.gps_speed_cms,
        f.gps_sats_fix,
        f"0x{f.bq_and_aux_sense:02X}",
        "" if f.alt_agl_m is None else f"{f.alt_agl_m:.1f}",
        f.vel_z_cms,
        "" if q is None else f"{q[0]:.6f}",
        "" if q is None else f"{q[1]:.6f}",
        "" if q is None else f"{q[2]:.6f}",
        "" if q is None else f"{q[3]:.6f}",
        f.battery_mv,
        f"0x{f.peer_flags:02X}",
        f.peer_fc_id,
        f.peer_authority_state,
        f.peer_flight_state,
        f.peer_drogue_ch_state,
        f"0x{f.peer_gnss_qual_flags:02X}",
        "" if f.peer_age_ms is None else f.peer_age_ms,
        f.peer_boot_id,
        f.peer_seq_low12,
        f"0x{f.peer_inhibit_bits:04X}",
        f.peer_cfg_rev,
        f"0x{f.peer_fault_flags:04X}",
        "" if f.peer_alt_agl_m is None else f"{f.peer_alt_agl_m:.1f}",
        f.peer_vel_z_cms,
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
