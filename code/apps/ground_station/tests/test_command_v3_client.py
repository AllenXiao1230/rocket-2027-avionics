"""Unit tests for CommandV3Client security gates, MAC64 roundtrip, and v3 log converter."""

from pathlib import Path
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
sys.path.insert(0, str(_REPO_ROOT / "protocol" / "python"))

from rocket_protocol import (  # noqa: E402
    CMD_V3_ACK_STATUS_ACCEPTED,
    CMD_V3_ACK_STATUS_REJECTED,
    CMD_V3_CMD_CODE_ARM_REQUEST,
    CMD_V3_CMD_CODE_CAL_READ,
    CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE,
    CMD_V3_CMD_CODE_MAINT_DIAG_PEEK,
    CMD_V3_REJECT_ESPNOW_ACTIVE,
    V3_FC_ID_MAIN,
    V3_FLIGHT_STATE_ASCENT,
    V3_FLIGHT_STATE_READY,
    V3_FLIGHT_STATE_SAFE,
    V3_VALID_ALT_AGL,
    ChallengeRespV3,
    DualAckV3,
    SignedCmdV3,
    build_v3_frame,
    compute_command_mac64,
    encode_alt_dm_offset,
)
from rocket_ground_station.application.command_v3_client import (  # noqa: E402
    CommandV3Client,
    convert_v3_bin_to_csv,
)
from rocket_ground_station.application.commands import (  # noqa: E402
    CommandRejected,
    ConnectionMode,
)


class CommandV3ClientTests(unittest.TestCase):
    def setUp(self) -> None:
        self.psk = b"RK27_BENCH_PSK_1"
        self.client = CommandV3Client(self.psk, source_id=1)

    def test_full_challenge_response_mac64_and_replay_protection(self):
        mode = ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART
        req_bytes = self.client.build_challenge_request(
            mode, CMD_V3_CMD_CODE_ARM_REQUEST, flight_state=V3_FLIGHT_STATE_READY
        )
        self.assertEqual(len(req_bytes), 16)

        resp = ChallengeRespV3(
            source_id=1,
            status=CMD_V3_ACK_STATUS_ACCEPTED,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            session_id=77,
            main_nonce=b"\x11" * 8,
            backup_nonce=b"\x22" * 8,
            session_counter=5,
            ttl_ms=10000,
        )
        self.client.on_challenge_response(resp, now_s=100.0)
        signed_bytes = self.client.build_signed_command(mode, param0=0, param1=0, now_s=105.0)
        signed = SignedCmdV3.decode(signed_bytes)
        expected_mac = compute_command_mac64(
            self.psk,
            session_id=77,
            main_nonce=b"\x11" * 8,
            backup_nonce=b"\x22" * 8,
            session_counter=5,
            source_id=1,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            param0=0,
            param1=0,
        )
        self.assertEqual(signed.mac64, expected_mac)

        # Replay attempt must fail because session was consumed.
        with self.assertRaises(PermissionError):
            self.client.build_signed_command(mode, now_s=105.5)

    def test_expired_challenge_rejected(self):
        resp = ChallengeRespV3(
            source_id=1,
            status=CMD_V3_ACK_STATUS_ACCEPTED,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            session_id=9,
            main_nonce=b"\xAA" * 8,
            backup_nonce=b"\xBB" * 8,
            session_counter=1,
            ttl_ms=2000,
        )
        self.client.on_challenge_response(resp, now_s=10.0)
        with self.assertRaises(PermissionError):
            self.client.build_signed_command(
                ConnectionMode.LORA_PAD_HALF_DUPLEX, now_s=12.5
            )

    def test_wired_only_safe_gnss_gate(self):
        # Rejected over LoRa pad half-duplex even in SAFE.
        with self.assertRaises(CommandRejected):
            self.client.build_challenge_request(
                ConnectionMode.LORA_PAD_HALF_DUPLEX,
                CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE,
                flight_state=V3_FLIGHT_STATE_SAFE,
                physical_safe_asserted=True,
            )
        # Rejected over direct USB if key is not in SAFE.
        with self.assertRaises(CommandRejected):
            self.client.build_challenge_request(
                ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART,
                CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE,
                flight_state=V3_FLIGHT_STATE_SAFE,
                physical_safe_asserted=False,
            )
        # Accepted over direct USB when SAFE + physical SAFE key asserted.
        req = self.client.build_challenge_request(
            ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART,
            CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE,
            flight_state=V3_FLIGHT_STATE_SAFE,
            physical_safe_asserted=True,
        )
        self.assertEqual(len(req), 16)

    def test_downlink_only_post_launch_and_espnow_read_only(self):
        with self.assertRaises(CommandRejected):
            self.client.build_challenge_request(
                ConnectionMode.LORA_GROUND_RECEIVER,
                CMD_V3_CMD_CODE_ARM_REQUEST,
                flight_state=V3_FLIGHT_STATE_READY,
            )
        with self.assertRaises(CommandRejected):
            self.client.build_challenge_request(
                ConnectionMode.LORA_PAD_HALF_DUPLEX,
                CMD_V3_CMD_CODE_ARM_REQUEST,
                flight_state=V3_FLIGHT_STATE_ASCENT,
            )
        with self.assertRaises(CommandRejected):
            self.client.build_challenge_request(
                ConnectionMode.ESPNOW_MAINTENANCE,
                CMD_V3_CMD_CODE_ARM_REQUEST,
            )
        peek = self.client.build_challenge_request(
            ConnectionMode.ESPNOW_MAINTENANCE, CMD_V3_CMD_CODE_MAINT_DIAG_PEEK
        )
        cal = self.client.build_espnow_maint_request(CMD_V3_CMD_CODE_CAL_READ)
        self.assertEqual(peek, b"\xA5\x5A\x03\x08")
        self.assertEqual(cal, b"\xA5\x5A\x03\x09")

    def test_dual_ack_report_and_csv_conversion(self):
        ack = DualAckV3(
            source_id=1,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            overall_status=CMD_V3_ACK_STATUS_REJECTED,
            session_id=5,
            main_status=CMD_V3_ACK_STATUS_REJECTED,
            backup_status=CMD_V3_ACK_STATUS_ACCEPTED,
            main_reject_bits=CMD_V3_REJECT_ESPNOW_ACTIVE,
            backup_reject_bits=0,
            main_state=2,
            backup_state=2,
        )
        report = CommandV3Client.on_dual_ack(ack)
        self.assertFalse(report.overall_accepted)
        self.assertIn("ESPNOW_ACTIVE", report.main_reject_text)

        with tempfile.TemporaryDirectory() as tmp:
            bin_p = Path(tmp) / "v3_main_0001.bin"
            csv_p = Path(tmp) / "v3_main_0001.csv"
            f1 = build_v3_frame(
                fc_id=V3_FC_ID_MAIN,
                sequence=1,
                valid_flags=V3_VALID_ALT_AGL,
                alt_agl_dm_off=encode_alt_dm_offset(100.5, True),
            )
            bin_p.write_bytes(b"corrupt" + f1 + b"\xA5\x5A\x03")
            rows = convert_v3_bin_to_csv(bin_p, csv_p)
            self.assertEqual(rows, 1)
            self.assertIn("100.5", csv_p.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
