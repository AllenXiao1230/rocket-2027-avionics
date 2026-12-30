"""Widget-level GUI regression tests (reuses one shared QApplication)."""

from __future__ import annotations

import csv
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

_APP_ROOT = Path(__file__).resolve().parents[1]
if str(_APP_ROOT) not in sys.path:
    sys.path.insert(0, str(_APP_ROOT))
_TOOLS = _APP_ROOT / "tools"
if str(_TOOLS) not in sys.path:
    sys.path.insert(0, str(_TOOLS))

from rocket_protocol import (  # noqa: E402
    CMD_V3_ACK_STATUS_ACCEPTED,
    CMD_V3_CMD_CODE_ARM_REQUEST,
    ChallengeRespV3,
)

from rocket_ground_station.application.commands import ConnectionMode  # noqa: E402
from rocket_ground_station.application.csv_logger import TelemetryCsvLogger  # noqa: E402
from rocket_ground_station.application.models import EspNowMaintReply  # noqa: E402
from rocket_ground_station.application.telemetry_pipeline import TelemetryPipeline  # noqa: E402
import simulate_v3_stream  # noqa: E402

_GUI_IMPORT_ERROR = ""
try:
    import matplotlib  # noqa: F401, E402
    from PyQt5.Qt3DCore import QEntity  # noqa: F401, E402
    from PyQt5.QtWidgets import QApplication  # noqa: E402

    from map_view import MapView  # noqa: E402
    from plot_panel import PlotPanel  # noqa: E402
    from rocket_ground_station.ui.command_v3_panel import CommandV3Panel  # noqa: E402
    from rocket_ground_station.ui.dual_fc_panel import DualFcPanel  # noqa: E402
    from rocket_ground_station.ui.main_window import MainWindow  # noqa: E402

    _HAS_GUI_DEPS = True
except ImportError as exc:
    _HAS_GUI_DEPS = False
    _GUI_IMPORT_ERROR = str(exc)


def _ensure_qapp() -> QApplication:
    app = QApplication.instance()
    if app is None:
        app = QApplication([])
    assert isinstance(app, QApplication)
    return app


@unittest.skipUnless(_HAS_GUI_DEPS, f"GUI dependencies unavailable: {_GUI_IMPORT_ERROR}")
class GuiWidgetsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.app = _ensure_qapp()

    def test_dual_fc_panel_and_stale_badge(self) -> None:
        panel = DualFcPanel()
        pipeline = TelemetryPipeline()
        frames = simulate_v3_stream.generate_mission_stream(inject_peer_stale=True)
        stale_red = False
        for raw in frames:
            for snap in pipeline.feed(raw):
                panel.update_snapshot(snap)
                if "STALE" in panel.b_fresh.text() and "#a61d24" in panel.b_fresh.styleSheet():
                    stale_red = True
        self.assertTrue(stale_red)
        self.assertEqual(panel.m_state.text(), "LANDED")
        self.assertEqual(panel.m_heading.text(), "NONE")
        panel.close()

    def test_command_v3_panel_psk_challenge_maint_and_reset(self) -> None:
        panel = CommandV3Panel()
        panel.psk_hex_edit.setText("01" * 16)
        panel._on_apply_hex_psk()
        self.assertEqual(panel.psk_hex_edit.text(), "")
        self.assertIn("CUSTOM PSK LOADED", panel.psk_badge.text())

        panel.psk_hex_edit.setText("abcd")
        panel._on_apply_hex_psk()
        self.assertEqual(panel.psk_hex_edit.text(), "")
        self.assertIn("PSK REJECTED", panel.log_view.toPlainText())

        resp = ChallengeRespV3(
            source_id=1,
            status=CMD_V3_ACK_STATUS_ACCEPTED,
            cmd_code=CMD_V3_CMD_CODE_ARM_REQUEST,
            session_id=9,
            main_nonce=b"\xAA\xBB" + b"\x00" * 6,
            backup_nonce=b"\xCC\xDD" + b"\x00" * 6,
            session_counter=3,
            ttl_ms=5000,
        )
        panel.handle_reply(resp)
        self.assertTrue(panel.send_signed_btn.isEnabled())
        self.assertIn("AABB", panel.challenge_label.text())
        self.assertIn("CCDD", panel.challenge_label.text())
        self.assertIn("ttl=5000ms", panel.challenge_label.text())

        panel.handle_maint_reply(
            EspNowMaintReply(
                fc_id=2,
                flight_state=1,
                fault_flags=0x0001,
                inhibit_bits=0x0005,
                battery_mv=8100,
                gnss_qual_flags=0x03,
                cal_status=1,
                uptime_ms=4321,
            )
        )
        self.assertEqual(panel.maint_fc.text(), "BACKUP (U15)")
        self.assertEqual(panel.maint_uptime.text(), "4321")

        panel.reset_session()
        self.assertFalse(panel.send_signed_btn.isEnabled())
        self.assertEqual(panel.challenge_label.text(), "Challenge: NONE")
        panel.close()

    def test_plot_panel_dirty_flag_and_reset(self) -> None:
        panel = PlotPanel()
        self.assertFalse(panel._dirty)
        panel.update_altitude(100.0, 98.5)
        self.assertTrue(panel._dirty)
        panel._redraw()
        self.assertFalse(panel._dirty)
        self.assertEqual(len(panel._alts), 1)
        self.assertEqual(len(panel._bkp_alts), 1)
        panel.reset()
        self.assertEqual(len(panel._alts), 0)
        self.assertEqual(len(panel._bkp_alts), 0)
        self.assertFalse(panel._dirty)
        panel.close()

    def test_map_view_bounded_deque_and_throttled_redraw(self) -> None:
        view = MapView()
        self.assertEqual(view._lats.maxlen, MapView.MAX_POINTS)
        for i in range(MapView.MAX_POINTS + 20):
            view.update_gps(22.25 + i * 1e-5, 120.89 + i * 1e-5, float(i))
        self.assertEqual(len(view._lats), MapView.MAX_POINTS)
        self.assertTrue(view._dirty)
        view._redraw()
        self.assertFalse(view._dirty)
        view.reset_path()
        self.assertEqual(len(view._lats), 0)
        self.assertFalse(view._dirty)
        view.close()

    def test_main_window_logging_and_disconnect_reset(self) -> None:
        win = MainWindow()
        try:
            with tempfile.TemporaryDirectory() as tmp:
                win._logger = TelemetryCsvLogger(tmp, include_v3_columns=True, raw_bin_sidecar=True)
                win._connection_mode = ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART
                win.command_v3_panel.set_connection_mode(ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART)

                frames = simulate_v3_stream.generate_mission_stream(inject_peer_stale=True)
                for raw in frames:
                    win._on_serial_data(raw)

                csv_path = win._logger.path
                raw_path = win._logger.raw_path
                win._stop_serial()
                win._close_logger()

                self.assertEqual(win._connection_mode, ConnectionMode.LORA_GROUND_RECEIVER)
                self.assertFalse(win.command_v3_panel.send_signed_btn.isEnabled())
                self.assertTrue(csv_path.is_file())
                assert raw_path is not None
                self.assertEqual(raw_path.stat().st_size, sum(len(f) for f in frames))
                with csv_path.open(encoding="utf-8", newline="") as fp:
                    rows = list(csv.DictReader(fp))
                self.assertEqual(len(rows), 120)
                self.assertIn("v3_peer_alt_agl_m", rows[0])
                self.assertEqual(rows[-1]["v3_flight_state_raw"], "7")
        finally:
            win.close()

    def test_direct_script_file_launch_survives_macos_open_file_event(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp) / "launch_check.py"
            script.write_text(
                "\n".join(
                    [
                        "import sys",
                        f"sys.path.insert(0, {str(_APP_ROOT)!r})",
                        "from rocket_ground_station.ui.qt_bootstrap import ensure_qt_plugin_path",
                        "ensure_qt_plugin_path()",
                        "from PyQt5.QtCore import QTimer",
                        "from PyQt5.QtWidgets import QApplication",
                        "from gui_main import MainWindow",
                        "app = QApplication(sys.argv)",
                        "win = MainWindow()",
                        "win.show()",
                        "QTimer.singleShot(300, lambda: (win.close(), app.quit()))",
                        "sys.exit(app.exec())",
                    ]
                )
                + "\n",
                encoding="utf-8",
            )
            proc = subprocess.run(
                [sys.executable, str(script)],
                capture_output=True,
                text=True,
                timeout=15,
                check=False,
            )
            self.assertEqual(
                proc.returncode,
                0,
                f"stdout={proc.stdout!r} stderr={proc.stderr!r}",
            )


if __name__ == "__main__":
    unittest.main()
