#!/usr/bin/env python3
"""Offline decoder for POF payload append-only CRC-32 logs and restart_log.bin."""

from __future__ import annotations

import argparse
import csv
import struct
import zlib
from pathlib import Path

RECORD_MAGIC = b"POF1"
RECORD_HDR_LEN = 20
RECORD_CRC_LEN = 4
RESTART_MAGIC = b"RST1"
RESTART_ENTRIES = 64
RESTART_SIZE = 16 + RESTART_ENTRIES * 16 + 4


def decode_pof_stream(data: bytes) -> tuple[list[tuple[int, int, int, int, int, int]], int]:
    """Decode valid CRC-32 blocks, skipping corrupt or partial trailing records."""

    rows: list[tuple[int, int, int, int, int, int]] = []
    skipped = 0
    pos = 0
    end = len(data)
    while pos + RECORD_HDR_LEN + RECORD_CRC_LEN <= end:
        idx = data.find(RECORD_MAGIC, pos)
        if idx < 0:
            break
        if idx > pos:
            skipped += idx - pos
            pos = idx
        if pos + RECORD_HDR_LEN + RECORD_CRC_LEN > end:
            break
        seq, ts_us, sample_count, mode, flags = struct.unpack_from("<IQHBB", data, pos + 4)
        total_len = RECORD_HDR_LEN + sample_count * 4 + RECORD_CRC_LEN
        if pos + total_len > end:
            skipped += 1
            pos += 1
            continue
        expected_crc = zlib.crc32(data[pos : pos + total_len - 4]) & 0xFFFFFFFF
        actual_crc = struct.unpack_from("<I", data, pos + total_len - 4)[0]
        if expected_crc != actual_crc:
            skipped += 1
            pos += 1
            continue
        sample_off = pos + RECORD_HDR_LEN
        for i in range(sample_count):
            ch_meas, ch_ref = struct.unpack_from("<HH", data, sample_off + i * 4)
            rows.append((seq, ts_us, mode, flags, ch_meas, ch_ref))
        pos += total_len
    return rows, skipped


def decode_restart_log(data: bytes) -> dict[str, object]:
    if len(data) != RESTART_SIZE or data[:4] != RESTART_MAGIC:
        raise ValueError("invalid restart_log.bin header or size")
    expected_crc = zlib.crc32(data[:-4]) & 0xFFFFFFFF
    actual_crc = struct.unpack_from("<I", data, RESTART_SIZE - 4)[0]
    if expected_crc != actual_crc:
        raise ValueError("restart_log.bin CRC-32 mismatch")
    total, flags, cap = struct.unpack_from("<III", data, 4)
    if cap != RESTART_ENTRIES:
        raise ValueError(f"unexpected restart_log capacity {cap}")
    entries = []
    for i in range(RESTART_ENTRIES):
        ridx, reason, uptime_prev, eflags = struct.unpack_from("<IIII", data, 16 + i * 16)
        if ridx > 0:
            entries.append(
                {
                    "restart_index": ridx,
                    "reset_reason": reason,
                    "uptime_ms_prev": uptime_prev,
                    "flags": eflags,
                }
            )
    entries.sort(key=lambda e: e["restart_index"])
    return {
        "total_restart_count": total,
        "overflowed": bool(flags & 1),
        "entries": entries,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Decode POF payload binary logs")
    parser.add_argument("input", type=Path, help="Path to /pof_XXXX.bin or /restart_log.bin")
    parser.add_argument("-o", "--output", type=Path, help="CSV output path (for pof_*.bin)")
    args = parser.parse_args()

    raw = args.input.read_bytes()
    if raw[:4] == RESTART_MAGIC:
        info = decode_restart_log(raw)
        print(
            f"restart_log: total={info['total_restart_count']} "
            f"overflow={info['overflowed']} retained={len(info['entries'])}"
        )
        return 0

    rows, skipped = decode_pof_stream(raw)
    out_path = args.output or args.input.with_suffix(".csv")
    with out_path.open("w", newline="", encoding="utf-8") as fp:
        writer = csv.writer(fp)
        writer.writerow(["seq", "timestamp_us", "mode", "flags", "ch_meas", "ch_ref"])
        writer.writerows(rows)
    print(f"decoded {len(rows)} samples (skipped_bytes_or_blocks={skipped}) -> {out_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
