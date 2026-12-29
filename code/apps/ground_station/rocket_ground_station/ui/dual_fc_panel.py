"""Side-by-side Dual-FC (Main U1 + embedded Backup U15) Telemetry v3 panel."""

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
from rocket_ground_station.ui.presentation import UNAVAILABLE_TEXT, format_optional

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

_CH_NAMES = {
    0: "INHIBITED",
    1: "AVAILABLE",
    2: "REQUESTED",
    3: "COMMAND_EXECUTED",
    4: "LOCKED_OUT",
}

_BUILD_MODE_NAMES = {
    0: "OBSERVE_ONLY",
    1: "GROUND_TEST",
    2: "FLIGHT_LIVE",
}


class DualFcPanel(QWidget):
    """Displays Main and embedded Backup v3 telemetry side by side."""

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
        self.m_cfg = QLabel(UNAVAILABLE_TEXT)
        self.m_espnow = QLabel(UNAVAILABLE_TEXT)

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
        main_form.addRow("Cfg Rev / Mismatch:", self.m_cfg)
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

    def update_snapshot(self, snapshot: TelemetrySnapshot) -> None:
        v3 = snapshot.v3
        if v3 is None:
            return

        self.m_state.setText(_V3_STATE_NAMES.get(v3.flight_state_raw, str(v3.flight_state_raw)))
        self.m_auth.setText(_AUTH_NAMES.get(v3.authority_state, str(v3.authority_state)))
        self.m_build.setText(_BUILD_MODE_NAMES.get(v3.build_safety_mode, str(v3.build_safety_mode)))
        self.m_drogue.setText(_CH_NAMES.get(v3.drogue_ch_state, str(v3.drogue_ch_state)))
        self.m_alt.setText(format_optional(snapshot.barometric_altitude_m, "{:.1f}"))
        self.m_vel.setText(format_optional(v3.vel_z_mps, "{:.2f}"))
        bq_txt = f"BQ=YES(chg={v3.bq_chg_status})" if v3.bq_present else "BQ=NO(ADC)"
        self.m_batt.setText(f"{format_optional(snapshot.battery_v, '{:.2f} V')}  [{bq_txt}]")
        self.m_inhibit.setText(f"0x{v3.local_inhibit_bits:04X}")
        self.m_faults.setText(f"0x{v3.fault_flags:04X}")
        self.m_gnss.setText(f"0x{v3.gnss_qual_flags:02X} / locked={int(v3.gnss_locked)}")
        self.m_cfg.setText(
            f"rev={v3.mission_cfg_rev} / latch={int(v3.cfg_mismatch_latch)}"
        )
        self.m_espnow.setText("ON" if v3.espnow_active else "OFF")

        peer = v3.peer
        if peer is None or not peer.present:
            self.b_fresh.setText("ABSENT / STALE")
            return

        age_txt = "STALE" if peer.age_ms is None else f"{peer.age_ms} ms"
        fresh_txt = "FRESH" if peer.fresh else "STALE"
        self.b_fresh.setText(f"{fresh_txt} ({age_txt})")
        self.b_state.setText(_V3_STATE_NAMES.get(peer.flight_state, str(peer.flight_state)))
        self.b_auth.setText(_AUTH_NAMES.get(peer.authority_state, str(peer.authority_state)))
        self.b_drogue.setText(_CH_NAMES.get(peer.drogue_ch_state, str(peer.drogue_ch_state)))
        self.b_alt.setText(format_optional(peer.alt_agl_m, "{:.1f}"))
        self.b_vel.setText(format_optional(peer.vel_z_mps, "{:.2f}"))
        self.b_inhibit.setText(f"0x{peer.inhibit_bits:04X}")
        self.b_faults.setText(f"0x{peer.fault_flags:04X}")
        self.b_cfg.setText(f"rev={peer.cfg_rev} (match={int(peer.cfg_match)})")
        self.b_gnss.setText(f"0x{peer.gnss_qual_flags:02X} (match={int(peer.gnss_match)})")
        self.b_dual.setText("YES" if peer.dual_accept else "NO")
