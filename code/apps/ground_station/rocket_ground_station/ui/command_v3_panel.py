"""PyQt5 two-step Challenge-Response Command v3 console, PSK loader, and ESP-NOW maint viewer."""

from __future__ import annotations

import sys
import time
from importlib.util import find_spec
from pathlib import Path

if find_spec("rocket_protocol") is None:
    for _parent in Path(__file__).resolve().parents:
        _candidate = _parent / "protocol" / "python"
        if (_candidate / "rocket_protocol").is_dir():
            sys.path.insert(0, str(_candidate))
            break

from PyQt5.QtCore import QTimer, pyqtSignal
from PyQt5.QtWidgets import (
    QComboBox,
    QFileDialog,
    QFormLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QMessageBox,
    QPushButton,
    QTextEdit,
    QVBoxLayout,
    QWidget,
)
from rocket_protocol import (
    CMD_V3_CMD_CODE_ARM_REQUEST,
    CMD_V3_CMD_CODE_CAL_READ,
    CMD_V3_CMD_CODE_DISARM_REQUEST,
    CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE,
    CMD_V3_CMD_CODE_GROUND_TEST_ACTUATE,
    CMD_V3_CMD_CODE_GROUND_TEST_ENTER,
    CMD_V3_CMD_CODE_GROUND_TEST_EXIT,
    CMD_V3_CMD_CODE_MAINT_DIAG_PEEK,
    CMD_V3_CMD_CODE_RTC_SYNC,
    V3_FLIGHT_STATE_SAFE,
    V3_INHIBIT_PHYSICAL_SAFE_ASSERTED,
    ChallengeRespV3,
    DualAckV3,
)

from rocket_ground_station.application.command_v3_client import (
    CommandV3Client,
    convert_v3_bin_to_csv,
    load_psk_bytes,
)
from rocket_ground_station.application.commands import CommandRejected, ConnectionMode
from rocket_ground_station.application.models import EspNowMaintReply, TelemetrySnapshot
from rocket_ground_station.ui.presentation import (
    UNAVAILABLE_TEXT,
    badge_stylesheet,
    decode_v3_fault_flags,
    decode_v3_inhibit_bits,
)

_BENCH_PSK_DEFAULT = bytes(
    [
        0x52, 0x4B, 0x32, 0x37, 0x5F, 0x42, 0x45, 0x4E,
        0x43, 0x48, 0x5F, 0x50, 0x53, 0x4B, 0x5F, 0x31,
    ]
)

_FC_NAMES = {1: "MAIN (U1)", 2: "BACKUP (U15)"}
_STATE_NAMES = {
    0: "TEST", 1: "SAFE", 2: "READY", 3: "ARMED",
    4: "ASCENT", 5: "APOGEE", 6: "DESCENT", 7: "LANDED", 15: "ABORT",
}


class CommandV3Panel(QWidget):
    """Two-step authorized Command v3 console with PSK loader and 0xE0 maint viewer."""

    tx_requested = pyqtSignal(bytes)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._client = CommandV3Client(_BENCH_PSK_DEFAULT, source_id=1)
        self._connection_mode = ConnectionMode.LORA_GROUND_RECEIVER
        self._flight_state_raw: int | None = None
        self._physical_safe_asserted = False
        self._last_tx_ok = True
        self._ttl_timer = QTimer(self)
        self._ttl_timer.setInterval(250)
        self._ttl_timer.timeout.connect(self._on_ttl_tick)

        outer = QVBoxLayout(self)

        # ---- PSK Key Management ----
        psk_box = QGroupBox("Command v3 PSK Key (never logged or echoed)")
        psk_row = QHBoxLayout(psk_box)
        self.psk_badge = QLabel("BENCH DEFAULT PSK (NON-FLIGHT)")
        self.psk_badge.setStyleSheet(badge_stylesheet("warn"))
        self.psk_hex_edit = QLineEdit()
        self.psk_hex_edit.setEchoMode(QLineEdit.Password)
        self.psk_hex_edit.setPlaceholderText("Enter hex PSK (>= 16 bytes)...")
        self.psk_apply_btn = QPushButton("Apply Hex PSK")
        self.psk_file_btn = QPushButton("Load PSK File...")
        psk_row.addWidget(self.psk_badge)
        psk_row.addWidget(self.psk_hex_edit, 1)
        psk_row.addWidget(self.psk_apply_btn)
        psk_row.addWidget(self.psk_file_btn)
        outer.addWidget(psk_box)

        # ---- Command v3 Console ----
        cmd_box = QGroupBox("Command v3 Challenge-Response Console")
        cmd_layout = QVBoxLayout(cmd_box)

        row1 = QHBoxLayout()
        row1.addWidget(QLabel("Command:"))
        self.cmd_box = QComboBox()
        self.cmd_box.addItem("ARM_REQUEST", CMD_V3_CMD_CODE_ARM_REQUEST)
        self.cmd_box.addItem("DISARM_REQUEST", CMD_V3_CMD_CODE_DISARM_REQUEST)
        self.cmd_box.addItem("GROUND_TEST_ENTER", CMD_V3_CMD_CODE_GROUND_TEST_ENTER)
        self.cmd_box.addItem("GROUND_TEST_EXIT", CMD_V3_CMD_CODE_GROUND_TEST_EXIT)
        self.cmd_box.addItem("GROUND_TEST_ACTUATE", CMD_V3_CMD_CODE_GROUND_TEST_ACTUATE)
        self.cmd_box.addItem("RTC_SYNC", CMD_V3_CMD_CODE_RTC_SYNC)
        row1.addWidget(self.cmd_box)

        row1.addWidget(QLabel("Param0:"))
        self.param0_edit = QLineEdit("0")
        self.param0_edit.setMaximumWidth(120)
        row1.addWidget(self.param0_edit)

        self.req_chal_btn = QPushButton("1. Request Challenge")
        self.send_signed_btn = QPushButton("2. Sign & Send")
        self.send_signed_btn.setEnabled(False)
        row1.addWidget(self.req_chal_btn)
        row1.addWidget(self.send_signed_btn)
        cmd_layout.addLayout(row1)

        row2 = QHBoxLayout()
        self.gnss_cfg_btn = QPushButton("Wired-Only SAFE GNSS Config Write")
        self.gnss_cfg_btn.setEnabled(False)
        self.maint_peek_btn = QPushButton("ESP-NOW Diag Peek (RO)")
        self.maint_cal_btn = QPushButton("ESP-NOW Cal Read (RO)")
        self.csv_btn = QPushButton("Convert v3 .bin -> CSV...")
        row2.addWidget(self.gnss_cfg_btn)
        row2.addWidget(self.maint_peek_btn)
        row2.addWidget(self.maint_cal_btn)
        row2.addWidget(self.csv_btn)
        cmd_layout.addLayout(row2)

        self.challenge_label = QLabel("Challenge: NONE")
        cmd_layout.addWidget(self.challenge_label)

        self.log_view = QTextEdit()
        self.log_view.setReadOnly(True)
        self.log_view.setMaximumHeight(160)
        cmd_layout.addWidget(self.log_view)
        outer.addWidget(cmd_box)

        # ---- ESP-NOW Read-Only Maintenance Reply (0xE0) ----
        maint_box = QGroupBox("ESP-NOW Read-Only Maintenance Reply (0xE0)")
        maint_form = QFormLayout(maint_box)
        self.maint_fc = QLabel(UNAVAILABLE_TEXT)
        self.maint_state = QLabel(UNAVAILABLE_TEXT)
        self.maint_faults = QLabel(UNAVAILABLE_TEXT)
        self.maint_inhibits = QLabel(UNAVAILABLE_TEXT)
        self.maint_batt = QLabel(UNAVAILABLE_TEXT)
        self.maint_gnss = QLabel(UNAVAILABLE_TEXT)
        self.maint_cal = QLabel(UNAVAILABLE_TEXT)
        self.maint_uptime = QLabel(UNAVAILABLE_TEXT)
        maint_form.addRow("FC / State:", self._pair(self.maint_fc, self.maint_state))
        maint_form.addRow("Faults:", self.maint_faults)
        maint_form.addRow("Inhibits:", self.maint_inhibits)
        maint_form.addRow("Battery / GNSS / Cal:", self._triple(self.maint_batt, self.maint_gnss, self.maint_cal))
        maint_form.addRow("Uptime (ms):", self.maint_uptime)
        outer.addWidget(maint_box)

        self.psk_apply_btn.clicked.connect(self._on_apply_hex_psk)
        self.psk_file_btn.clicked.connect(self._on_load_psk_file)
        self.cmd_box.currentIndexChanged.connect(self._on_cmd_changed)
        self.req_chal_btn.clicked.connect(self._on_request_challenge)
        self.send_signed_btn.clicked.connect(self._on_send_signed)
        self.gnss_cfg_btn.clicked.connect(self._on_gnss_config)
        self.maint_peek_btn.clicked.connect(lambda: self._on_maint(CMD_V3_CMD_CODE_MAINT_DIAG_PEEK))
        self.maint_cal_btn.clicked.connect(lambda: self._on_maint(CMD_V3_CMD_CODE_CAL_READ))
        self.csv_btn.clicked.connect(self._on_convert_csv)

    @staticmethod
    def _pair(a: QLabel, b: QLabel) -> QWidget:
        w = QWidget()
        layout = QHBoxLayout(w)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.addWidget(a)
        layout.addWidget(QLabel("|"))
        layout.addWidget(b)
        layout.addStretch(1)
        return w

    @staticmethod
    def _triple(a: QLabel, b: QLabel, c: QLabel) -> QWidget:
        w = QWidget()
        layout = QHBoxLayout(w)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.addWidget(a)
        layout.addWidget(QLabel("|"))
        layout.addWidget(b)
        layout.addWidget(QLabel("|"))
        layout.addWidget(c)
        layout.addStretch(1)
        return w

    def set_connection_mode(self, mode: ConnectionMode) -> None:
        self._connection_mode = mode
        self._refresh_gates()

    def reset_session(self) -> None:
        """Clear active challenge and cached flight-state gates on disconnect."""

        self._ttl_timer.stop()
        self._client.clear_challenge()
        self._flight_state_raw = None
        self._physical_safe_asserted = False
        self.send_signed_btn.setEnabled(False)
        self.challenge_label.setText("Challenge: NONE")
        self._refresh_gates()

    def on_tx_result(self, ok: bool) -> None:
        """Called synchronously by the transport owner after emitting tx_requested."""
        self._last_tx_ok = bool(ok)

    def _on_cmd_changed(self) -> None:
        cmd_code = self.cmd_box.currentData()
        if cmd_code == CMD_V3_CMD_CODE_RTC_SYNC:
            self.param0_edit.setText(str(int(time.time())))

    def _on_ttl_tick(self) -> None:
        ch = self._client.active_challenge
        if ch is None:
            self._ttl_timer.stop()
            return
        if time.monotonic() > ch.expires_at_s:
            self._ttl_timer.stop()
            self._client.clear_challenge()
            self.send_signed_btn.setEnabled(False)
            self.challenge_label.setText("Challenge: EXPIRED")

    def update_snapshot(self, snapshot: TelemetrySnapshot) -> None:
        if snapshot.v3 is not None:
            self._flight_state_raw = snapshot.v3.flight_state_raw
            self._physical_safe_asserted = bool(
                snapshot.v3.local_inhibit_bits & V3_INHIBIT_PHYSICAL_SAFE_ASSERTED
            )
            self._refresh_gates()

    def _refresh_gates(self) -> None:
        gnss_ok = (
            self._connection_mode == ConnectionMode.DIRECT_FLIGHT_COMPUTER_UART
            and self._flight_state_raw == V3_FLIGHT_STATE_SAFE
            and self._physical_safe_asserted
        )
        self.gnss_cfg_btn.setEnabled(gnss_ok)

    def handle_reply(self, reply: ChallengeRespV3 | DualAckV3) -> None:
        if isinstance(reply, ChallengeRespV3):
            try:
                ch = self._client.on_challenge_response(reply, now_s=time.monotonic())
            except PermissionError as exc:
                self._append(f"CHALLENGE REJECTED: {exc}")
                self.send_signed_btn.setEnabled(False)
                return
            mn_hex = ch.main_nonce[:2].hex().upper()
            bn_hex = ch.backup_nonce[:2].hex().upper()
            self.challenge_label.setText(
                f"Challenge ACTIVE: sid={ch.session_id} cmd={ch.cmd_code} "
                f"ctr={ch.session_counter} nonces={mn_hex}../{bn_hex}.. ttl={reply.ttl_ms}ms"
            )
            self.send_signed_btn.setEnabled(True)
            self._ttl_timer.start()
            self._append(
                f"Received ChallengeResp session={ch.session_id} "
                f"(M={mn_hex}.. B={bn_hex}.. ttl={reply.ttl_ms} ms)"
            )
        elif isinstance(reply, DualAckV3):
            self._ttl_timer.stop()
            report = self._client.on_dual_ack(reply)
            self._append(
                f"DUAL_ACK session={report.session_id} overall={report.overall_status_name} | "
                f"MAIN={report.main_status_name}({report.main_reject_text}) | "
                f"BKP={report.backup_status_name}({report.backup_reject_text})"
            )
            self.challenge_label.setText("Challenge: NONE")
            self.send_signed_btn.setEnabled(False)

    def handle_maint_reply(self, reply: EspNowMaintReply) -> None:
        self.maint_fc.setText(_FC_NAMES.get(reply.fc_id, f"FC({reply.fc_id})"))
        self.maint_state.setText(_STATE_NAMES.get(reply.flight_state, str(reply.flight_state)))
        self.maint_faults.setText(
            f"0x{reply.fault_flags:04X} ({decode_v3_fault_flags(reply.fault_flags)})"
        )
        self.maint_inhibits.setText(
            f"0x{reply.inhibit_bits:04X} ({decode_v3_inhibit_bits(reply.inhibit_bits)})"
        )
        self.maint_batt.setText(f"{reply.battery_mv / 1000.0:.2f} V")
        self.maint_gnss.setText(f"GNSS=0x{reply.gnss_qual_flags:02X}")
        self.maint_cal.setText("CAL=VALID" if reply.cal_status else "CAL=UNCAL")
        self.maint_uptime.setText(str(reply.uptime_ms))
        self._append(
            f"ESP-NOW 0xE0 reply from {_FC_NAMES.get(reply.fc_id, reply.fc_id)} "
            f"state={_STATE_NAMES.get(reply.flight_state, reply.flight_state)}"
        )

    def _apply_psk_raw(self, raw_bytes: bytes, source_label: str) -> None:
        try:
            key = load_psk_bytes(raw_bytes)
            self._client.set_psk(key)
        except ValueError as exc:
            self._append(f"PSK REJECTED ({source_label}): {exc}")
            return
        self.psk_badge.setText(f"CUSTOM PSK LOADED ({len(key)} B)")
        self.psk_badge.setStyleSheet(badge_stylesheet("ok"))
        self.send_signed_btn.setEnabled(False)
        self.challenge_label.setText("Challenge: NONE (key rotated)")
        self._append(f"Applied custom PSK from {source_label} ({len(key)} bytes)")

    def _on_apply_hex_psk(self) -> None:
        raw_text = self.psk_hex_edit.text().encode("utf-8")
        # Clear immediately so secret bytes never linger in the input widget.
        self.psk_hex_edit.clear()
        self._apply_psk_raw(raw_text, "hex input")

    def _on_load_psk_file(self) -> None:
        path_str, _ = QFileDialog.getOpenFileName(
            self, "Select PSK Key File", "", "Key Files (*.key *.hex *.bin *.txt);;All Files (*)"
        )
        if not path_str:
            return
        try:
            raw = Path(path_str).read_bytes()
        except OSError as exc:
            self._append(f"PSK file read failed: {exc}")
            return
        self._apply_psk_raw(raw, Path(path_str).name)

    def _on_request_challenge(self) -> None:
        cmd_code = int(self.cmd_box.currentData())
        try:
            frame = self._client.build_challenge_request(
                self._connection_mode,
                cmd_code,
                flight_state=self._flight_state_raw,
                physical_safe_asserted=self._physical_safe_asserted,
            )
        except CommandRejected as exc:
            self._append(f"BLOCKED: {exc.reason}")
            return
        self.tx_requested.emit(frame)
        self._append(f"Sent ChallengeReq cmd={cmd_code} over {self._connection_mode.value}")

    def _on_gnss_config(self) -> None:
        try:
            frame = self._client.build_challenge_request(
                self._connection_mode,
                CMD_V3_CMD_CODE_GNSS_CONFIG_WRITE,
                flight_state=self._flight_state_raw,
                physical_safe_asserted=self._physical_safe_asserted,
            )
        except CommandRejected as exc:
            self._append(f"GNSS WRITE BLOCKED: {exc.reason}")
            return
        self.tx_requested.emit(frame)
        self._append("Sent Wired-Only SAFE GNSS_CONFIG_WRITE ChallengeReq")

    def _on_send_signed(self) -> None:
        ch = self._client.active_challenge
        if ch is None:
            self._append("SIGN FAILED: no active challenge session")
            self.send_signed_btn.setEnabled(False)
            self.challenge_label.setText("Challenge: NONE")
            return
        if (
            self.isVisible()
            and ch.cmd_code in (CMD_V3_CMD_CODE_ARM_REQUEST, CMD_V3_CMD_CODE_GROUND_TEST_ACTUATE)
        ):
            name = (
                "ARM_REQUEST"
                if ch.cmd_code == CMD_V3_CMD_CODE_ARM_REQUEST
                else "GROUND_TEST_ACTUATE"
            )
            answer = QMessageBox.warning(
                self,
                f"Confirm {name}",
                f"Send authenticated {name} (session={ch.session_id}) to BOTH flight computers?",
                QMessageBox.Yes | QMessageBox.No,
                QMessageBox.No,
            )
            if answer != QMessageBox.Yes:
                self._append(f"{name} cancelled by operator")
                return
        try:
            param0 = int(self.param0_edit.text().strip() or "0", 0)
            frame = self._client.build_signed_command(
                self._connection_mode,
                param0=param0,
                now_s=time.monotonic(),
            )
        except (ValueError, PermissionError, CommandRejected) as exc:
            self._ttl_timer.stop()
            self._append(f"SIGN FAILED: {exc}")
            self.send_signed_btn.setEnabled(False)
            self.challenge_label.setText("Challenge: NONE")
            return
        self._last_tx_ok = True
        self.tx_requested.emit(frame)
        if not self._last_tx_ok:
            # Restore one-time challenge if local serial write failed before leaving PC.
            self._client._active = ch
            self._append("TX FAILED: challenge preserved for retry until TTL expires")
            return
        self._ttl_timer.stop()
        self.send_signed_btn.setEnabled(False)
        self.challenge_label.setText("Challenge: CONSUMED (awaiting DUAL_ACK)")
        self._append(f"Sent SignedCmdV3 param0={param0}")

    def _on_maint(self, cmd_code: int) -> None:
        try:
            frame = self._client.build_challenge_request(
                self._connection_mode,
                cmd_code,
                flight_state=self._flight_state_raw,
                physical_safe_asserted=self._physical_safe_asserted,
            )
        except CommandRejected as exc:
            self._append(f"MAINT BLOCKED: {exc.reason}")
            return
        self.tx_requested.emit(frame)
        self._append(f"Sent maint request cmd={cmd_code} over {self._connection_mode.value}")

    def _on_convert_csv(self) -> None:
        bin_file, _ = QFileDialog.getOpenFileName(
            self, "Select Telemetry v3 binary log", "", "Binary Logs (*.bin);;All Files (*)"
        )
        if not bin_file:
            return
        csv_file, _ = QFileDialog.getSaveFileName(
            self,
            "Save CSV output",
            str(Path(bin_file).with_suffix(".csv")),
            "CSV Files (*.csv)",
        )
        if not csv_file:
            return
        try:
            rows = convert_v3_bin_to_csv(Path(bin_file), Path(csv_file))
            self._append(f"Converted {rows} valid v3 frames -> {csv_file}")
        except Exception as exc:
            self._append(f"Convert failed: {exc}")

    def _append(self, text: str) -> None:
        self.log_view.append(text)
