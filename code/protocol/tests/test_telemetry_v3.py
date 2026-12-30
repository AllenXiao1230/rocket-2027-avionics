from __future__ import annotations

import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "python"))
sys.path.insert(0, str(ROOT / "tools"))

import rocket_protocol as rp  # noqa: E402
import v3_log_to_csv  # noqa: E402


class TestTelemetryV3(unittest.TestCase):
    def test_golden_frame_roundtrip(self) -> None:
        vectors = json.loads((ROOT / "golden_frames" / "vectors_v3.json").read_text())
        raw = bytes.fromhex(vectors["telemetry_v3_nominal"]["expected_hex"])
        self.assertEqual(len(raw), rp.V3_FRAME_LENGTH)
        self.assertTrue(rp.is_valid_v3_frame(raw))
        frame = rp.decode_v3_frame(raw)
        self.assertEqual(frame.fc_id, rp.V3_FC_ID_MAIN)
        self.assertEqual(frame.boot_session_id, 7)
        self.assertEqual(frame.sequence, 1024)
        self.assertEqual(frame.flight_state, rp.V3_FLIGHT_STATE_ASCENT)
        self.assertEqual(frame.peer_fc_id, rp.V3_FC_ID_BACKUP)
        self.assertEqual(frame.peer_cfg_rev, 12)
        self.assertTrue(frame.peer_fresh)
        self.assertAlmostEqual(frame.alt_agl_m, 1448.2, places=1)
        self.assertAlmostEqual(frame.peer_alt_agl_m, 1447.9, places=1)
        self.assertAlmostEqual(frame.baro_press_pa, 85000.0, places=0)
        self.assertEqual(frame.peer_age_ms, 60)

        # Single bit flip must fail CRC
        bad = bytearray(raw)
        bad[50] ^= 0x01
        self.assertFalse(rp.is_valid_v3_frame(bad))
        with self.assertRaises(rp.FrameDecodeError):
            rp.decode_v3_frame(bad)

    def test_smallest_three_quaternion_all_axes(self) -> None:
        samples = [
            (0.95, 0.1, -0.2, 0.15),
            (0.1, -0.95, 0.2, 0.15),
            (0.15, 0.2, 0.94, -0.1),
            (-0.1, 0.2, 0.15, -0.95),
        ]
        for q in samples:
            norm = math.sqrt(sum(c * c for c in q))
            qn = tuple(c / norm for c in q)
            s3, dropped = rp.encode_smallest_three_quat(qn)
            rec = rp.decode_smallest_three_quat(s3, dropped)
            dot = abs(sum(a * b for a, b in zip(qn, rec, strict=True)))
            angle_err_deg = math.degrees(2.0 * math.acos(min(1.0, dot)))
            self.assertLess(angle_err_deg, 0.01)

    def test_quantization_boundaries_and_sentinels(self) -> None:
        self.assertEqual(rp.encode_alt_dm_offset(None), rp.INVALID_U16)
        self.assertIsNone(rp.decode_alt_dm_offset(rp.INVALID_U16))
        self.assertEqual(rp.encode_alt_dm_offset(-600.0), 0)
        self.assertEqual(rp.encode_alt_dm_offset(9999.0), rp.V3_ALT_MAX_RAW)
        self.assertAlmostEqual(rp.decode_alt_dm_offset(rp.encode_alt_dm_offset(2843.6)), 2843.6, places=1)
        self.assertAlmostEqual(rp.decode_press_2pa(rp.encode_press_2pa(101325.0)), 101326.0, delta=2.0)
        self.assertEqual(rp.encode_peer_age_20ms(6000), rp.V3_PEER_AGE_STALE_RAW - 1)
        self.assertIsNone(rp.decode_peer_age_20ms(rp.V3_PEER_AGE_STALE_RAW))

    def test_invalid_flags_emit_sentinels(self) -> None:
        raw = rp.build_v3_frame(
            fc_id=rp.V3_FC_ID_MAIN,
            valid_flags=0,
            accel_raw_mg=(123, 456, 789),
            battery_mv=8000,
            peer_cfg_rev=99,
        )
        f = rp.decode_v3_frame(raw)
        self.assertEqual(f.accel_raw_mg, (-32768, -32768, -32768))
        self.assertEqual(f.battery_mv, 65535)
        self.assertIsNone(f.alt_agl_m)
        self.assertIsNone(f.quaternion_nb)
        self.assertEqual(f.peer_cfg_rev, 0)
        self.assertEqual(f.peer_age_20ms, 255)
        self.assertFalse(f.peer_fresh)

    def test_mixed_stream_parser_v2_and_v3(self) -> None:
        f2 = rp.build_v2_frame(sequence=1, valid_flags=rp.VALID_BARO_ALTITUDE, baro_alt_dm=1234)
        f3 = rp.build_v3_frame(fc_id=rp.V3_FC_ID_MAIN, sequence=2, valid_flags=rp.V3_VALID_ALT_AGL,
                               alt_agl_dm_off=rp.encode_alt_dm_offset(500.0))
        parser = rp.MixedTelemetryStreamParser()
        noise = b"\x00\xA5\x11\x22"
        corrupt = bytearray(f3)
        corrupt[20] ^= 0xFF
        stream = noise + f2 + bytes(corrupt) + f3
        out = []
        for i in range(0, len(stream), 7):
            out.extend(parser.feed(stream[i : i + 7]))
        self.assertEqual(len(out), 2)
        self.assertIsInstance(out[0], rp.TelemetryFrame)
        self.assertIsInstance(out[1], rp.TelemetryV3Frame)
        self.assertEqual(out[0].sequence, 1)
        self.assertEqual(out[1].sequence, 2)
        self.assertGreaterEqual(parser.crc_failures, 1)

    def test_csv_converter_resyncs(self) -> None:
        f3 = rp.build_v3_frame(fc_id=rp.V3_FC_ID_BACKUP, sequence=77, valid_flags=rp.V3_VALID_ALT_AGL,
                               alt_agl_dm_off=rp.encode_alt_dm_offset(2500.0))
        with tempfile.TemporaryDirectory() as tmp:
            bin_p = Path(tmp) / "log.bin"
            csv_p = Path(tmp) / "log.csv"
            bin_p.write_bytes(b"\xDE\xAD\xBE\xEF" + f3 + f3[:15])
            valid, dropped, crc_fail = v3_log_to_csv.convert_file(bin_p, csv_p)
            self.assertEqual(valid, 1)
            self.assertGreaterEqual(dropped, 4)
            self.assertEqual(crc_fail, 0)
            lines = csv_p.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(lines), 2)
            self.assertIn("2500.0", lines[1])

    def test_csv_converter_masks_invalid_sentinels(self) -> None:
        f3 = rp.build_v3_frame(fc_id=rp.V3_FC_ID_MAIN, sequence=1, valid_flags=0)
        with tempfile.TemporaryDirectory() as tmp:
            bin_p = Path(tmp) / "empty.bin"
            csv_p = Path(tmp) / "empty.csv"
            bin_p.write_bytes(f3)
            valid, _, _ = v3_log_to_csv.convert_file(bin_p, csv_p)
            self.assertEqual(valid, 1)
            row = csv_p.read_text(encoding="utf-8").splitlines()[1].split(",")
            for sentinel in ("-32768", "-2147483648", "65535", "255"):
                self.assertNotIn(sentinel, row)


if __name__ == "__main__":
    unittest.main()
