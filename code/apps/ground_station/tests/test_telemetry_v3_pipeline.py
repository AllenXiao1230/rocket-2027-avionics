"""Unit tests for Telemetry v3 decoding, mixed v2+v3 stream, and Command v3 reply demuxing."""

from pathlib import Path
import sys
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
    CMD_V3_CMD_CODE_ARM_REQUEST,
    V3_AUTHORITY_STATE_BACKUP_CO2_STANDBY,
    V3_AUTHORITY_STATE_MAIN_PRIMARY,
    V3_CHANNEL_STATE_AVAILABLE,
    V3_CHANNEL_STATE_INHIBITED,
    V3_FC_ID_BACKUP,
    V3_FC_ID_MAIN,
    V3_FLIGHT_STATE_ASCENT,
    V3_FLIGHT_STATE_SAFE,
    V3_PEER_CFG_MATCH,
    V3_PEER_FRESH,
    V3_PEER_PRESENT,
    V3_SRC_QUAT_DROP_SHIFT,
    V3_VALID_ACCEL,
    V3_VALID_ALT_AGL,
    V3_VALID_ATTITUDE,
    V3_VALID_AUX_SENSE,
    V3_VALID_BARO,
    V3_VALID_BATTERY,
    V3_VALID_PEER_SUMMARY,
    V3_VALID_VEL_Z,
    VALID_BARO_ALTITUDE,
    VALID_FLIGHT_STATE,
    ChallengeRespV3,
    DualAckV3,
    build_v2_frame,
    build_v3_frame,
    encode_alt_dm_offset,
    encode_peer_age_20ms,
    encode_press_2pa,
    encode_smallest_three_quat,
)
from rocket_ground_station.application import TelemetryPipeline  # noqa: E402


class TelemetryV3PipelineTests(unittest.TestCase):
    def test_v3_snapshot_decodes_main_and_embedded_backup(self):
        s3, drop_idx = encode_smallest_three_quat((1.0, 0.0, 0.0, 0.0))
        valid = (
            V3_VALID_ACCEL
            | V3_VALID_BARO
            | V3_VALID_ALT_AGL
            | V3_VALID_VEL_Z
            | V3_VALID_ATTITUDE
            | V3_VALID_BATTERY
            | V3_VALID_AUX_SENSE
            | V3_VALID_PEER_SUMMARY
        )
        frame = build_v3_frame(
            fc_id=V3_FC_ID_MAIN,
            boot_session_id=3,
            sequence=12,
            uptime_ms=5000,
            mission_cfg_rev=7,
            authority_state=V3_AUTHORITY_STATE_MAIN_PRIMARY,
            flight_state=V3_FLIGHT_STATE_ASCENT,
            drogue_ch_state=V3_CHANNEL_STATE_AVAILABLE,
            valid_flags=valid,
            src_heading_quat_flags=(drop_idx << V3_SRC_QUAT_DROP_SHIFT),
            accel_raw_mg=(0, 0, -4000),
            baro_press_2pa=encode_press_2pa(95000.0, True),
            baro_temp_cdeg=2450,
            bq_and_aux_sense=0x01 | (2 << 1),  # BQ present, chg=2
            alt_agl_dm_off=encode_alt_dm_offset(1234.5, True),
            vel_z_cms=15200,
            q_nb_s3=s3,
            battery_mv=8120,
            peer_flags=V3_PEER_PRESENT | V3_PEER_FRESH | V3_PEER_CFG_MATCH,
            peer_fc_id=V3_FC_ID_BACKUP,
            peer_authority_state=V3_AUTHORITY_STATE_BACKUP_CO2_STANDBY,
            peer_flight_state=V3_FLIGHT_STATE_ASCENT,
            peer_drogue_ch_state=V3_CHANNEL_STATE_INHIBITED,
            peer_age_20ms=encode_peer_age_20ms(40, True),
            peer_boot_id=2,
            peer_seq_low12=99,
            peer_cfg_rev=7,
            peer_alt_agl_dm_off=encode_alt_dm_offset(1230.0, True),
            peer_vel_z_cms=15100,
        )

        pipeline = TelemetryPipeline()
        snaps = pipeline.feed(frame)
        self.assertEqual(len(snaps), 1)
        s = snaps[0]
        self.assertEqual(s.protocol_version, 3)
        self.assertEqual(s.flight_state, 3)  # Mapped legacy ASCENT
        self.assertAlmostEqual(s.barometric_altitude_m, 1234.5, places=1)
        self.assertAlmostEqual(s.battery_v, 8.12, places=2)
        self.assertAlmostEqual(s.roll_deg, 0.0, places=1)
        self.assertAlmostEqual(s.pitch_deg, 0.0, places=1)
        self.assertIsNotNone(s.v3)
        self.assertTrue(s.v3.bq_present)
        self.assertEqual(s.v3.bq_chg_status, 2)
        self.assertAlmostEqual(s.v3.vel_z_mps, 152.0, places=2)
        self.assertIsNotNone(s.v3.peer)
        self.assertTrue(s.v3.peer.fresh)
        self.assertEqual(s.v3.peer.age_ms, 40)
        self.assertEqual(s.v3.peer.cfg_rev, 7)
        self.assertAlmostEqual(s.v3.peer.alt_agl_m, 1230.0, places=1)
        self.assertEqual(pipeline.diagnostics.v3_frames, 1)

    def test_mixed_v2_v3_and_command_replies_demux(self):
        v2 = build_v2_frame(
            boot_id=1,
            sequence=1,
            valid_flags=VALID_BARO_ALTITUDE | VALID_FLIGHT_STATE,
            baro_alt_dm=500,
            flight_state=1,
        )
        v3 = build_v3_frame(
            fc_id=V3_FC_ID_MAIN,
            boot_session_id=2,
            sequence=10,
            flight_state=V3_FLIGHT_STATE_SAFE,
            valid_flags=V3_VALID_ALT_AGL,
            alt_agl_dm_off=encode_alt_dm_offset(0.0, True),
        )
        resp = ChallengeRespV3(
            source_id=1,
            status=CMD_V3_ACK_STATUS_ACCEPTED,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            session_id=42,
            main_nonce=b"\x01" * 8,
            backup_nonce=b"\x02" * 8,
            session_counter=1,
            ttl_ms=10000,
        ).encode()
        ack = DualAckV3(
            source_id=1,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            overall_status=CMD_V3_ACK_STATUS_ACCEPTED,
            session_id=42,
            main_status=CMD_V3_ACK_STATUS_ACCEPTED,
            backup_status=CMD_V3_ACK_STATUS_ACCEPTED,
            main_reject_bits=0,
            backup_reject_bits=0,
            main_state=3,
            backup_state=3,
        ).encode()

        pipeline = TelemetryPipeline()
        stream = b"\x00\x99junk" + v2 + resp + v3 + ack
        snaps = pipeline.feed(stream)
        self.assertEqual([s.protocol_version for s in snaps], [2, 3])
        self.assertEqual(pipeline.diagnostics.v2_frames, 1)
        self.assertEqual(pipeline.diagnostics.v3_frames, 1)

        replies = pipeline.drain_command_replies()
        self.assertEqual(len(replies), 2)
        self.assertIsInstance(replies[0], ChallengeRespV3)
        self.assertIsInstance(replies[1], DualAckV3)
        self.assertEqual(pipeline.drain_command_replies(), [])

    def test_v3_clear_valid_flags_stay_none(self):
        frame = build_v3_frame(fc_id=V3_FC_ID_MAIN, boot_session_id=1, sequence=1, valid_flags=0)
        s = TelemetryPipeline().feed(frame)[0]
        self.assertIsNone(s.barometric_altitude_m)
        self.assertIsNone(s.battery_v)
        self.assertIsNone(s.roll_deg)
        self.assertIsNone(s.v3.peer)


if __name__ == "__main__":
    unittest.main()
