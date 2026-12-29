#pragma once

#include <stdint.h>

// Generated from protocol/schema/telemetry_v3.json
// Regenerate with protocol/tools/generate_protocol.py.

namespace rocket {
namespace protocol {

constexpr uint8_t kTelemetryV3Sync0 = 0xA5;
constexpr uint8_t kTelemetryV3Sync1 = 0x5A;
constexpr uint8_t kTelemetryV3Version = 3;
constexpr uint8_t kTelemetryV3FrameLength = 104;
constexpr uint8_t kTelemetryV3MessageType = 1;
constexpr uint8_t kTelemetryV3CrcCoveredLength = 102;

constexpr float kV3AltOffsetM = -500.0f;
constexpr float kV3AltScaleM = 0.1f;
constexpr uint16_t kV3AltMaxRaw = 65534;
constexpr float kV3PressScalePa = 2.0f;
constexpr uint16_t kV3PressMaxRaw = 65534;
constexpr uint32_t kV3PeerAgeScaleMs = 20;
constexpr uint8_t kV3PeerAgeStaleRaw = 255;

enum class V3FcId : uint8_t {
  kUnknown = 0,
  kMain = 1,
  kBackup = 2,
};

enum class V3FlightState : uint8_t {
  kTest = 0,
  kSafe = 1,
  kReady = 2,
  kArmed = 3,
  kAscent = 4,
  kApogee = 5,
  kDescent = 6,
  kLanded = 7,
  kAbort = 15,
};

enum class V3AuthorityState : uint8_t {
  kNone = 0,
  kMainPrimary = 1,
  kBackupCo2Standby = 2,
  kBackupTakeover = 3,
};

enum class V3ChannelState : uint8_t {
  kInhibited = 0,
  kAvailable = 1,
  kRequested = 2,
  kCommandExecuted = 3,
  kLockedOut = 4,
};

enum class V3HeadingSource : uint8_t {
  kNone = 0,
  kRelativeYaw = 1,
  kMagnetic = 2,
  kGnssCourse = 3,
};

enum class V3BuildSafetyMode : uint8_t {
  kObserveOnly = 0,
  kGroundTest = 1,
  kFlightLive = 2,
};

enum V3ValidFlag : uint16_t {
  kV3ValidAccel = static_cast<uint16_t>(1U << 0),
  kV3ValidGyro = static_cast<uint16_t>(1U << 1),
  kV3ValidMag = static_cast<uint16_t>(1U << 2),
  kV3ValidBaro = static_cast<uint16_t>(1U << 3),
  kV3ValidGpsPosition = static_cast<uint16_t>(1U << 4),
  kV3ValidGpsAltitude = static_cast<uint16_t>(1U << 5),
  kV3ValidGpsVelocity = static_cast<uint16_t>(1U << 6),
  kV3ValidGpsSats = static_cast<uint16_t>(1U << 7),
  kV3ValidAuxSense = static_cast<uint16_t>(1U << 8),
  kV3ValidAltAgl = static_cast<uint16_t>(1U << 9),
  kV3ValidVelZ = static_cast<uint16_t>(1U << 10),
  kV3ValidAttitude = static_cast<uint16_t>(1U << 11),
  kV3ValidBattery = static_cast<uint16_t>(1U << 12),
  kV3ValidUtcTime = static_cast<uint16_t>(1U << 13),
  kV3ValidPeerSummary = static_cast<uint16_t>(1U << 14),
  kV3ValidConfigAttest = static_cast<uint16_t>(1U << 15),
};

enum V3FaultFlag : uint16_t {
  kV3FaultImu = static_cast<uint16_t>(1U << 0),
  kV3FaultBaro = static_cast<uint16_t>(1U << 1),
  kV3FaultMag = static_cast<uint16_t>(1U << 2),
  kV3FaultGnss = static_cast<uint16_t>(1U << 3),
  kV3FaultSd = static_cast<uint16_t>(1U << 4),
  kV3FaultLora = static_cast<uint16_t>(1U << 5),
  kV3FaultI2cConflict = static_cast<uint16_t>(1U << 6),
  kV3FaultPeerStale = static_cast<uint16_t>(1U << 7),
  kV3FaultCfgMismatchLatch = static_cast<uint16_t>(1U << 8),
  kV3FaultInhibitFault = static_cast<uint16_t>(1U << 9),
  kV3FaultBrownout = static_cast<uint16_t>(1U << 10),
  kV3FaultServoStall = static_cast<uint16_t>(1U << 11),
  kV3FaultIoExpander = static_cast<uint16_t>(1U << 12),
  kV3FaultSensorSaturated = static_cast<uint16_t>(1U << 13),
  kV3FaultFifoOverrun = static_cast<uint16_t>(1U << 14),
  kV3FaultBatteryLow = static_cast<uint16_t>(1U << 15),
};

enum V3InhibitBit : uint16_t {
  kV3InhibitObserveOnlyBuild = static_cast<uint16_t>(1U << 0),
  kV3InhibitSoftwareNotArmed = static_cast<uint16_t>(1U << 1),
  kV3InhibitPhysicalSafeAsserted = static_cast<uint16_t>(1U << 2),
  kV3InhibitPeerInhibitMismatch = static_cast<uint16_t>(1U << 3),
  kV3InhibitConfigMismatch = static_cast<uint16_t>(1U << 4),
  kV3InhibitGnssUnqualified = static_cast<uint16_t>(1U << 5),
  kV3InhibitEspnowActive = static_cast<uint16_t>(1U << 6),
  kV3InhibitFreshAuthRequired = static_cast<uint16_t>(1U << 7),
  kV3InhibitFatalFault = static_cast<uint16_t>(1U << 8),
  kV3InhibitGroundTestOnly = static_cast<uint16_t>(1U << 9),
  kV3InhibitChannelLockedOut = static_cast<uint16_t>(1U << 10),
  kV3InhibitBatteryNotReady = static_cast<uint16_t>(1U << 11),
  kV3InhibitPostLaunchLockout = static_cast<uint16_t>(1U << 12),
  kV3InhibitBackupNotCapable = static_cast<uint16_t>(1U << 13),
  kV3InhibitContinuityUnknown = static_cast<uint16_t>(1U << 14),
  kV3InhibitReserved15 = static_cast<uint16_t>(1U << 15),
};

enum V3PeerFlag : uint8_t {
  kV3PeerPresent = static_cast<uint8_t>(1U << 0),
  kV3PeerFresh = static_cast<uint8_t>(1U << 1),
  kV3PeerCfgMatch = static_cast<uint8_t>(1U << 2),
  kV3PeerGnssMatch = static_cast<uint8_t>(1U << 3),
  kV3PeerDualAccept = static_cast<uint8_t>(1U << 4),
};

enum V3GnssQualFlag : uint8_t {
  kV3GnssQualMainQualified = static_cast<uint8_t>(1U << 0),
  kV3GnssQualBackupQualified = static_cast<uint8_t>(1U << 1),
  kV3GnssQualCfgMismatch = static_cast<uint8_t>(1U << 2),
  kV3GnssQualLocked = static_cast<uint8_t>(1U << 3),
};

enum TelemetryV3Offset : uint8_t {
  kV3OffsetSync = 0,
  kV3OffsetVersion = 2,
  kV3OffsetTotalLength = 3,
  kV3OffsetMsgType = 4,
  kV3OffsetFcAndBoot = 5,
  kV3OffsetSequence = 6,
  kV3OffsetUptimeMs = 10,
  kV3OffsetUtcUnixS = 14,
  kV3OffsetMissionCfgRev = 18,
  kV3OffsetManifestHash16 = 20,
  kV3OffsetGnssExpectedCfgId = 22,
  kV3OffsetGnssQualFlags = 23,
  kV3OffsetAuthorityAndState = 24,
  kV3OffsetChStates = 25,
  kV3OffsetLocalInhibitBits = 26,
  kV3OffsetFaultFlags = 28,
  kV3OffsetLastEventCode = 30,
  kV3OffsetLastEventSeq = 31,
  kV3OffsetValidFlags = 32,
  kV3OffsetSrcHeadingQuatFlags = 34,
  kV3OffsetAccelRawMg = 36,
  kV3OffsetGyroRawDdegS = 42,
  kV3OffsetMagRaw0p1ut = 48,
  kV3OffsetBaroPress2pa = 54,
  kV3OffsetBaroTempCdeg = 56,
  kV3OffsetGpsLatE7 = 58,
  kV3OffsetGpsLonE7 = 62,
  kV3OffsetGpsAltDmOff = 66,
  kV3OffsetGpsVelDCms = 68,
  kV3OffsetGpsSpeedCms = 70,
  kV3OffsetGpsSatsFix = 72,
  kV3OffsetBqAndAuxSense = 73,
  kV3OffsetAltAglDmOff = 74,
  kV3OffsetVelZCms = 76,
  kV3OffsetQNbS3 = 78,
  kV3OffsetBatteryMv = 84,
  kV3OffsetPeerFlags = 86,
  kV3OffsetPeerAuthorityAndState = 87,
  kV3OffsetPeerChAndGnss = 88,
  kV3OffsetPeerAge20ms = 89,
  kV3OffsetPeerBootAndSeq = 90,
  kV3OffsetPeerInhibitBits = 92,
  kV3OffsetPeerCfgRev = 94,
  kV3OffsetPeerFaultFlags = 96,
  kV3OffsetPeerAltAglDmOff = 98,
  kV3OffsetPeerVelZCms = 100,
  kV3OffsetCrc16 = 102,
};

}  // namespace protocol
}  // namespace rocket
