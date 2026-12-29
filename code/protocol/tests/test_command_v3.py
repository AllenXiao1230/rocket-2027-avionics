from __future__ import annotations

import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "python"))

import rocket_protocol as rp  # noqa: E402


class TestCommandV3(unittest.TestCase):
    def test_all_four_command_frames_roundtrip(self) -> None:
        req = rp.ChallengeReqV3(source_id=1, target_fc=0, cmd_code=rp.CMD_V3_CMD_CODE_ARM_REQUEST, client_seq=99)
        req_raw = req.encode()
        self.assertEqual(len(req_raw), 16)
        self.assertEqual(rp.ChallengeReqV3.decode(req_raw), req)

        resp = rp.ChallengeRespV3(
            source_id=1,
            status=rp.CMD_V3_ACK_STATUS_ACCEPTED,
            cmd_code=rp.CMD_V3_CMD_CODE_ARM_REQUEST,
            session_id=0xCAFEBABE,
            main_nonce=b"\x01\x02\x03\x04\x05\x06\x07\x08",
            backup_nonce=b"\x11\x12\x13\x14\x15\x16\x17\x18",
            session_counter=7,
            ttl_ms=10000,
        )
        resp_raw = resp.encode()
        self.assertEqual(len(resp_raw), 36)
        self.assertEqual(rp.ChallengeRespV3.decode(resp_raw), resp)

        sc = rp.SignedCmdV3(
            source_id=1,
            transport=rp.CMD_V3_TRANSPORT_USB_UART,
            cmd_code=rp.CMD_V3_CMD_CODE_ARM_REQUEST,
            session_id=0xCAFEBABE,
            session_counter=7,
            param0=12,
            param1=0,
            mac64=b"\xAA" * 8,
        )
        sc_raw = sc.encode()
        self.assertEqual(len(sc_raw), 34)
        self.assertEqual(rp.SignedCmdV3.decode(sc_raw), sc)

        ack = rp.DualAckV3(
            source_id=1,
            cmd_code=rp.CMD_V3_CMD_CODE_ARM_REQUEST,
            overall_status=rp.CMD_V3_ACK_STATUS_ACCEPTED,
            session_id=0xCAFEBABE,
            main_status=rp.CMD_V3_ACK_STATUS_ACCEPTED,
            backup_status=rp.CMD_V3_ACK_STATUS_ACCEPTED,
            main_reject_bits=0,
            backup_reject_bits=0,
            main_state=rp.V3_FLIGHT_STATE_ARMED,
            backup_state=rp.V3_FLIGHT_STATE_ARMED,
        )
        ack_raw = ack.encode()
        self.assertEqual(len(ack_raw), 24)
        self.assertEqual(rp.DualAckV3.decode(ack_raw), ack)

    def test_signed_cmd_golden_vector(self) -> None:
        vectors = json.loads((ROOT / "golden_frames" / "vectors_v3.json").read_text())
        v = vectors["command_v3_signed_nominal"]
        raw = bytes.fromhex(v["expected_hex"])
        cmd = rp.SignedCmdV3.decode(raw)
        mac = rp.compute_command_mac64(
            v["key_ascii"].encode("ascii"),
            session_id=cmd.session_id,
            main_nonce=bytes.fromhex(v["main_nonce_hex"]),
            backup_nonce=bytes.fromhex(v["backup_nonce_hex"]),
            session_counter=cmd.session_counter,
            source_id=cmd.source_id,
            cmd_code=cmd.cmd_code,
            param0=cmd.param0,
            param1=cmd.param1,
        )
        self.assertEqual(mac.hex(), v["mac64_hex"])
        self.assertEqual(cmd.mac64, mac)

    def test_corrupted_command_frame_rejected(self) -> None:
        req = rp.ChallengeReqV3(1, 0, rp.CMD_V3_CMD_CODE_RTC_SYNC, 5).encode()
        bad = bytearray(req)
        bad[8] ^= 0x01
        with self.assertRaises(rp.FrameDecodeError):
            rp.ChallengeReqV3.decode(bytes(bad))


if __name__ == "__main__":
    unittest.main()
