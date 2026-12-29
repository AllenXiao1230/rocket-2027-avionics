#pragma once

#include <stdint.h>

// Generated from protocol/schema/command_v3.json
// Regenerate with protocol/tools/generate_protocol.py.

namespace rocket {
namespace protocol {

constexpr uint8_t kCommandV3Sync0 = 0xA5;
constexpr uint8_t kCommandV3Sync1 = 0x5A;
constexpr uint8_t kCommandV3Version = 3;

enum class CmdV3CmdCode : uint8_t {
  kNone = 0,
  kArmRequest = 1,
  kDisarmRequest = 2,
  kGroundTestEnter = 3,
  kGroundTestExit = 4,
  kGroundTestActuate = 5,
  kGnssConfigWrite = 6,
  kRtcSync = 7,
  kMaintDiagPeek = 8,
  kCalRead = 9,
};

enum class CmdV3Transport : uint8_t {
  kUnknown = 0,
  kUsbUart = 1,
  kLoraPad = 2,
  kEspnowMaint = 3,
};

enum class CmdV3AckStatus : uint8_t {
  kAccepted = 0,
  kRejected = 1,
  kTimeout = 2,
  kPending = 3,
};

enum CmdV3RejectBit : uint16_t {
  kCmdV3RejectBadCrc = static_cast<uint16_t>(1U << 0),
  kCmdV3RejectBadMac = static_cast<uint16_t>(1U << 1),
  kCmdV3RejectBadSession = static_cast<uint16_t>(1U << 2),
  kCmdV3RejectExpiredTtl = static_cast<uint16_t>(1U << 3),
  kCmdV3RejectReplayCounter = static_cast<uint16_t>(1U << 4),
  kCmdV3RejectTransportForbidden = static_cast<uint16_t>(1U << 5),
  kCmdV3RejectFlightPhaseForbidden = static_cast<uint16_t>(1U << 6),
  kCmdV3RejectPostLaunchLocked = static_cast<uint16_t>(1U << 7),
  kCmdV3RejectPhysicalInhibitMismatch = static_cast<uint16_t>(1U << 8),
  kCmdV3RejectConfigMismatch = static_cast<uint16_t>(1U << 9),
  kCmdV3RejectGnssUnqualified = static_cast<uint16_t>(1U << 10),
  kCmdV3RejectEspnowActive = static_cast<uint16_t>(1U << 11),
  kCmdV3RejectFreshAuthRequired = static_cast<uint16_t>(1U << 12),
  kCmdV3RejectPeerTimeout = static_cast<uint16_t>(1U << 13),
  kCmdV3RejectSafetyBuildLocked = static_cast<uint16_t>(1U << 14),
  kCmdV3RejectInvalidParam = static_cast<uint16_t>(1U << 15),
};

constexpr uint8_t kCmdV3MsgChallengeReq = 16;
constexpr uint8_t kCmdV3LenChallengeReq = 16;
constexpr uint8_t kCmdV3CrcLenChallengeReq = 14;
enum CmdV3OffsetChallengeReq : uint8_t {
  kCmdV3ChallengeReqSync = 0,
  kCmdV3ChallengeReqVersion = 2,
  kCmdV3ChallengeReqTotalLength = 3,
  kCmdV3ChallengeReqMsgType = 4,
  kCmdV3ChallengeReqSourceId = 5,
  kCmdV3ChallengeReqTargetFc = 6,
  kCmdV3ChallengeReqCmdCode = 7,
  kCmdV3ChallengeReqClientSeq = 8,
  kCmdV3ChallengeReqReserved = 12,
  kCmdV3ChallengeReqCrc16 = 14,
};

constexpr uint8_t kCmdV3MsgChallengeResp = 17;
constexpr uint8_t kCmdV3LenChallengeResp = 36;
constexpr uint8_t kCmdV3CrcLenChallengeResp = 34;
enum CmdV3OffsetChallengeResp : uint8_t {
  kCmdV3ChallengeRespSync = 0,
  kCmdV3ChallengeRespVersion = 2,
  kCmdV3ChallengeRespTotalLength = 3,
  kCmdV3ChallengeRespMsgType = 4,
  kCmdV3ChallengeRespSourceId = 5,
  kCmdV3ChallengeRespStatus = 6,
  kCmdV3ChallengeRespCmdCode = 7,
  kCmdV3ChallengeRespSessionId = 8,
  kCmdV3ChallengeRespMainNonce = 12,
  kCmdV3ChallengeRespBackupNonce = 20,
  kCmdV3ChallengeRespSessionCounter = 28,
  kCmdV3ChallengeRespTtlMs = 32,
  kCmdV3ChallengeRespCrc16 = 34,
};

constexpr uint8_t kCmdV3MsgSignedCmd = 18;
constexpr uint8_t kCmdV3LenSignedCmd = 34;
constexpr uint8_t kCmdV3CrcLenSignedCmd = 32;
enum CmdV3OffsetSignedCmd : uint8_t {
  kCmdV3SignedCmdSync = 0,
  kCmdV3SignedCmdVersion = 2,
  kCmdV3SignedCmdTotalLength = 3,
  kCmdV3SignedCmdMsgType = 4,
  kCmdV3SignedCmdSourceId = 5,
  kCmdV3SignedCmdTransport = 6,
  kCmdV3SignedCmdCmdCode = 7,
  kCmdV3SignedCmdSessionId = 8,
  kCmdV3SignedCmdSessionCounter = 12,
  kCmdV3SignedCmdParam0 = 16,
  kCmdV3SignedCmdParam1 = 20,
  kCmdV3SignedCmdMac64 = 24,
  kCmdV3SignedCmdCrc16 = 32,
};

constexpr uint8_t kCmdV3MsgDualAck = 19;
constexpr uint8_t kCmdV3LenDualAck = 24;
constexpr uint8_t kCmdV3CrcLenDualAck = 22;
enum CmdV3OffsetDualAck : uint8_t {
  kCmdV3DualAckSync = 0,
  kCmdV3DualAckVersion = 2,
  kCmdV3DualAckTotalLength = 3,
  kCmdV3DualAckMsgType = 4,
  kCmdV3DualAckSourceId = 5,
  kCmdV3DualAckCmdCode = 6,
  kCmdV3DualAckOverallStatus = 7,
  kCmdV3DualAckSessionId = 8,
  kCmdV3DualAckMainStatus = 12,
  kCmdV3DualAckBackupStatus = 13,
  kCmdV3DualAckMainRejectBits = 14,
  kCmdV3DualAckBackupRejectBits = 16,
  kCmdV3DualAckMainState = 18,
  kCmdV3DualAckBackupState = 19,
  kCmdV3DualAckReserved = 20,
  kCmdV3DualAckCrc16 = 22,
};

}  // namespace protocol
}  // namespace rocket
