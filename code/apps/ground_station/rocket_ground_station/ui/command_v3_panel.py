"""PyQt5 two-step Challenge-Response Command v3 console and offline v3 log tool."""

from __future__ import annotations

from pathlib import Path
import time

from PyQt5.QtCore import pyqtSignal
from PyQt5.QtWidgets import (
    QComboBox,
    QFileDialog,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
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
    CMD_V3_CMD_CODE_GROUND_TEST_ENTER,
    CMD_V3_CMD_CODE_GROUND_TEST_EXIT,
    CMD_V3_CMD_CODE_MAINT_DIAG_PEEK,
    CMD_V3_CMD_CODE_RTC_SYNC,
    ChallengeRespV3,
    DualAckV3,
    V3_FLIGHT_STATE_SAFE,
    V3_INHIBIT_PHYSICAL_SAFE_ASSERTED,
)

from rocket_ground_station.application.command_v3_client import (
    CommandV3Client,
    convert_v3_bin_to_csv,
)
from rocket_ground_station.application.commands import CommandRejected, ConnectionMode
from rocket_ground_station.application.models import TelemetrySnapshot

_BENCH_PSK_DEFAULT = bytes(
    [
        0x52, 0x4B, 0x32, 0x37, 0x5F, 0x42, 0x45, 0x4E,
        0x43, 0x48, 0x5F, 0x50, 0x53, 0x4B, 0x5F, 0x31,
    ]
)


class CommandV3Panel(QWidget):
    """Two-step authorized Command v3 console with Wired-Only SAFE GNSS gate."""

    tx_requested = pyqtSignal(bytes)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._client = CommandV3Client(_BENCH_PSK_DEFAULT, source_id=1)
        self._connection_mode = ConnectionMode.LORA_GROUND_RECEIVER
        self._flight_state_raw: int | None = None
        self._physical_safe_asserted = False

        outer = QVBoxLayout(self)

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
        self.log_view.setMaximumHeight(180)
        cmd_layout.addWidget(self.log_view)

        outer.addWidget(cmd_box)

        self.req_chal_btn.clicked.connect(self._on_request_challenge)
        self.send_signed_btn.clicked.connect(self._on_send_signed)
        self.gnss_cfg_btn.clicked.connect(self._on_gnss_config)
        self.maint_peek_btn.clicked.connect(lambda: self._on_maint(CMD_V3_CMD_CODE_MAINT_DIAG_PEEK))
        self.maint_cal_btn.clicked.connect(lambda: self._on_maint(CMD_V3_CMD_CODE_CAL_READ))
        self.csv_btn.clicked.connect(self._on_convert_csv)

    def set_connection_mode(self, mode: ConnectionMode) -> None:
        self._connection_mode = mode
        self._refresh_gates()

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
            self.challenge_label.setText(
                f"Challenge ACTIVE: session={ch.session_id} cmd={ch.cmd_code} ctr={ch.session_counter}"
            )
            self.send_signed_btn.setEnabled(True)
            self._append(f"Received ChallengeResp session={ch.session_id} (TTL valid)")
        elif isinstance(reply, DualAckV3):
            report = self._client.on_dual_ack(reply)
            self._append(
                f"DUAL_ACK session={report.session_id} overall={report.overall_status_name} | "
                f"MAIN={report.main_status_name}({report.main_reject_text}) | "
                f"BKP={report.backup_status_name}({report.backup_reject_text})"
            )
            self.challenge_label.setText("Challenge: NONE")
            self.send_signed_btn.setEnabled(False)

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
        try:
            param0 = int(self.param0_edit.text().strip() or "0", 0)
            frame = self._client.build_signed_command(
                self._connection_mode,
                param0=param0,
                now_s=time.monotonic(),
            )
        except (ValueError, PermissionError, CommandRejected) as exc:
            self._append(f"SIGN FAILED: {exc}")
            self.send_signed_btn.setEnabled(False)
            self.challenge_label.setText("Challenge: NONE")
            return
        self.tx_requested.emit(frame)
        self.send_signed_btn.setEnabled(False)
        self.challenge_label.setText("Challenge: CONSUMED (awaiting DUAL_ACK)")
        self._append(f"Sent SignedCmdV3 param0={param0}")

    def _on_maint(self, cmd_code: int) -> None:
        try:
            frame = self._client.build_espnow_maint_request(cmd_code)
        except CommandRejected as exc:
            self._append(f"MAINT BLOCKED: {exc.reason}")
            return
        self.tx_requested.emit(frame)
        self._append(f"Sent ESP-NOW read-only request cmd={cmd_code}")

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
