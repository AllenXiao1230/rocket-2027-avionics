"""Headless tests for 0xE0 maint reply, traffic-light badges, PSK loader, and v3 simulator."""

from pathlib import Path
import os
import stat
import struct
import sys
import tempfile
import unittest

_APP_ROOT = Path(__file__).resolve().parents[1]
_REPO_ROOT = next(
    parent
    for parent in Path(__file__).resolve().parents
    if (parent / "protocol" / "python" / "rocket_protocol").is_dir()
)
sys.path.insert(0, str(_APP_ROOT))
sys.path.insert(0, str(_APP_ROOT / "tools"))
sys.path.insert(0, str(_REPO_ROOT / "protocol" / "python"))

from rocket_protocol import (  # noqa: E402
    CMD_V3_ACK_STATUS_ACCEPTED,
    CMD_V3_CMD_CODE_ARM_REQUEST,
    V3_FC_ID_MAIN,
    V3_FLIGHT_STATE_ARMED,
    V3_FLIGHT_STATE_ASCENT,
    V3_FLIGHT_STATE_SAFE,
    V3_GNSS_QUAL_BACKUP_QUALIFIED,
    V3_GNSS_QUAL_MAIN_QUALIFIED,
    V3_PEER_CFG_MATCH,
    V3_PEER_FRESH,
    V3_PEER_GNSS_MATCH,
    V3_PEER_PRESENT,
    V3_SRC_CFG_MISMATCH_LATCH_BIT,
    V3_SRC_ESPNOW_ACTIVE_BIT,
    V3_VALID_PEER_SUMMARY,
    ChallengeRespV3,
    DualAckV3,
    SignedCmdV3,
    build_v3_frame,
    crc16_ccitt_false,
    encode_peer_age_20ms,
)
from rocket_ground_station.application import (  # noqa: E402
    CommandV3Client,
    EspNowMaintReply,
    TelemetryPipeline,
    load_psk_bytes,
)
from rocket_ground_station.application.commands import ConnectionMode  # noqa: E402
from rocket_ground_station.ui.presentation import (  # noqa: E402
    decode_v3_fault_flags,
    decode_v3_inhibit_bits,
    evaluate_dual_fc_badges,
)
from rocket_ground_station.ui.qt_bootstrap import ensure_qt_plugin_path  # noqa: E402
import simulate_v3_stream  # noqa: E402


class V3UiAndSimTests(unittest.TestCase):
    def test_espnow_0xe0_reply_demux_interleaved_with_v3(self):
        v3 = build_v3_frame(fc_id=V3_FC_ID_MAIN, boot_session_id=1, sequence=1, flight_state=V3_FLIGHT_STATE_SAFE)
        body = struct.pack("<BBBBBBBHHHBBI", 0xA5, 0x5A, 0x03, 21, 0xE0, 1, 1, 0x0005, 0x0005, 8150, 0x03, 1, 12345)
        maint = body + struct.pack("<H", crc16_ccitt_false(body))
        pipeline = TelemetryPipeline()
        snaps = pipeline.feed(maint + v3)
        self.assertEqual(len(snaps), 1)
        replies = pipeline.drain_maint_replies()
        self.assertEqual(len(replies), 1)
        r = replies[0]
        self.assertIsInstance(r, EspNowMaintReply)
        self.assertEqual(r.fc_id, 1)
        self.assertEqual(r.fault_flags, 0x0005)
        self.assertEqual(r.battery_mv, 8150)
        self.assertEqual(r.uptime_ms, 12345)
        self.assertEqual(pipeline.drain_maint_replies(), [])

    def test_espnow_0xe0_corrupt_crc_rejected(self):
        body = struct.pack("<BBBBBBBHHHBBI", 0xA5, 0x5A, 0x03, 21, 0xE0, 1, 1, 0, 0, 8150, 0x03, 1, 12345)
        bad = bytearray(body + struct.pack("<H", crc16_ccitt_false(body)))
        bad[10] ^= 0xFF
        pipeline = TelemetryPipeline()
        pipeline.feed(bytes(bad))
        self.assertEqual(pipeline.drain_maint_replies(), [])
        self.assertGreaterEqual(pipeline.diagnostics.parser_crc_failures, 1)

    def test_traffic_light_badges_nominal_and_fault_states(self):
        pipeline = TelemetryPipeline()
        nominal_frame = build_v3_frame(
            fc_id=V3_FC_ID_MAIN,
            boot_session_id=1,
            sequence=1,
            flight_state=V3_FLIGHT_STATE_SAFE,
            mission_cfg_rev=2,
            gnss_qual_flags=V3_GNSS_QUAL_MAIN_QUALIFIED | V3_GNSS_QUAL_BACKUP_QUALIFIED,
            valid_flags=V3_VALID_PEER_SUMMARY,
            peer_flags=V3_PEER_PRESENT | V3_PEER_FRESH | V3_PEER_CFG_MATCH | V3_PEER_GNSS_MATCH,
            peer_age_20ms=encode_peer_age_20ms(40, True),
            peer_cfg_rev=2,
        )
        badges = evaluate_dual_fc_badges(pipeline.feed(nominal_frame)[0])
        self.assertEqual(badges["peer_link"][1], "ok")
        self.assertEqual(badges["cfg_attest"][1], "ok")
        self.assertEqual(badges["gnss_qual"][1], "ok")
        self.assertEqual(badges["espnow"][1], "ok")
        self.assertEqual(badges["main_faults"][1], "ok")

        # 2026-12-30 avionics#25: ESP-NOW in ARMED is a warning ("ON (PAD/ARMED)")
        armed_espnow_frame = build_v3_frame(
            fc_id=V3_FC_ID_MAIN,
            boot_session_id=1,
            sequence=2,
            flight_state=V3_FLIGHT_STATE_ARMED,
            fault_flags=(1 << 7) | (1 << 6),
            valid_flags=V3_VALID_PEER_SUMMARY,
            src_heading_quat_flags=V3_SRC_ESPNOW_ACTIVE_BIT | V3_SRC_CFG_MISMATCH_LATCH_BIT,
            peer_flags=V3_PEER_PRESENT,
            peer_age_20ms=255,
        )
        armed_badges = evaluate_dual_fc_badges(pipeline.feed(armed_espnow_frame)[0])
        self.assertEqual(armed_badges["espnow"][1], "warn")
        self.assertEqual(armed_badges["cfg_attest"][1], "fault")
        self.assertEqual(armed_badges["peer_link"][1], "fault")
        self.assertIn("I2C_CONFLICT", armed_badges["main_faults"][0])
        self.assertIn("PEER_STALE", decode_v3_fault_flags(1 << 7))
        self.assertIn("OBS_ONLY", decode_v3_inhibit_bits(1 << 0))

        # Fault case: ASCENT + ESP-NOW active is a flight violation
        bad_frame = build_v3_frame(
            fc_id=V3_FC_ID_MAIN,
            boot_session_id=1,
            sequence=3,
            flight_state=V3_FLIGHT_STATE_ASCENT,
            src_heading_quat_flags=V3_SRC_ESPNOW_ACTIVE_BIT,
        )
        bad_badges = evaluate_dual_fc_badges(pipeline.feed(bad_frame)[0])
        self.assertEqual(bad_badges["espnow"][1], "fault")

    def test_psk_loader_and_rotation_invalidates_challenge_and_changes_mac(self):
        hex_key = load_psk_bytes(b"0x" + b"ab" * 16)
        self.assertEqual(hex_key, b"\xab" * 16)
        raw_key = load_psk_bytes(bytes(range(16)))
        self.assertEqual(raw_key, bytes(range(16)))
        with self.assertRaises(ValueError):
            load_psk_bytes(b"abcd")  # Too short
        with self.assertRaises(ValueError):
            load_psk_bytes(b"short")

        client = CommandV3Client(b"A" * 16)
        resp = ChallengeRespV3(
            source_id=1,
            status=CMD_V3_ACK_STATUS_ACCEPTED,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            session_id=10,
            main_nonce=b"\x01" * 8,
            backup_nonce=b"\x02" * 8,
            session_counter=1,
            ttl_ms=10000,
        )
        client.on_challenge_response(resp, now_s=1.0)
        mac_a = SignedCmdV3.decode(
            client.build_signed_command(ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART, now_s=2.0)
        ).mac64

        client.on_challenge_response(resp, now_s=2.0)
        client.set_psk(b"B" * 16)
        self.assertIsNone(client.active_challenge)
        client.on_challenge_response(resp, now_s=2.0)
        mac_b = SignedCmdV3.decode(
            client.build_signed_command(ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART, now_s=3.0)
        ).mac64
        self.assertNotEqual(mac_a, mac_b)

    def test_mission_simulator_nominal_and_peer_stale_injection(self):
        frames = simulate_v3_stream.generate_mission_stream(inject_peer_stale=True)
        pipeline = TelemetryPipeline()
        snaps = pipeline.feed(b"".join(frames))
        self.assertEqual(len(snaps), 120)
        self.assertEqual(pipeline.diagnostics.parser_crc_failures, 0)
        self.assertEqual(pipeline.diagnostics.v3_frames, 120)

        max_alt = max(s.primary_altitude_m for s in snaps if s.primary_altitude_m is not None)
        self.assertGreater(max_alt, 3000.0)
        self.assertTrue(any(s.v3 is not None and s.v3.peer_stale for s in snaps))
        self.assertTrue(
            any(s.v3 is not None and s.v3.peer is not None and s.v3.peer.alt_agl_m is not None for s in snaps)
        )

        cmd_replies = pipeline.drain_command_replies()
        self.assertEqual(len(cmd_replies), 2)
        self.assertIsInstance(cmd_replies[0], ChallengeRespV3)
        self.assertIsInstance(cmd_replies[1], DualAckV3)
        maint_replies = pipeline.drain_maint_replies()
        self.assertEqual(len(maint_replies), 1)
        self.assertEqual(maint_replies[0].battery_mv, 8240)

    def test_qt_bootstrap_stages_plugins_and_is_idempotent(self):
        uf_hidden = getattr(stat, "UF_HIDDEN", 0x8000)
        old_plugin_path = os.environ.get("QT_PLUGIN_PATH")
        old_qpa_path = os.environ.get("QT_QPA_PLATFORM_PLUGIN_PATH")
        try:
            with tempfile.TemporaryDirectory() as tmp:
                base = Path(tmp)
                qt5_root = base / "Qt5"
                cocoa_src = qt5_root / "plugins" / "platforms" / "libqcocoa.dylib"
                lib_src = qt5_root / "lib"
                cache_base = base / "cache"
                cocoa_src.parent.mkdir(parents=True)
                lib_src.mkdir(parents=True)
                cocoa_src.write_bytes(b"fake-cocoa-plugin")

                if hasattr(os, "chflags"):
                    os.chflags(cocoa_src, uf_hidden)

                os.environ.pop("QT_PLUGIN_PATH", None)
                os.environ.pop("QT_QPA_PLATFORM_PLUGIN_PATH", None)

                staged1 = ensure_qt_plugin_path(
                    force=True, qt5_root=qt5_root, cache_base=cache_base
                )
                self.assertIsNotNone(staged1)
                assert staged1 is not None
                staged_cocoa = staged1 / "platforms" / "libqcocoa.dylib"
                self.assertTrue(staged_cocoa.is_file())
                self.assertEqual(os.environ.get("QT_PLUGIN_PATH"), str(staged1))
                self.assertEqual(
                    os.environ.get("QT_QPA_PLATFORM_PLUGIN_PATH"),
                    str(staged1 / "platforms"),
                )
                if hasattr(os, "chflags"):
                    self.assertFalse(bool(getattr(os.stat(staged_cocoa), "st_flags", 0) & uf_hidden))
                lib_link = staged1.parent / "lib"
                self.assertTrue(lib_link.is_symlink())
                self.assertEqual(Path(os.readlink(lib_link)), lib_src.resolve())

                # Second call reuses the exact same staged directory idempotently.
                mtime1 = staged_cocoa.stat().st_mtime_ns
                staged2 = ensure_qt_plugin_path(
                    force=True, qt5_root=qt5_root, cache_base=cache_base
                )
                self.assertEqual(staged1, staged2)
                self.assertEqual(staged_cocoa.stat().st_mtime_ns, mtime1)
        finally:
            if old_plugin_path is None:
                os.environ.pop("QT_PLUGIN_PATH", None)
            else:
                os.environ["QT_PLUGIN_PATH"] = old_plugin_path
            if old_qpa_path is None:
                os.environ.pop("QT_QPA_PLATFORM_PLUGIN_PATH", None)
            else:
                os.environ["QT_QPA_PLATFORM_PLUGIN_PATH"] = old_qpa_path


if __name__ == "__main__":
    unittest.main()
