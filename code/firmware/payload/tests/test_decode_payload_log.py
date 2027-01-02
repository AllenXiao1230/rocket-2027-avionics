from pathlib import Path
import struct
import sys
import unittest
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

from decode_payload_log import (  # noqa: E402
    RESTART_ENTRIES,
    decode_pof_stream,
    decode_restart_log,
)


def _pack_block(seq: int, ts_us: int, mode: int, samples: list[tuple[int, int]], flags: int = 0) -> bytes:
    body = struct.pack("<4sIQHBB", b"POF1", seq, ts_us, len(samples), mode, flags)
    for m, r in samples:
        body += struct.pack("<HH", m, r)
    return body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)


class PayloadDecoderTests(unittest.TestCase):
    def test_valid_corrupt_and_partial_blocks(self):
        b1 = _pack_block(1, 1000, 0, [(100, 200), (150, 250)])
        b_bad = bytearray(_pack_block(2, 2000, 2, [(300, 400)]))
        b_bad[21] ^= 0xFF
        b3 = _pack_block(3, 3000, 2, [(500, 600)])
        partial = _pack_block(4, 4000, 2, [(700, 800)])[:-3]

        rows, skipped = decode_pof_stream(b1 + bytes(b_bad) + b3 + partial)
        self.assertEqual(len(rows), 3)
        self.assertEqual(rows[0][4:], (100, 200))
        self.assertEqual(rows[2][4:], (500, 600))
        self.assertGreater(skipped, 0)

    def test_adc_gap_and_unsigned_counts(self):
        block = _pack_block(7, 123456789, 2, [(0x8001, 0xFFFF)], flags=1)
        rows, skipped = decode_pof_stream(block)
        self.assertEqual(skipped, 0)
        self.assertEqual(tuple(rows[0]), (7, 123456789, 2, 1, 32769, 65535))

    def test_restart_log_decode(self):
        header = struct.pack("<4sIII", b"RST1", 2, 0, RESTART_ENTRIES)
        entries = bytearray(RESTART_ENTRIES * 16)
        struct.pack_into("<IIII", entries, 0, 1, 3, 100, 0)
        struct.pack_into("<IIII", entries, 16, 2, 5, 200, 0)
        raw = header + bytes(entries)
        raw += struct.pack("<I", zlib.crc32(raw) & 0xFFFFFFFF)

        parsed = decode_restart_log(raw)
        self.assertEqual(parsed["total_restart_count"], 2)
        self.assertFalse(parsed["overflowed"])
        self.assertEqual(len(parsed["entries"]), 2)
        self.assertEqual(parsed["entries"][1]["reset_reason"], 5)


if __name__ == "__main__":
    unittest.main()
