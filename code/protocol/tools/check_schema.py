#!/usr/bin/env python3
"""Fail CI when schema, generated constants, or golden vectors drift."""

from __future__ import annotations

import importlib.util
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCHEMA = ROOT / "schema" / "telemetry_v2.json"
GENERATED_PY = ROOT / "python" / "rocket_protocol" / "generated.py"
GENERATED_CPP = (
    ROOT
    / "cpp"
    / "TelemetryProtocol"
    / "src"
    / "TelemetryV2Generated.h"
)
GOLDEN_VECTORS = ROOT / "golden_frames" / "vectors.json"
CPP_GOLDEN_TEST = (
    ROOT.parent
    / "firmware"
    / "flight_computer"
    / "test"
    / "test_telemetry_protocol"
    / "test_main.cpp"
)


def load_generated_python():
    spec = importlib.util.spec_from_file_location(
        "rocket_protocol_generated", GENERATED_PY
    )
    module = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    spec.loader.exec_module(module)
    return module


def main() -> int:
    subprocess.run(
        [sys.executable, str(ROOT / "tools" / "generate_protocol.py"), "--check"],
        check=True,
    )

    schema = json.loads(SCHEMA.read_text())
    assert schema["version"] == 2
    assert schema["frame_length"] == 64
    assert schema["sync_hex"].lower() == "a55a"

    occupied = [False] * schema["frame_length"]
    for field in schema["fields"]:
        start = field["offset"]
        end = start + field["size"]
        assert 0 <= start < end <= schema["frame_length"], field["name"]
        for offset in range(start, end):
            assert not occupied[offset], (field["name"], offset)
            occupied[offset] = True
    assert all(occupied), "schema must cover every byte exactly once"

    generated = load_generated_python()
    assert schema["version"] == generated.V2_VERSION
    assert schema["frame_length"] == generated.V2_FRAME_LENGTH
    assert generated.V2_SYNC.hex().upper() == schema["sync_hex"]

    python_flag_names = {
        "gps_position": "VALID_GPS_POSITION",
        "gps_altitude": "VALID_GPS_ALTITUDE",
        "gps_speed": "VALID_GPS_SPEED",
        "satellite_count": "VALID_SATELLITE_COUNT",
        "attitude": "VALID_ATTITUDE",
        "heading": "VALID_HEADING",
        "gyro": "VALID_GYRO",
        "acceleration": "VALID_ACCELERATION",
        "baro_altitude": "VALID_BARO_ALTITUDE",
        "battery": "VALID_BATTERY",
        "servo_power": "VALID_SERVO_POWER",
        "servo_angle": "VALID_SERVO_ANGLE",
        "flight_state": "VALID_FLIGHT_STATE",
        "error_code": "VALID_ERROR_CODE",
        "water": "VALID_WATER",
    }
    for schema_name, bit in schema["valid_flags"].items():
        assert getattr(generated, python_flag_names[schema_name]) == 1 << bit

    for field in schema["fields"]:
        offset_name = f"OFFSET_{field['name'].upper()}"
        assert getattr(generated, offset_name) == field["offset"]

    vectors = json.loads(GOLDEN_VECTORS.read_text())
    expected_hex = vectors["telemetry_v2_nominal"]["expected_hex"].lower()
    cpp_test = CPP_GOLDEN_TEST.read_text()
    array_match = re.search(
        r"kExpectedNominalFrame\[64\]\s*=\s*\{(.*?)\};",
        cpp_test,
        re.DOTALL,
    )
    assert array_match is not None
    cpp_golden_hex = "".join(
        re.findall(r"0x([0-9a-fA-F]{2})", array_match.group(1))
    )
    assert cpp_golden_hex.lower() == expected_hex

    cpp = GENERATED_CPP.read_text()
    cpp_constants = {
        name: int(value, 0)
        for name, value in re.findall(
            r"constexpr uint8_t (kTelemetryV2\w+) = ([^;]+);", cpp
        )
    }
    assert cpp_constants["kTelemetryV2Version"] == schema["version"]
    assert cpp_constants["kTelemetryV2FrameLength"] == schema["frame_length"]
    assert cpp_constants["kTelemetryV2MessageType"] == schema["message_type"]

    # Validate Telemetry v3 (104-byte) schema and generated constants
    schema_v3 = json.loads((ROOT / "schema" / "telemetry_v3.json").read_text())
    assert schema_v3["version"] == 3
    assert schema_v3["frame_length"] == 104
    assert schema_v3["sync_hex"].lower() == "a55a"
    occ_v3 = [False] * schema_v3["frame_length"]
    for field in schema_v3["fields"]:
        s = field["offset"]
        e = s + field["size"]
        assert 0 <= s < e <= schema_v3["frame_length"], field["name"]
        for off in range(s, e):
            assert not occ_v3[off], (field["name"], off)
            occ_v3[off] = True
    assert all(occ_v3), "telemetry_v3 schema must cover every byte exactly once"

    gen_v3_spec = importlib.util.spec_from_file_location(
        "rocket_protocol_generated_v3",
        ROOT / "python" / "rocket_protocol" / "generated_v3.py",
    )
    gen_v3 = importlib.util.module_from_spec(gen_v3_spec)
    assert gen_v3_spec.loader is not None
    gen_v3_spec.loader.exec_module(gen_v3)
    assert schema_v3["version"] == gen_v3.V3_VERSION
    assert schema_v3["frame_length"] == gen_v3.V3_FRAME_LENGTH
    for field in schema_v3["fields"]:
        assert getattr(gen_v3, f"V3_OFFSET_{field['name'].upper()}") == field["offset"]

    # Validate Command v3 schema byte coverage for every message type
    cmd_v3 = json.loads((ROOT / "schema" / "command_v3.json").read_text())
    assert cmd_v3["version"] == 3
    for msg_name, spec in cmd_v3["messages"].items():
        occ = [False] * spec["frame_length"]
        for field in spec["fields"]:
            s = field["offset"]
            e = s + field["size"]
            assert 0 <= s < e <= spec["frame_length"], (msg_name, field["name"])
            for off in range(s, e):
                assert not occ[off], (msg_name, field["name"], off)
                occ[off] = True
        assert all(occ), f"command_v3.{msg_name} must cover every byte exactly once"
        assert getattr(gen_v3, f"CMD_V3_MSG_{msg_name.upper()}") == spec["msg_type"]
        assert getattr(gen_v3, f"CMD_V3_LEN_{msg_name.upper()}") == spec["frame_length"]

    # Check golden vectors_v3.json matches C++ golden array
    v3_vec = json.loads((ROOT / "golden_frames" / "vectors_v3.json").read_text())
    expected_v3_hex = v3_vec["telemetry_v3_nominal"]["expected_hex"].lower()
    assert len(bytes.fromhex(expected_v3_hex)) == 104
    assert len(bytes.fromhex(v3_vec["command_v3_signed_nominal"]["expected_hex"])) == 34

    cpp_v3_test = (
        ROOT.parent
        / "firmware"
        / "flight_core"
        / "test"
        / "test_telemetry_v3"
        / "test_main.cpp"
    ).read_text()
    v3_array_match = re.search(
        r"kExpectedV3GoldenHex\[104\]\s*=\s*\{(.*?)\};",
        cpp_v3_test,
        re.DOTALL,
    )
    assert v3_array_match is not None, "missing kExpectedV3GoldenHex[104]"
    cpp_v3_hex = "".join(
        re.findall(r"0x([0-9a-fA-F]{2})", v3_array_match.group(1))
    ).lower()
    assert cpp_v3_hex == expected_v3_hex, "C++ v3 golden hex drifted from vectors_v3.json"

    print("telemetry v2/v3 & command v3 schema/generated constants/golden vectors: OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
