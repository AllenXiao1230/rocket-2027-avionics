#!/usr/bin/env python3
"""Generate language constants from the canonical telemetry v2 schema."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys


ROOT = Path(__file__).resolve().parents[1]
SCHEMA_PATH = ROOT / "schema" / "telemetry_v2.json"
SCHEMA_V3_PATH = ROOT / "schema" / "telemetry_v3.json"
CMD_V3_SCHEMA_PATH = ROOT / "schema" / "command_v3.json"
PYTHON_PATH = ROOT / "python" / "rocket_protocol" / "generated.py"
PYTHON_V3_PATH = ROOT / "python" / "rocket_protocol" / "generated_v3.py"
CPP_PATH = (
    ROOT / "cpp" / "TelemetryProtocol" / "src" / "TelemetryV2Generated.h"
)
CPP_V3_PATH = (
    ROOT / "cpp" / "TelemetryProtocol" / "src" / "TelemetryV3Generated.h"
)
CPP_CMD_V3_PATH = (
    ROOT / "cpp" / "TelemetryProtocol" / "src" / "CommandV3Generated.h"
)


def snake_constant(name: str) -> str:
    return re.sub(r"[^A-Za-z0-9]+", "_", name).upper()


def pascal(name: str) -> str:
    return "".join(part.capitalize() for part in name.split("_"))


def render_python(schema: dict) -> str:
    sync = bytes.fromhex(schema["sync_hex"])
    lines = [
        '"""Generated constants for telemetry v2.',
        "",
        "Source: protocol/schema/telemetry_v2.json",
        "Regenerate/check with protocol/tools/generate_protocol.py.",
        '"""',
        "",
        f'V2_SYNC = b"\\x{sync[0]:02x}\\x{sync[1]:02x}"',
        f'V2_VERSION = {schema["version"]}',
        f'V2_FRAME_LENGTH = {schema["frame_length"]}',
        f'V2_MESSAGE_TYPE_TELEMETRY = {schema["message_type"]}',
        "",
    ]
    for name, bit in schema["valid_flags"].items():
        lines.append(f"VALID_{snake_constant(name)} = 1 << {bit}")
    lines.append("")
    source_names = {
        "heading_from_imu": "SOURCE_HEADING_IMU",
        "heading_from_gps": "SOURCE_HEADING_GPS",
        "state_altitude_from_baro": "SOURCE_STATE_ALTITUDE_BARO",
        "state_altitude_from_gps": "SOURCE_STATE_ALTITUDE_GPS",
    }
    for name, bit in schema["source_flags"].items():
        lines.append(f"{source_names[name]} = 1 << {bit}")
    lines.extend(
        [
            "",
            "INVALID_I32 = -(1 << 31)",
            "INVALID_I16 = -(1 << 15)",
            "INVALID_U16 = (1 << 16) - 1",
            "INVALID_U8 = (1 << 8) - 1",
            "",
            "# Wire offsets are generated so parsers never duplicate the schema.",
        ]
    )
    for field in schema["fields"]:
        lines.append(
            f'OFFSET_{snake_constant(field["name"])} = {field["offset"]}'
        )
    checksum_end = schema["checksum"]["covered_offsets"][1]
    lines.append(f"CRC_COVERED_LENGTH = {checksum_end + 1}")
    lines.append("")
    return "\n".join(lines)


def render_cpp(schema: dict) -> str:
    sync = bytes.fromhex(schema["sync_hex"])
    lines = [
        "#pragma once",
        "",
        "#include <stdint.h>",
        "",
        "namespace rocket {",
        "namespace protocol {",
        "",
        f"constexpr uint8_t kTelemetryV2Sync0 = 0x{sync[0]:02X};",
        f"constexpr uint8_t kTelemetryV2Sync1 = 0x{sync[1]:02X};",
        f'constexpr uint8_t kTelemetryV2Version = {schema["version"]};',
        (
            "constexpr uint8_t kTelemetryV2FrameLength = "
            f'{schema["frame_length"]};'
        ),
        (
            "constexpr uint8_t kTelemetryV2MessageType = "
            f'{schema["message_type"]};'
        ),
        "enum TelemetryValidFlag : uint32_t {",
    ]
    for name, bit in schema["valid_flags"].items():
        lines.append(f"  kValid{pascal(name)} = 1UL << {bit},")
    lines.extend(["};", "", "enum TelemetrySourceFlag : uint8_t {"])
    source_names = {
        "heading_from_imu": "kSourceHeadingImu",
        "heading_from_gps": "kSourceHeadingGps",
        "state_altitude_from_baro": "kSourceStateAltitudeBaro",
        "state_altitude_from_gps": "kSourceStateAltitudeGps",
    }
    for name, bit in schema["source_flags"].items():
        lines.append(f"  {source_names[name]} = 1U << {bit},")
    lines.extend(
        [
            "};",
            "",
            "enum TelemetryV2Offset : uint8_t {",
        ]
    )
    for field in schema["fields"]:
        lines.append(
            f'  kOffset{pascal(field["name"])} = {field["offset"]},'
        )
    checksum_end = schema["checksum"]["covered_offsets"][1]
    lines.extend(
        [
            "};",
            "",
            f"constexpr uint8_t kCrcCoveredLength = {checksum_end + 1};",
            "constexpr int32_t kInvalidI32 = INT32_MIN;",
            "constexpr int16_t kInvalidI16 = INT16_MIN;",
            "constexpr uint16_t kInvalidU16 = UINT16_MAX;",
            "constexpr uint8_t kInvalidU8 = UINT8_MAX;",
            "",
            "}  // namespace protocol",
            "}  // namespace rocket",
            "",
        ]
    )
    return "\n".join(lines)


def check_or_write(path: Path, content: str, check: bool) -> bool:
    current = path.read_text(encoding="utf-8") if path.exists() else None
    if current == content:
        return True
    if check:
        print(f"generated file is stale: {path.relative_to(ROOT.parent)}")
        return False
    path.write_text(content, encoding="utf-8")
    print(f"generated {path.relative_to(ROOT.parent)}")
    return True


def render_python_v3(schema_v3: dict, cmd_v3: dict) -> str:
    sync = bytes.fromhex(schema_v3["sync_hex"])
    sc = schema_v3["scaling"]
    lines = [
        '"""Generated constants for Telemetry v3 and Command v3.',
        "",
        "Sources: protocol/schema/telemetry_v3.json, protocol/schema/command_v3.json",
        "Regenerate/check with protocol/tools/generate_protocol.py.",
        '"""',
        "",
        f'V3_SYNC = b"\\x{sync[0]:02x}\\x{sync[1]:02x}"',
        f'V3_VERSION = {schema_v3["version"]}',
        f'V3_FRAME_LENGTH = {schema_v3["frame_length"]}',
        f'V3_MESSAGE_TYPE_TELEMETRY = {schema_v3["message_type"]}',
        f'V3_CRC_COVERED_LENGTH = {schema_v3["checksum"]["covered_offsets"][1] + 1}',
        "",
        f'V3_ALT_OFFSET_M = {sc["alt_offset_m"]!r}',
        f'V3_ALT_SCALE_M = {sc["alt_scale_m"]!r}',
        f'V3_ALT_MAX_RAW = {sc["alt_max_raw"]}',
        f'V3_PRESS_SCALE_PA = {sc["press_scale_pa"]!r}',
        f'V3_PRESS_MAX_RAW = {sc["press_max_raw"]}',
        f'V3_PEER_AGE_SCALE_MS = {sc["peer_age_scale_ms"]}',
        f'V3_PEER_AGE_STALE_RAW = {sc["peer_age_stale_raw"]}',
        "",
    ]
    for enum_name, items in schema_v3["enums"].items():
        prefix = snake_constant(enum_name)
        for k, v in items.items():
            lines.append(f"V3_{prefix}_{snake_constant(k)} = {v}")
        lines.append("")
    for name, bit in schema_v3["valid_flags"].items():
        lines.append(f"V3_VALID_{snake_constant(name)} = 1 << {bit}")
    lines.append("")
    for name, bit in schema_v3["fault_flags"].items():
        lines.append(f"V3_FAULT_{snake_constant(name)} = 1 << {bit}")
    lines.append("")
    for name, bit in schema_v3["inhibit_bits"].items():
        lines.append(f"V3_INHIBIT_{snake_constant(name)} = 1 << {bit}")
    lines.append("")
    for name, bit in schema_v3["peer_flags"].items():
        lines.append(f"V3_PEER_{snake_constant(name)} = 1 << {bit}")
    lines.append("")
    for name, bit in schema_v3["gnss_qual_flags"].items():
        lines.append(f"V3_GNSS_QUAL_{snake_constant(name)} = 1 << {bit}")
    lines.append("")
    for field in schema_v3["fields"]:
        lines.append(f'V3_OFFSET_{snake_constant(field["name"])} = {field["offset"]}')
    lines.append("")
    lines.append("# Command v3 constants")
    for enum_name, items in cmd_v3["enums"].items():
        prefix = snake_constant(enum_name)
        for k, v in items.items():
            lines.append(f"CMD_V3_{prefix}_{snake_constant(k)} = {v}")
        lines.append("")
    for name, bit in cmd_v3["reject_bits"].items():
        lines.append(f"CMD_V3_REJECT_{snake_constant(name)} = 1 << {bit}")
    lines.append("")
    for msg_name, spec in cmd_v3["messages"].items():
        mp = snake_constant(msg_name)
        lines.append(f'CMD_V3_MSG_{mp} = {spec["msg_type"]}')
        lines.append(f'CMD_V3_LEN_{mp} = {spec["frame_length"]}')
        lines.append(f'CMD_V3_CRC_LEN_{mp} = {spec["crc_covered_length"]}')
        for f in spec["fields"]:
            lines.append(f'CMD_V3_OFFSET_{mp}_{snake_constant(f["name"])} = {f["offset"]}')
        lines.append("")
    return "\n".join(lines)


def render_cpp_v3(schema_v3: dict) -> str:
    sync = bytes.fromhex(schema_v3["sync_hex"])
    sc = schema_v3["scaling"]
    lines = [
        "#pragma once",
        "",
        "#include <stdint.h>",
        "",
        "// Generated from protocol/schema/telemetry_v3.json",
        "// Regenerate with protocol/tools/generate_protocol.py.",
        "",
        "namespace rocket {",
        "namespace protocol {",
        "",
        f"constexpr uint8_t kTelemetryV3Sync0 = 0x{sync[0]:02X};",
        f"constexpr uint8_t kTelemetryV3Sync1 = 0x{sync[1]:02X};",
        f'constexpr uint8_t kTelemetryV3Version = {schema_v3["version"]};',
        f'constexpr uint8_t kTelemetryV3FrameLength = {schema_v3["frame_length"]};',
        f'constexpr uint8_t kTelemetryV3MessageType = {schema_v3["message_type"]};',
        f'constexpr uint8_t kTelemetryV3CrcCoveredLength = {schema_v3["checksum"]["covered_offsets"][1] + 1};',
        "",
        f'constexpr float kV3AltOffsetM = {sc["alt_offset_m"]}f;',
        f'constexpr float kV3AltScaleM = {sc["alt_scale_m"]}f;',
        f'constexpr uint16_t kV3AltMaxRaw = {sc["alt_max_raw"]};',
        f'constexpr float kV3PressScalePa = {sc["press_scale_pa"]}f;',
        f'constexpr uint16_t kV3PressMaxRaw = {sc["press_max_raw"]};',
        f'constexpr uint32_t kV3PeerAgeScaleMs = {sc["peer_age_scale_ms"]};',
        f'constexpr uint8_t kV3PeerAgeStaleRaw = {sc["peer_age_stale_raw"]};',
        "",
    ]
    for enum_name, items in schema_v3["enums"].items():
        etype = f"V3{pascal(enum_name)}"
        lines.append(f"enum class {etype} : uint8_t {{")
        for k, v in items.items():
            lines.append(f"  k{pascal(k)} = {v},")
        lines.extend(["};", ""])
    for flag_group, cpp_name, utype, suffix in [
        ("valid_flags", "V3ValidFlag", "uint16_t", "U"),
        ("fault_flags", "V3FaultFlag", "uint16_t", "U"),
        ("inhibit_bits", "V3InhibitBit", "uint16_t", "U"),
        ("peer_flags", "V3PeerFlag", "uint8_t", "U"),
        ("gnss_qual_flags", "V3GnssQualFlag", "uint8_t", "U"),
    ]:
        lines.append(f"enum {cpp_name} : {utype} {{")
        prefix = cpp_name.replace("Flag", "").replace("Bit", "")
        for name, bit in schema_v3[flag_group].items():
            lines.append(f"  k{prefix}{pascal(name)} = static_cast<{utype}>(1{suffix} << {bit}),")
        lines.extend(["};", ""])
    lines.append("enum TelemetryV3Offset : uint8_t {")
    for field in schema_v3["fields"]:
        lines.append(f'  kV3Offset{pascal(field["name"])} = {field["offset"]},')
    lines.extend([
        "};",
        "",
        "}  // namespace protocol",
        "}  // namespace rocket",
        "",
    ])
    return "\n".join(lines)


def render_cpp_cmd_v3(cmd_v3: dict) -> str:
    sync = bytes.fromhex(cmd_v3["sync_hex"])
    lines = [
        "#pragma once",
        "",
        "#include <stdint.h>",
        "",
        "// Generated from protocol/schema/command_v3.json",
        "// Regenerate with protocol/tools/generate_protocol.py.",
        "",
        "namespace rocket {",
        "namespace protocol {",
        "",
        f"constexpr uint8_t kCommandV3Sync0 = 0x{sync[0]:02X};",
        f"constexpr uint8_t kCommandV3Sync1 = 0x{sync[1]:02X};",
        f'constexpr uint8_t kCommandV3Version = {cmd_v3["version"]};',
        "",
    ]
    for enum_name, items in cmd_v3["enums"].items():
        etype = f"CmdV3{pascal(enum_name)}"
        lines.append(f"enum class {etype} : uint8_t {{")
        for k, v in items.items():
            lines.append(f"  k{pascal(k)} = {v},")
        lines.extend(["};", ""])
    lines.append("enum CmdV3RejectBit : uint16_t {")
    for name, bit in cmd_v3["reject_bits"].items():
        lines.append(f"  kCmdV3Reject{pascal(name)} = static_cast<uint16_t>(1U << {bit}),")
    lines.extend(["};", ""])
    for msg_name, spec in cmd_v3["messages"].items():
        mp = pascal(msg_name)
        lines.append(f'constexpr uint8_t kCmdV3Msg{mp} = {spec["msg_type"]};')
        lines.append(f'constexpr uint8_t kCmdV3Len{mp} = {spec["frame_length"]};')
        lines.append(f'constexpr uint8_t kCmdV3CrcLen{mp} = {spec["crc_covered_length"]};')
        lines.append(f"enum CmdV3Offset{mp} : uint8_t {{")
        for f in spec["fields"]:
            lines.append(f'  kCmdV3{mp}{pascal(f["name"])} = {f["offset"]},')
        lines.extend(["};", ""])
    lines.extend([
        "}  // namespace protocol",
        "}  // namespace rocket",
        "",
    ])
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail without writing when generated files differ",
    )
    args = parser.parse_args()
    schema = json.loads(SCHEMA_PATH.read_text(encoding="utf-8"))
    schema_v3 = json.loads(SCHEMA_V3_PATH.read_text(encoding="utf-8"))
    cmd_v3 = json.loads(CMD_V3_SCHEMA_PATH.read_text(encoding="utf-8"))
    ok = check_or_write(PYTHON_PATH, render_python(schema), args.check)
    ok = check_or_write(CPP_PATH, render_cpp(schema), args.check) and ok
    ok = check_or_write(PYTHON_V3_PATH, render_python_v3(schema_v3, cmd_v3), args.check) and ok
    ok = check_or_write(CPP_V3_PATH, render_cpp_v3(schema_v3), args.check) and ok
    ok = check_or_write(CPP_CMD_V3_PATH, render_cpp_cmd_v3(cmd_v3), args.check) and ok
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
