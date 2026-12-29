"""Command v3 binary framing and Challenge-Response HMAC-SHA256 helper."""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
import hmac
import struct

from .generated_v3 import *
from .telemetry import FrameDecodeError, crc16_ccitt_false


def compute_command_mac64(
    key: bytes,
    *,
    session_id: int,
    main_nonce: bytes,
    backup_nonce: bytes,
    session_counter: int,
    source_id: int,
    cmd_code: int,
    param0: int,
    param1: int,
) -> bytes:
    if len(main_nonce) != 8 or len(backup_nonce) != 8:
        raise ValueError("nonces must be exactly 8 bytes")
    canonical = (
        struct.pack("<I", session_id & 0xFFFFFFFF)
        + main_nonce
        + backup_nonce
        + struct.pack("<IBBII", session_counter & 0xFFFFFFFF, source_id & 0xFF, cmd_code & 0xFF, param0 & 0xFFFFFFFF, param1 & 0xFFFFFFFF)
    )
    assert len(canonical) == 34
    return hmac.new(key, canonical, hashlib.sha256).digest()[:8]


@dataclass(frozen=True)
class ChallengeReqV3:
    source_id: int
    target_fc: int
    cmd_code: int
    client_seq: int

    def encode(self) -> bytes:
        buf = bytearray(CMD_V3_LEN_CHALLENGE_REQ)
        buf[0:2] = V3_SYNC
        buf[2] = V3_VERSION
        buf[3] = CMD_V3_LEN_CHALLENGE_REQ
        buf[4] = CMD_V3_MSG_CHALLENGE_REQ
        struct.pack_into("<BBBIH", buf, 5, self.source_id, self.target_fc, self.cmd_code, self.client_seq & 0xFFFFFFFF, 0)
        struct.pack_into("<H", buf, CMD_V3_CRC_LEN_CHALLENGE_REQ, crc16_ccitt_false(buf[:CMD_V3_CRC_LEN_CHALLENGE_REQ]))
        return bytes(buf)

    @classmethod
    def decode(cls, frame: bytes) -> "ChallengeReqV3":
        if not _check(frame, CMD_V3_LEN_CHALLENGE_REQ, CMD_V3_MSG_CHALLENGE_REQ, CMD_V3_CRC_LEN_CHALLENGE_REQ):
            raise FrameDecodeError("invalid challenge_req v3")
        source_id, target_fc, cmd_code, client_seq, _ = struct.unpack_from("<BBBIH", frame, 5)
        return cls(source_id=source_id, target_fc=target_fc, cmd_code=cmd_code, client_seq=client_seq)


@dataclass(frozen=True)
class ChallengeRespV3:
    source_id: int
    status: int
    cmd_code: int
    session_id: int
    main_nonce: bytes
    backup_nonce: bytes
    session_counter: int
    ttl_ms: int

    def encode(self) -> bytes:
        if len(self.main_nonce) != 8 or len(self.backup_nonce) != 8:
            raise ValueError("nonces must be 8 bytes")
        buf = bytearray(CMD_V3_LEN_CHALLENGE_RESP)
        buf[0:2] = V3_SYNC
        buf[2] = V3_VERSION
        buf[3] = CMD_V3_LEN_CHALLENGE_RESP
        buf[4] = CMD_V3_MSG_CHALLENGE_RESP
        struct.pack_into("<BBBI", buf, 5, self.source_id, self.status, self.cmd_code, self.session_id & 0xFFFFFFFF)
        buf[12:20] = self.main_nonce
        buf[20:28] = self.backup_nonce
        struct.pack_into("<IH", buf, 28, self.session_counter & 0xFFFFFFFF, self.ttl_ms & 0xFFFF)
        struct.pack_into("<H", buf, CMD_V3_CRC_LEN_CHALLENGE_RESP, crc16_ccitt_false(buf[:CMD_V3_CRC_LEN_CHALLENGE_RESP]))
        return bytes(buf)

    @classmethod
    def decode(cls, frame: bytes) -> "ChallengeRespV3":
        if not _check(frame, CMD_V3_LEN_CHALLENGE_RESP, CMD_V3_MSG_CHALLENGE_RESP, CMD_V3_CRC_LEN_CHALLENGE_RESP):
            raise FrameDecodeError("invalid challenge_resp v3")
        source_id, status, cmd_code, session_id = struct.unpack_from("<BBBI", frame, 5)
        main_nonce = bytes(frame[12:20])
        backup_nonce = bytes(frame[20:28])
        session_counter, ttl_ms = struct.unpack_from("<IH", frame, 28)
        return cls(
            source_id=source_id,
            status=status,
            cmd_code=cmd_code,
            session_id=session_id,
            main_nonce=main_nonce,
            backup_nonce=backup_nonce,
            session_counter=session_counter,
            ttl_ms=ttl_ms,
        )


@dataclass(frozen=True)
class SignedCmdV3:
    source_id: int
    transport: int
    cmd_code: int
    session_id: int
    session_counter: int
    param0: int
    param1: int
    mac64: bytes

    def encode(self) -> bytes:
        if len(self.mac64) != 8:
            raise ValueError("mac64 must be 8 bytes")
        buf = bytearray(CMD_V3_LEN_SIGNED_CMD)
        buf[0:2] = V3_SYNC
        buf[2] = V3_VERSION
        buf[3] = CMD_V3_LEN_SIGNED_CMD
        buf[4] = CMD_V3_MSG_SIGNED_CMD
        struct.pack_into(
            "<BBBIIII",
            buf,
            5,
            self.source_id,
            self.transport,
            self.cmd_code,
            self.session_id & 0xFFFFFFFF,
            self.session_counter & 0xFFFFFFFF,
            self.param0 & 0xFFFFFFFF,
            self.param1 & 0xFFFFFFFF,
        )
        buf[24:32] = self.mac64
        struct.pack_into("<H", buf, CMD_V3_CRC_LEN_SIGNED_CMD, crc16_ccitt_false(buf[:CMD_V3_CRC_LEN_SIGNED_CMD]))
        return bytes(buf)

    @classmethod
    def decode(cls, frame: bytes) -> "SignedCmdV3":
        if not _check(frame, CMD_V3_LEN_SIGNED_CMD, CMD_V3_MSG_SIGNED_CMD, CMD_V3_CRC_LEN_SIGNED_CMD):
            raise FrameDecodeError("invalid signed_cmd v3")
        source_id, transport, cmd_code, session_id, session_counter, param0, param1 = struct.unpack_from(
            "<BBBIIII", frame, 5
        )
        return cls(
            source_id=source_id,
            transport=transport,
            cmd_code=cmd_code,
            session_id=session_id,
            session_counter=session_counter,
            param0=param0,
            param1=param1,
            mac64=bytes(frame[24:32]),
        )


@dataclass(frozen=True)
class DualAckV3:
    source_id: int
    cmd_code: int
    overall_status: int
    session_id: int
    main_status: int
    backup_status: int
    main_reject_bits: int
    backup_reject_bits: int
    main_state: int
    backup_state: int

    def encode(self) -> bytes:
        buf = bytearray(CMD_V3_LEN_DUAL_ACK)
        buf[0:2] = V3_SYNC
        buf[2] = V3_VERSION
        buf[3] = CMD_V3_LEN_DUAL_ACK
        buf[4] = CMD_V3_MSG_DUAL_ACK
        struct.pack_into(
            "<BBBIBBHHBBH",
            buf,
            5,
            self.source_id,
            self.cmd_code,
            self.overall_status,
            self.session_id & 0xFFFFFFFF,
            self.main_status,
            self.backup_status,
            self.main_reject_bits & 0xFFFF,
            self.backup_reject_bits & 0xFFFF,
            self.main_state,
            self.backup_state,
            0,
        )
        struct.pack_into("<H", buf, CMD_V3_CRC_LEN_DUAL_ACK, crc16_ccitt_false(buf[:CMD_V3_CRC_LEN_DUAL_ACK]))
        return bytes(buf)

    @classmethod
    def decode(cls, frame: bytes) -> "DualAckV3":
        if not _check(frame, CMD_V3_LEN_DUAL_ACK, CMD_V3_MSG_DUAL_ACK, CMD_V3_CRC_LEN_DUAL_ACK):
            raise FrameDecodeError("invalid dual_ack v3")
        (
            source_id,
            cmd_code,
            overall_status,
            session_id,
            main_status,
            backup_status,
            main_reject_bits,
            backup_reject_bits,
            main_state,
            backup_state,
            _,
        ) = struct.unpack_from("<BBBIBBHHBBH", frame, 5)
        return cls(
            source_id=source_id,
            cmd_code=cmd_code,
            overall_status=overall_status,
            session_id=session_id,
            main_status=main_status,
            backup_status=backup_status,
            main_reject_bits=main_reject_bits,
            backup_reject_bits=backup_reject_bits,
            main_state=main_state,
            backup_state=backup_state,
        )


def _check(frame: bytes, expected_len: int, expected_msg_type: int, crc_len: int) -> bool:
    return (
        len(frame) == expected_len
        and frame[0:2] == V3_SYNC
        and frame[2] == V3_VERSION
        and frame[3] == expected_len
        and frame[4] == expected_msg_type
        and crc16_ccitt_false(frame[:crc_len]) == struct.unpack_from("<H", frame, crc_len)[0]
    )
