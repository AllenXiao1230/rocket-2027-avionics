#!/usr/bin/env python3
"""Unified verification runner for Rocket 2027 avionics & ground station."""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path

CODE_ROOT = Path(__file__).resolve().parents[1]


@dataclass
class CheckResult:
    name: str
    passed: bool
    duration_s: float
    note: str = ""


def _find_python() -> str:
    venv_py = CODE_ROOT / "apps" / "ground_station" / ".venv" / "bin" / "python"
    if venv_py.is_file() and os.access(venv_py, os.X_OK):
        return str(venv_py)
    return sys.executable


def _find_pio() -> str | None:
    which_pio = shutil.which("pio")
    if which_pio:
        return which_pio
    penv_pio = Path.home() / ".platformio" / "penv" / "bin" / "pio"
    if penv_pio.is_file() and os.access(penv_pio, os.X_OK):
        return str(penv_pio)
    return None


def _has_module(python_bin: str, module_name: str) -> bool:
    proc = subprocess.run(
        [python_bin, "-c", f"import importlib.util, sys; sys.exit(0 if importlib.util.find_spec({module_name!r}) else 1)"],
        capture_output=True,
        check=False,
    )
    return proc.returncode == 0


def _run_step(
    name: str,
    cmd: list[str],
    *,
    env: dict[str, str] | None = None,
    allow_fail: bool = False,
) -> CheckResult:
    print(f"\n==> [{name}] {' '.join(cmd)}", flush=True)
    t0 = time.monotonic()
    proc = subprocess.run(cmd, cwd=CODE_ROOT, env=env, check=False)
    dt = time.monotonic() - t0
    ok = proc.returncode == 0
    note = ""
    if not ok and allow_fail:
        note = f"report-only (rc={proc.returncode})"
        ok = True
    elif not ok:
        note = f"rc={proc.returncode}"
    return CheckResult(name=name, passed=ok, duration_s=dt, note=note)


def _gui_smoke_script() -> str:
    return (
        "import sys; "
        "from PyQt5.QtCore import QTimer; "
        "from PyQt5.QtWidgets import QApplication; "
        "sys.path.insert(0, 'apps/ground_station/tools'); "
        "import simulate_v3_stream; "
        "from rocket_ground_station.ui.main_window import MainWindow; "
        "app = QApplication([]); "
        "win = MainWindow(); "
        "win.show(); "
        "frames = simulate_v3_stream.generate_mission_stream(inject_peer_stale=True); "
        "stale_red = False; "
        "\nfor f in frames:\n"
        "    win._on_serial_data(f)\n"
        "    if 'STALE' in win.dual_fc_panel.b_fresh.text() and '#a61d24' in win.dual_fc_panel.b_fresh.styleSheet():\n"
        "        stale_red = True\n"
        "QTimer.singleShot(800, lambda: (win.close(), app.quit())); "
        "rc = app.exec_(); "
        "assert rc == 0, f'exec rc={rc}'; "
        "assert stale_red, 'STALE red badge not observed'; "
        "assert win._pipeline.diagnostics.v3_frames == 120; "
        "assert win._pipeline.diagnostics.parser_crc_failures == 0; "
        "assert len(win.map_view._lats) == 120; "
        "print('GUI_SMOKE_OK v3=120 crc_fail=0 gps_pts=120 stale_red=True')"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description="Run Rocket 2027 checks and builds.")
    parser.add_argument("--fast", action="store_true", help="Schema + tests + native Unity + git diff --check (default)")
    parser.add_argument("--coverage", action="store_true", help="Run pytest with coverage report")
    parser.add_argument("--lint", action="store_true", help="Run ruff lint check (report-only unless --strict)")
    parser.add_argument("--cppcheck", action="store_true", help="Run cppcheck static analysis on pure C++ firmware targets")
    parser.add_argument("--strict", action="store_true", help="Treat --lint findings as failure")
    parser.add_argument("--gui-smoke", action="store_true", help="Run real 120-frame MainWindow smoke test")
    parser.add_argument("--full", action="store_true", help="Run --fast + --gui-smoke + all 12 firmware builds")
    args = parser.parse_args()

    run_fast = args.fast or args.full or not (args.coverage or args.lint or args.gui_smoke or args.cppcheck)
    run_gui = args.gui_smoke or args.full
    run_builds = args.full

    py = _find_python()
    pio = _find_pio()
    base_env = os.environ.copy()
    base_env["PYTHONDONTWRITEBYTECODE"] = "1"
    base_env["PYTHONPATH"] = os.pathsep.join(
        [
            str(CODE_ROOT / "apps" / "ground_station"),
            str(CODE_ROOT / "protocol" / "python"),
        ]
    )

    tmp_cache = Path(tempfile.gettempdir()) / "rocket_2027_checks_cache"
    tmp_cache.mkdir(parents=True, exist_ok=True)
    pytest_cache = str(tmp_cache / "pytest")
    ruff_cache = str(tmp_cache / "ruff")
    cov_data = str(tmp_cache / "coverage")

    results: list[CheckResult] = []
    use_pytest = _has_module(py, "pytest")

    if run_fast:
        results.append(_run_step("schema:generate --check", [py, "protocol/tools/generate_protocol.py", "--check"], env=base_env))
        results.append(_run_step("schema:check", [py, "protocol/tools/check_schema.py"], env=base_env))

        if use_pytest:
            results.append(
                _run_step(
                    "py:pytest (all suites)",
                    [
                        py, "-m", "pytest", "-q",
                        "-o", f"cache_dir={pytest_cache}",
                        "protocol/tests",
                        "apps/ground_station/tests",
                        "firmware/payload/tests",
                    ],
                    env=base_env,
                )
            )
        else:
            results.append(_run_step("py:protocol tests", [py, "-m", "unittest", "discover", "-s", "protocol/tests", "-q"], env=base_env))
            results.append(_run_step("py:ground_station tests", [py, "-m", "unittest", "discover", "-s", "apps/ground_station/tests", "-q"], env=base_env))
            results.append(_run_step("py:payload decoder tests", [py, "-m", "unittest", "discover", "-s", "firmware/payload/tests", "-q"], env=base_env))

        if pio is None:
            results.append(CheckResult("pio:available", False, 0.0, "pio CLI not found"))
        else:
            results.append(_run_step("pio:test flight_core (3 envs)", [pio, "test", "-d", "firmware/flight_core", "-e", "native", "-e", "native_ground_test", "-e", "native_flight_live"]))
            results.append(_run_step("pio:test payload (native)", [pio, "test", "-d", "firmware/payload", "-e", "native"]))
            results.append(_run_step("pio:test camera (native)", [pio, "test", "-d", "firmware/camera", "-e", "native"]))
            results.append(_run_step("pio:test flight_computer (native)", [pio, "test", "-d", "firmware/flight_computer", "-e", "native"]))

        results.append(_run_step("git:diff --check", ["git", "diff", "--check"]))

    if args.coverage:
        if _has_module(py, "pytest_cov"):
            cov_env = base_env.copy()
            cov_env["COVERAGE_FILE"] = cov_data
            results.append(
                _run_step(
                    "py:coverage",
                    [
                        py, "-m", "pytest", "-q",
                        "-o", f"cache_dir={pytest_cache}",
                        "--cov=rocket_protocol",
                        "--cov=rocket_ground_station",
                        "--cov-report=term-missing",
                        "protocol/tests",
                        "apps/ground_station/tests",
                    ],
                    env=cov_env,
                )
            )
        else:
            results.append(CheckResult("py:coverage", False, 0.0, "pytest-cov not installed"))

    if args.lint:
        if _has_module(py, "ruff"):
            results.append(
                _run_step(
                    "py:ruff check",
                    [
                        py, "-m", "ruff", "check",
                        "--config", "pyproject.toml",
                        "--cache-dir", ruff_cache,
                        "protocol",
                        "apps/ground_station/rocket_ground_station",
                        "firmware/payload/tools",
                        "tools",
                    ],
                    env=base_env,
                    allow_fail=not args.strict,
                )
            )
        else:
            results.append(CheckResult("py:ruff check", False, 0.0, "ruff not installed"))

    if args.cppcheck:
        cppcheck_bin = shutil.which("cppcheck")
        if cppcheck_bin:
            results.append(
                _run_step(
                    "cpp:cppcheck (pure C++17)",
                    [
                        cppcheck_bin,
                        "--language=c++",
                        "--enable=warning,performance,portability",
                        "--error-exitcode=1",
                        "--inline-suppr",
                        "--suppress=missingIncludeSystem",
                        "--std=c++17",
                        "-I", "firmware/flight_core/src",
                        "-I", "protocol/cpp/TelemetryProtocol/src",
                        "firmware/flight_core/src",
                        "protocol/cpp/TelemetryProtocol/src",
                        "firmware/payload/src/payload_record.cpp",
                        "firmware/payload/src/restart_log.cpp",
                        "firmware/camera/src/avi_writer.h",
                    ],
                )
            )
        else:
            results.append(CheckResult("cpp:cppcheck (pure C++17)", False, 0.0, "cppcheck not installed"))

    if run_gui:
        results.append(_run_step("gui:MainWindow 120-frame smoke", [py, "-X", "faulthandler", "-c", _gui_smoke_script()], env=base_env))

    if run_builds:
        if pio is None:
            results.append(CheckResult("pio:builds", False, 0.0, "pio CLI not found"))
        else:
            results.append(_run_step("pio:build main_fc (3 envs)", [pio, "run", "-d", "firmware/main_flight_computer", "-e", "rev2_observe_only", "-e", "rev2_ground_test", "-e", "rev2_flight_live"]))
            results.append(_run_step("pio:build backup_fc (3 envs)", [pio, "run", "-d", "firmware/backup_flight_computer", "-e", "rev2_observe_only", "-e", "rev2_ground_test", "-e", "rev2_flight_live"]))
            results.append(_run_step("pio:build ground_receiver (3 envs)", [pio, "run", "-d", "firmware/ground_receiver", "-e", "esp32-s3-ground-receiver-uart0", "-e", "esp32-s3-ground-receiver-usb-cdc", "-e", "ground_terminal_rev2"]))
            results.append(_run_step("pio:build camera (esp32cam_ov5640)", [pio, "run", "-d", "firmware/camera"]))
            results.append(_run_step("pio:build payload (2 envs)", [pio, "run", "-d", "firmware/payload", "-e", "payload_ads7253", "-e", "payload_bench_internal_adc"]))

    print("\n=== SUMMARY ===")
    failed = 0
    total_s = 0.0
    for r in results:
        total_s += r.duration_s
        status = "PASS" if r.passed else "FAIL"
        if not r.passed:
            failed += 1
        suffix = f" ({r.note})" if r.note else ""
        print(f"  [{status}] {r.name:<36} {r.duration_s:6.2f}s{suffix}")
    print(f"Total: {len(results)} steps, {failed} failed, {total_s:.2f}s")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
