"""Side-by-side Dual-FC (Main U1 + embedded Backup U15) Telemetry v3 panel with traffic-light badges."""

from __future__ import annotations

from PyQt5.QtWidgets import (
    QFormLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QVBoxLayout,
    QWidget,
)

from rocket_ground_station.application.models import TelemetrySnapshot
from rocket_ground_station.ui.presentation import (
    UNAVAILABLE_TEXT,
    badge_stylesheet,
    decode_v3_inhibit_bits,
    evaluate_dual_fc_badges,
    format_optional,
)

_V3_STATE_NAMES = {
    0: "TEST",
    1: "SAFE",
    2: "READY",
    3: "ARMED",
    4: "ASCENT",
    5: "APOGEE",
    6: "DESCENT",
    7: "LANDED",
    15: "ABORT",
}

_AUTH_NAMES = {
    0: "NONE",
    1: "MAIN_PRIMARY",
    2: "BACKUP_CO2_STANDBY",
    3: "BACKUP_TAKEOVER",
}


class DualFcPanel(QWidget):
    """Displays Main and embedded Backup v3 telemetry side by side with severity pills."""

    def __init__(self, parent=None):
        super().__init__(parent)
        outer = QVBoxLayout(self)
        row = QHBoxLayout()

        # ---- Main card ----
        main_box = QGroupBox("Main Flight Computer (U1)")
        main_form = QFormLayout(main_box)
        self.m_state = QLabel(UNAVAILABLE_TEXT)
        self.m_auth = QLabel(UNAVAILABLE_TEXT)
        self.m_build = QLabel(UNAVAILABLE_TEXT)
        self.m_drogue = QLabel(UNAVAILABLE_TEXT)
        self.m_alt = QLabel(UNAVAILABLE_TEXT)
        self.m_vel = QLabel(UNAVAILABLE_TEXT)
        self.m_batt = QLabel(UNAVAILABLE_TEXT)
        self.m_inhibit = QLabel(UNAVAILABLE_TEXT)
        self.m_faults = QLabel(UNAVAILABLE_TEXT)
        self.m_gnss = QLabel(UNAVAILABLE_TEXT)
        self.m_heading = QLabel(UNAVAILABLE_TEXT)
        self.m_cfg = QLabel(UNAVAILABLE_TEXT)
        self.m_espnow = QLabel(UNAVAILABLE_TEXT)

        self.m_inhibit.setWordWrap(True)
        self.m_faults.setWordWrap(True)

        main_form.addRow("Flight State:", self.m_state)
        main_form.addRow("Authority:", self.m_auth)
        main_form.addRow("Safety Build:", self.m_build)
        main_form.addRow("CO2 #1 Channel:", self.m_drogue)
        main_form.addRow("Alt AGL (m):", self.m_alt)
        main_form.addRow("Vel Z (m/s):", self.m_vel)
        main_form.addRow("Battery / BQ25887:", self.m_batt)
        main_form.addRow("Local Inhibit:", self.m_inhibit)
        main_form.addRow("Fault Flags:", self.m_faults)
        main_form.addRow("GNSS Qual / Lock:", self.m_gnss)
        main_form.addRow("Heading Source:", self.m_heading)
        main_form.addRow("Cfg Rev / Attest:", self.m_cfg)
        main_form.addRow("ESP-NOW Active:", self.m_espnow)

        # ---- Backup card (embedded Peer Summary) ----
        bkp_box = QGroupBox("Embedded Peer Summary (Backup U15)")
        bkp_form = QFormLayout(bkp_box)
        self.b_fresh = QLabel(UNAVAILABLE_TEXT)
        self.b_state = QLabel(UNAVAILABLE_TEXT)
        self.b_auth = QLabel(UNAVAILABLE_TEXT)
        self.b_drogue = QLabel(UNAVAILABLE_TEXT)
        self.b_alt = QLabel(UNAVAILABLE_TEXT)
        self.b_vel = QLabel(UNAVAILABLE_TEXT)
        self.b_inhibit = QLabel(UNAVAILABLE_TEXT)
        self.b_faults = QLabel(UNAVAILABLE_TEXT)
        self.b_cfg = QLabel(UNAVAILABLE_TEXT)
        self.b_gnss = QLabel(UNAVAILABLE_TEXT)
        self.b_dual = QLabel(UNAVAILABLE_TEXT)

        self.b_inhibit.setWordWrap(True)
        self.b_faults.setWordWrap(True)

        bkp_form.addRow("Peer Fresh / Age:", self.b_fresh)
        bkp_form.addRow("Flight State:", self.b_state)
        bkp_form.addRow("Authority:", self.b_auth)
        bkp_form.addRow("CO2 #2 Channel:", self.b_drogue)
        bkp_form.addRow("Alt AGL (m):", self.b_alt)
        bkp_form.addRow("Vel Z (m/s):", self.b_vel)
        bkp_form.addRow("Peer Inhibit:", self.b_inhibit)
        bkp_form.addRow("Peer Fault Flags:", self.b_faults)
        bkp_form.addRow("Peer Cfg Rev:", self.b_cfg)
        bkp_form.addRow("Peer GNSS Qual:", self.b_gnss)
        bkp_form.addRow("Dual Accept:", self.b_dual)

        row.addWidget(main_box)
        row.addWidget(bkp_box)
        outer.addLayout(row)

    @staticmethod
    def _set_badge(label: QLabel, text: str, level: str) -> None:
        label.setText(text)
        label.setStyleSheet(badge_stylesheet(level))

    def reset(self) -> None:
        """Clear all Dual-FC labels back to UNAVAILABLE on disconnect."""

        for label in (
            self.m_state, self.m_auth, self.m_alt, self.m_vel, self.m_batt,
            self.m_inhibit, self.b_state, self.b_auth, self.b_alt, self.b_vel,
            self.b_inhibit,
        ):
            label.setText(UNAVAILABLE_TEXT)
        for badge in (
            self.m_build, self.m_drogue, self.m_faults, self.m_gnss,
            self.m_heading, self.m_cfg, self.m_espnow, self.b_fresh,
            self.b_drogue, self.b_faults, self.b_cfg, self.b_gnss, self.b_dual,
        ):
            self._set_badge(badge, UNAVAILABLE_TEXT, "neutral")

    def update_snapshot(self, snapshot: TelemetrySnapshot) -> None:
        v3 = snapshot.v3
        if v3 is None:
            return

        badges = evaluate_dual_fc_badges(snapshot)

        self.m_state.setText(_V3_STATE_NAMES.get(v3.flight_state_raw, str(v3.flight_state_raw)))
        self.m_auth.setText(_AUTH_NAMES.get(v3.authority_state, str(v3.authority_state)))
        self._set_badge(self.m_build, *badges["build_mode"])
        self._set_badge(self.m_drogue, *badges["main_drogue"])
        self.m_alt.setText(format_optional(snapshot.barometric_altitude_m, "{:.1f}"))
        self.m_vel.setText(format_optional(v3.vel_z_mps, "{:.2f}"))
        bq_txt = f"BQ=YES(chg={v3.bq_chg_status})" if v3.bq_present else "BQ=NO(ADC)"
        self.m_batt.setText(f"{format_optional(snapshot.battery_v, '{:.2f} V')}  [{bq_txt}]")
        self.m_inhibit.setText(
            f"0x{v3.local_inhibit_bits:04X} ({decode_v3_inhibit_bits(v3.local_inhibit_bits)})"
        )
        self._set_badge(self.m_faults, *badges["main_faults"])
        self._set_badge(self.m_gnss, *badges["gnss_qual"])
        self._set_badge(self.m_heading, *badges["heading_src"])
        self._set_badge(self.m_cfg, *badges["cfg_attest"])
        self._set_badge(self.m_espnow, *badges["espnow"])

        self._set_badge(self.b_fresh, *badges["peer_link"])
        self._set_badge(self.b_drogue, *badges["peer_drogue"])
        self._set_badge(self.b_faults, *badges["peer_faults"])
        self._set_badge(self.b_cfg, *badges["peer_cfg"])
        self._set_badge(self.b_gnss, *badges["peer_gnss"])

        peer = v3.peer
        if peer is None or not peer.present:
            self.b_state.setText(UNAVAILABLE_TEXT)
            self.b_auth.setText(UNAVAILABLE_TEXT)
            self.b_alt.setText(UNAVAILABLE_TEXT)
            self.b_vel.setText(UNAVAILABLE_TEXT)
            self.b_inhibit.setText(UNAVAILABLE_TEXT)
            self.b_dual.setText(UNAVAILABLE_TEXT)
            return

        self.b_state.setText(_V3_STATE_NAMES.get(peer.flight_state, str(peer.flight_state)))
        self.b_auth.setText(_AUTH_NAMES.get(peer.authority_state, str(peer.authority_state)))
        self.b_alt.setText(format_optional(peer.alt_agl_m, "{:.1f}"))
        self.b_vel.setText(format_optional(peer.vel_z_mps, "{:.2f}"))
        self.b_inhibit.setText(
            f"0x{peer.inhibit_bits:04X} ({decode_v3_inhibit_bits(peer.inhibit_bits)})"
        )
        self._set_badge(self.b_dual, "YES" if peer.dual_accept else "NO", "ok" if peer.dual_accept else "neutral")
